/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 ******************************************************************************/


#include "T3DGL4ContextBase.h"
#include "T3DGL4Error.h"
#include "T3DGL4Mapping.h"

#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Include/Types.h>

#include <cstring>

#if defined(T3D_DEBUG)
    #include <mutex>
#endif


namespace Tiny3D
{
    #define LOG_TAG_GL4CONTEXTBASE        "GL4ContextBase"

#if defined(T3D_DEBUG)
    namespace
    {
        /// 非错误消息（性能提示、未定义行为等）同一条最多打印的次数，之后不再打印
        constexpr uint32_t kGLDebugMaxRepeats = 8;

        const char *getGLDebugSourceName(GLenum source)
        {
            switch (source)
            {
            case GL_DEBUG_SOURCE_API:               return "API";
            case GL_DEBUG_SOURCE_WINDOW_SYSTEM:     return "WindowSystem";
            case GL_DEBUG_SOURCE_SHADER_COMPILER:   return "ShaderCompiler";
            case GL_DEBUG_SOURCE_THIRD_PARTY:       return "ThirdParty";
            case GL_DEBUG_SOURCE_APPLICATION:       return "Application";
            default:                                return "Other";
            }
        }

        const char *getGLDebugTypeName(GLenum type)
        {
            switch (type)
            {
            case GL_DEBUG_TYPE_ERROR:               return "Error";
            case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "Deprecated";
            case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:  return "UndefinedBehavior";
            case GL_DEBUG_TYPE_PORTABILITY:         return "Portability";
            case GL_DEBUG_TYPE_PERFORMANCE:         return "Performance";
            case GL_DEBUG_TYPE_MARKER:              return "Marker";
            default:                                return "Other";
            }
        }

        const char *getGLDebugSeverityName(GLenum severity)
        {
            switch (severity)
            {
            case GL_DEBUG_SEVERITY_HIGH:            return "High";
            case GL_DEBUG_SEVERITY_MEDIUM:          return "Medium";
            case GL_DEBUG_SEVERITY_LOW:             return "Low";
            default:                                return "Notification";
            }
        }

        /**
         * \brief 是否为已知、符合接口约定的驱动提示，这类消息降为 info 且只打印一次
         * \remarks NVIDIA 131154（Pixel transfer is synchronized with 3D rendering）：map 的
         *          glGetTextureSubImage → PBO 紧跟在写这张纹理的渲染之后，拷贝只能与 3D 管线串行。
         *          map / unmap 按约定只用于验证与截帧，unmap 本来就会阻塞等待 GPU。
         */
        bool isExpectedGLDebugMessage(GLenum source, GLenum type, GLuint id)
        {
            return source == GL_DEBUG_SOURCE_API && type == GL_DEBUG_TYPE_PERFORMANCE && id == 131154;
        }

        /// 返回这条消息是否还应打印；回调可能在主线程与 RHI 线程上触发，计数需要加锁
        bool shouldLogGLDebugMessage(GLenum source, GLenum type, GLuint id, uint32_t maxRepeats, bool &isLastOne)
        {
            static std::mutex sMutex;
            static TMap<uint64_t, uint32_t> sCounts;

            const uint64_t key = (static_cast<uint64_t>(source & 0xFFFF) << 48)
                | (static_cast<uint64_t>(type & 0xFFFF) << 32)
                | static_cast<uint64_t>(id);

            std::lock_guard<std::mutex> lock(sMutex);
            uint32_t &count = sCounts[key];
            if (count >= maxRepeats)
            {
                return false;
            }
            ++count;
            isLastOne = (count == maxRepeats);
            return true;
        }

        void APIENTRY onGLDebugMessage(GLenum source, GLenum type, GLuint id, GLenum severity,
            GLsizei length, const GLchar *message, const void *userParam)
        {
            (void)length;
            const char *contextName = (userParam != nullptr) ? static_cast<const char *>(userParam) : "unknown";
            const bool isError = (type == GL_DEBUG_TYPE_ERROR || severity == GL_DEBUG_SEVERITY_HIGH);
            const bool isExpected = !isError && isExpectedGLDebugMessage(source, type, id);

            bool isLastOne = false;
            if (!isError && !shouldLogGLDebugMessage(source, type, id, isExpected ? 1 : kGLDebugMaxRepeats, isLastOne))
            {
                return;
            }

            const char *suffix = isLastOne ? " (further occurrences suppressed)" : "";

            if (isExpected)
            {
                T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "[GL debug][%s] %s/%s/%s id=%u (expected for readback): %s%s",
                    contextName, getGLDebugSourceName(source), getGLDebugTypeName(type),
                    getGLDebugSeverityName(severity), id, message, suffix);
            }
            else if (isError)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "[GL debug][%s] %s/%s/%s id=%u: %s",
                    contextName, getGLDebugSourceName(source), getGLDebugTypeName(type),
                    getGLDebugSeverityName(severity), id, message);
            }
            else if (severity == GL_DEBUG_SEVERITY_MEDIUM)
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "[GL debug][%s] %s/%s/%s id=%u: %s%s",
                    contextName, getGLDebugSourceName(source), getGLDebugTypeName(type),
                    getGLDebugSeverityName(severity), id, message, suffix);
            }
            else
            {
                T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "[GL debug][%s] %s/%s/%s id=%u: %s%s",
                    contextName, getGLDebugSourceName(source), getGLDebugTypeName(type),
                    getGLDebugSeverityName(severity), id, message, suffix);
            }
        }
    }
#endif

    namespace
    {
        /// 按空白字符分隔精确匹配扩展名，避免前缀子串误判
        bool hasExtensionToken(const char *extensions, const char *target)
        {
            if (extensions == nullptr || target == nullptr || target[0] == '\0')
            {
                return false;
            }

            const size_t targetLen = std::strlen(target);
            const char *cursor = extensions;
            while (*cursor != '\0')
            {
                while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' || *cursor == '\n')
                {
                    ++cursor;
                }
                if (*cursor == '\0')
                {
                    break;
                }

                const char *start = cursor;
                while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t' && *cursor != '\r' && *cursor != '\n')
                {
                    ++cursor;
                }

                const size_t tokenLen = static_cast<size_t>(cursor - start);
                if (tokenLen == targetLen && std::strncmp(start, target, targetLen) == 0)
                {
                    return true;
                }
            }

            return false;
        }

        const char *getResetNotificationStrategyName(GLenum strategy)
        {
            switch (strategy)
            {
            case GL_LOSE_CONTEXT_ON_RESET: return "GL_LOSE_CONTEXT_ON_RESET";
            case GL_NO_RESET_NOTIFICATION: return "GL_NO_RESET_NOTIFICATION";
            default:                       return "UNKNOWN";
            }
        }

        bool hasGraphicsResetStatusEntry()
        {
            return (glad_glGetGraphicsResetStatus != nullptr)
                || (glad_glGetGraphicsResetStatusKHR != nullptr)
                || (glad_glGetGraphicsResetStatusARB != nullptr);
        }

        /// 查询当前 GL 上下文实际生效的 GL_RESET_NOTIFICATION_STRATEGY
        /// 仅在具备 GL 4.5 核心 / KHR_robustness / ARB_robustness 时查询，避免旧上下文触发 GL_INVALID_ENUM
        GLenum queryCurrentResetNotificationStrategy(bool has45, bool &outQueryValid)
        {
            outQueryValid = false;
            const bool canQuery = has45
                || (GLAD_GL_KHR_robustness != 0)
                || (GLAD_GL_ARB_robustness != 0)
                || hasGraphicsResetStatusEntry();
            if (!canQuery)
            {
                return GL_NO_RESET_NOTIFICATION;
            }

            while (glGetError() != GL_NO_ERROR) {}

            GLint strategy = static_cast<GLint>(GL_NO_RESET_NOTIFICATION);
            glGetIntegerv(GL_RESET_NOTIFICATION_STRATEGY, &strategy);
            const GLenum err = glGetError();
            if (err != GL_NO_ERROR)
            {
                return GL_NO_RESET_NOTIFICATION;
            }

            outQueryValid = true;
            return static_cast<GLenum>(strategy);
        }
    }

    //--------------------------------------------------------------------------

    void GL4ContextBase::setupDebugOutput(const char *contextName)
    {
#if defined(T3D_DEBUG)
        if (!GLAD_GL_KHR_debug || glDebugMessageCallback == nullptr || glDebugMessageControl == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "KHR_debug is not available, GL debug output disabled for %s context.", contextName);
            return;
        }

        GLint flags = 0;
        glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
        const bool isDebugContext = (flags & GL_CONTEXT_FLAG_DEBUG_BIT) != 0;

        // 非 debug 上下文默认关闭 GL_DEBUG_OUTPUT，驱动给出的消息也可能更少
        glEnable(GL_DEBUG_OUTPUT);
        // 同步模式下回调在出错的 GL 调用返回前触发，日志顺序与调用顺序一致，便于在回调里下断点
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(onGLDebugMessage, contextName);
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);
        // NOTIFICATION 级别（如 NVIDIA 每个缓冲的显存位置说明、push / pop group）数量太多，关闭
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);

        T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "GL debug output enabled for %s context (debug context: %s).",
            contextName, isDebugContext ? "yes" : "no");
#else
        (void)contextName;
#endif
    }

    //--------------------------------------------------------------------------

    GL4ContextBase::GL4ContextBase()
    {
    }

    //--------------------------------------------------------------------------

    GL4ContextBase::~GL4ContextBase()
    {
        if (mGlslangInitialized)
        {
            glslang::FinalizeProcess();
            mGlslangInitialized = false;
        }
        destroyDummyContext();
    }

    //--------------------------------------------------------------------------

    TResult GL4ContextBase::init()
    {
        TResult ret = T3D_OK;

        do
        {
            ret = initDummyContext();
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "Failed to init dummy GL context !");
                break;
            }

            if (!mGlslangInitialized)
            {
                glslang::InitializeProcess();
                mGlslangInitialized = true;
            }

            fillCapabilities();
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    const Matrix4& GL4ContextBase::getDepthRemapMatrix() const
    {
        if (mClipDepthZeroToOne)
        {
            return Matrix4::IDENTITY;
        }

        static Matrix4 zRemapMat(
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.5f, 0.5f,
            0.0f, 0.0f, 0.0f, 1.0f
            );
        return zRemapMat;
    }

    //--------------------------------------------------------------------------

    void GL4ContextBase::fillCapabilities()
    {
        GLint major = 0;
        GLint minor = 0;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);

        const bool has40 = (major > 4) || (major == 4 && minor >= 0);
        const bool has42 = (major > 4) || (major == 4 && minor >= 2);
        const bool has43 = (major > 4) || (major == 4 && minor >= 3);

        // 实例化与 divisor 是 GL 3.3 核心功能；base instance 需要 GL 4.2
        mCapabilities.supportsInstancing = true;
        mCapabilities.supportsBaseInstance = has42;
        // GL 4.0 有 indirect draw，compute / SSBO / UAV 从 4.3 起才齐
        mCapabilities.supportsIndirectDraw = has40;
        mCapabilities.supportsCompute = has43;
        mCapabilities.supportsUnorderedAccess = has43;
        mCapabilities.supportsStructuredBuffer = has43;
        mCapabilities.supportsIndirectDispatch = has43;
        mCapabilities.supportsAppendConsumeBuffer = has43;
        mCapabilities.supportsReadback = true;
        // 子资源 SRV 靠 glTextureView（4.3）；分层渲染（glFramebufferTexture + gl_Layer）3.2 就有
        mCapabilities.supportsTextureSubresourceViews = has43;
        mCapabilities.supportsLayeredRendering = true;
        // GL 没有只读深度视图，后端在只读目标上强制关闭深度 / 模板写掩码，
        // 深度纹理可以同时挂在 FBO 上并被采样
        mCapabilities.supportsReadOnlyDepthStencil = true;
        // 双源混合（GL_SRC1_COLOR 与 layout(index = 1)）是 GL 3.3 核心功能
        mCapabilities.supportsDualSourceBlend = true;
        {
            GLint maxColorAtt = 0;
            GLint maxDrawBufs = 0;
            glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS, &maxColorAtt);
            glGetIntegerv(GL_MAX_DRAW_BUFFERS, &maxDrawBufs);
            const uint32_t glMaxRTs = (maxColorAtt > 0 && maxDrawBufs > 0)
                ? static_cast<uint32_t>(std::min(maxColorAtt, maxDrawBufs)) : 0u;
            mCapabilities.maxColorAttachments = std::min<uint32_t>(glMaxRTs, T3D_MAX_RENDER_TARGET);
        }
        // 4.3 核心规范要求片元阶段至少 8 个 SSBO 块与 8 个 image uniform，image 与 atomic counter 4.2 就有
        mCapabilities.supportsPixelShaderUnorderedAccess = has43;
        // glClearBufferData 是 4.3，glClearTexImage 是 4.4。两个入口都在才报告清除能力
        mCapabilities.supportsUnorderedAccessClear = has43
            && glad_glClearBufferData != nullptr
            && glad_glClearTexImage != nullptr;
        if (has43 && !mCapabilities.supportsUnorderedAccessClear)
        {
            T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "clearUnorderedAccess needs glClearBufferData and glClearTexImage; this context does not have both.");
        }

        // OpenGL 3.1+ 核心支持 glBindBufferRange 按偏移绑定 UBO；偏移须按 GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT 对齐
        {
            GLint uboAlign = 256;
            glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &uboAlign);
            mCapabilities.supportsConstantBufferOffset = true;
            mCapabilities.supportsConstantBufferNoOverwrite = true;
            mCapabilities.constantBufferOffsetAlignment = (uboAlign > 0) ? static_cast<uint32_t>(uboAlign) : 1u;
        }
        mCapabilities.supportsClearColorRect = true;

        const bool has45 = (major > 4) || (major == 4 && minor >= 5);
        mHasGL45 = has45;

        // GL 4.5 核心 / GL_KHR_robustness / GL_ARB_robustness 提供 glGetGraphicsResetStatus；
        // 但默认 GL_NO_RESET_NOTIFICATION 下函数可调用并不代表驱动会通知重置，
        // 仅在存在查询入口且实际 GL_RESET_NOTIFICATION_STRATEGY == GL_LOSE_CONTEXT_ON_RESET 时报告支持。
        if (glad_glGetGraphicsResetStatus == nullptr && has45)
        {
#if defined(T3D_OS_WINDOWS)
            glad_glGetGraphicsResetStatus = reinterpret_cast<PFNGLGETGRAPHICSRESETSTATUSPROC>(
                wglGetProcAddress("glGetGraphicsResetStatus"));
#elif defined(T3D_OS_LINUX)
            glad_glGetGraphicsResetStatus = reinterpret_cast<PFNGLGETGRAPHICSRESETSTATUSPROC>(
                glXGetProcAddress(reinterpret_cast<const GLubyte *>("glGetGraphicsResetStatus")));
#endif
        }
        {
            const bool hasResetEntry = hasGraphicsResetStatusEntry();
            bool strategyQueryValid = false;
            const GLenum actualStrategy = queryCurrentResetNotificationStrategy(has45, strategyQueryValid);
            mResetNotificationStrategy = strategyQueryValid ? actualStrategy : GL_NO_RESET_NOTIFICATION;
            mResetNotificationStrategyConsistent = true;
            mCapabilities.supportsDeviceLostDetection = hasResetEntry
                && strategyQueryValid
                && (actualStrategy == GL_LOSE_CONTEXT_ON_RESET);

            if (mCapabilities.supportsDeviceLostDetection)
            {
                T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE,
                    "GL4 device lost detection enabled on dummy context: strategy=%s (0x%04X), entry=[core:%d KHR:%d ARB:%d].",
                    getResetNotificationStrategyName(actualStrategy),
                    static_cast<unsigned int>(actualStrategy),
                    (glad_glGetGraphicsResetStatus != nullptr) ? 1 : 0,
                    (glad_glGetGraphicsResetStatusKHR != nullptr) ? 1 : 0,
                    (glad_glGetGraphicsResetStatusARB != nullptr) ? 1 : 0);
            }
            else
            {
                T3D_LOG_WARNING(LOG_TAG_GL4CONTEXTBASE,
                    "GL4 device lost detection downgraded to unsupported on dummy context: hasEntry=%d, queryValid=%d, strategy=%s (0x%04X).",
                    hasResetEntry ? 1 : 0,
                    strategyQueryValid ? 1 : 0,
                    getResetNotificationStrategyName(actualStrategy),
                    static_cast<unsigned int>(actualStrategy));
            }
        }
        // GL_ARB_texture_filter_minmax / GL_EXT_texture_filter_minmax 支持 Min / Max 归约采样器
        mCapabilities.supportsSamplerMinMax = (GLAD_GL_ARB_texture_filter_minmax != 0)
            || (GLAD_GL_EXT_texture_filter_minmax != 0);

        // GL 4.5 核心或 GL_ARB_clip_control 提供 glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)，
        // 将裁剪空间深度统一到 [0, 1]（保持 GL_LOWER_LEFT 以完全兼容现有 FBO Y 翻转逻辑）
        if (glad_glClipControl == nullptr && has45)
        {
#if defined(T3D_OS_WINDOWS)
            glad_glClipControl = reinterpret_cast<PFNGLCLIPCONTROLPROC>(wglGetProcAddress("glClipControl"));
#elif defined(T3D_OS_LINUX)
            glad_glClipControl = reinterpret_cast<PFNGLCLIPCONTROLPROC>(glXGetProcAddress(reinterpret_cast<const GLubyte *>("glClipControl")));
#endif
        }
        const bool hasClipControl = (glad_glClipControl != nullptr) && (has45 || (GLAD_GL_ARB_clip_control != 0));
        mClipDepthZeroToOne = hasClipControl;
        mCapabilities.supportsReversedZ = hasClipControl;
        if (hasClipControl)
        {
            glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
        }

        if (has43)
        {
            for (GLuint i = 0; i < 3; ++i)
            {
                GLint count = 0;
                GLint size = 0;
                glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, i, &count);
                glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, i, &size);
                mCapabilities.maxDispatchGroupCount[i] = (uint32_t)count;
                mCapabilities.maxComputeGroupSize[i] = (uint32_t)size;
                mGLSLangLimits.maxComputeWorkGroupCount[i] = count;
                mGLSLangLimits.maxComputeWorkGroupSize[i] = size;
            }

            GLint sharedMemory = 0;
            glGetIntegerv(GL_MAX_COMPUTE_SHARED_MEMORY_SIZE, &sharedMemory);
            mCapabilities.maxComputeSharedMemory = (uint32_t)sharedMemory;

            GLint storageBuffers = 0;
            glGetIntegerv(GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS, &storageBuffers);
            mCapabilities.maxUnorderedAccessSlots = (uint32_t)storageBuffers;

            GLint storageBindings = 0;
            glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &storageBindings);
            mMaxStorageBufferBindings = storageBindings > 0 ? (uint32_t)storageBindings : 0u;

            glGetIntegerv(GL_MAX_COMPUTE_ATOMIC_COUNTERS, &mGLSLangLimits.computeAtomicCounters);
            glGetIntegerv(GL_MAX_COMPUTE_ATOMIC_COUNTER_BUFFERS, &mGLSLangLimits.computeAtomicCounterBuffers);
            glGetIntegerv(GL_MAX_COMBINED_SHADER_OUTPUT_RESOURCES, &mGLSLangLimits.combinedShaderOutputResources);
        }

        if (has42)
        {
            glGetIntegerv(GL_MAX_ATOMIC_COUNTER_BUFFER_BINDINGS, &mGLSLangLimits.atomicCounterBindings);
            glGetIntegerv(GL_MAX_IMAGE_UNITS, &mGLSLangLimits.imageUnits);
            glGetIntegerv(GL_MAX_FRAGMENT_ATOMIC_COUNTERS, &mGLSLangLimits.fragmentAtomicCounters);
            glGetIntegerv(GL_MAX_FRAGMENT_ATOMIC_COUNTER_BUFFERS, &mGLSLangLimits.fragmentAtomicCounterBuffers);
            glGetIntegerv(GL_MAX_COMBINED_ATOMIC_COUNTERS, &mGLSLangLimits.combinedAtomicCounters);
            glGetIntegerv(GL_MAX_COMBINED_ATOMIC_COUNTER_BUFFERS, &mGLSLangLimits.combinedAtomicCounterBuffers);
            glGetIntegerv(GL_MAX_FRAGMENT_IMAGE_UNIFORMS, &mGLSLangLimits.fragmentImageUniforms);
            glGetIntegerv(GL_MAX_COMBINED_IMAGE_UNIFORMS, &mGLSLangLimits.combinedImageUniforms);
        }

        // 一个 UAV 槽同时对应 SSBO 绑定点、image unit 与 atomic counter 绑定点，
        // 纹理 / Typed 缓冲与带计数器的缓冲还要受后两者的上限约束
        {
            const uint32_t imageUnits = mGLSLangLimits.imageUnits > 0 ? (uint32_t)mGLSLangLimits.imageUnits : 0u;
            const uint32_t counterBindings = mGLSLangLimits.atomicCounterBindings > 0 ? (uint32_t)mGLSLangLimits.atomicCounterBindings : 0u;
            mCapabilities.maxImageUnorderedAccessSlots = std::min(imageUnits, mCapabilities.maxUnorderedAccessSlots);
            mCapabilities.maxCounterUnorderedAccessSlots = std::min(counterBindings, mCapabilities.maxUnorderedAccessSlots);
        }

        // 纹理单元按阶段分区：PS 拿满片元阶段上限，其余阶段平分剩下的单元，
        // 再各自受本阶段上限约束。总数不超过 GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS，
        // 它同时也是 glActiveTexture 能用的单元总数。
        {
            auto queryLimit = [](GLenum pname) -> uint32_t
            {
                GLint value = 0;
                glGetIntegerv(pname, &value);
                return value > 0 ? static_cast<uint32_t>(value) : 0u;
            };

            const uint32_t combined = queryLimit(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS);
            uint32_t stageMax[kTexStageCount] = {};
            stageMax[kTexStagePS] = queryLimit(GL_MAX_TEXTURE_IMAGE_UNITS);
            stageMax[kTexStageVS] = queryLimit(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS);
            stageMax[kTexStageGS] = queryLimit(GL_MAX_GEOMETRY_TEXTURE_IMAGE_UNITS);
            stageMax[kTexStageHS] = has40 ? queryLimit(GL_MAX_TESS_CONTROL_TEXTURE_IMAGE_UNITS) : 0u;
            stageMax[kTexStageDS] = has40 ? queryLimit(GL_MAX_TESS_EVALUATION_TEXTURE_IMAGE_UNITS) : 0u;
            stageMax[kTexStageCS] = has43 ? queryLimit(GL_MAX_COMPUTE_TEXTURE_IMAGE_UNITS) : 0u;

            const uint32_t psCount = std::min(stageMax[kTexStagePS], combined);
            const uint32_t perStage = (combined - psCount) / (kTexStageCount - 1);

            uint32_t base = 0;
            for (uint32_t stage = 0; stage < kTexStageCount; ++stage)
            {
                const uint32_t count = (stage == kTexStagePS) ? psCount : std::min(stageMax[stage], perStage);
                mTexUnitBase[stage] = base;
                mTexUnitCount[stage] = count;
                base += count;
            }

            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE,
                "Texture units: combined=%u, PS=%u@%u, VS=%u@%u, GS=%u@%u, HS=%u@%u, DS=%u@%u, CS=%u@%u",
                combined,
                mTexUnitCount[kTexStagePS], mTexUnitBase[kTexStagePS],
                mTexUnitCount[kTexStageVS], mTexUnitBase[kTexStageVS],
                mTexUnitCount[kTexStageGS], mTexUnitBase[kTexStageGS],
                mTexUnitCount[kTexStageHS], mTexUnitBase[kTexStageHS],
                mTexUnitCount[kTexStageDS], mTexUnitBase[kTexStageDS],
                mTexUnitCount[kTexStageCS], mTexUnitBase[kTexStageCS]);
        }

        // 各格式的 MSAA 上限；GL_SAMPLES 按降序返回，只取第一个就是上限。
        // 驱动不支持 ARB_internalformat_query 时退回按颜色 / 深度区分的全局上限
        {
            auto queryLimit = [](GLenum pname) -> uint32_t
            {
                GLint value = 0;
                glGetIntegerv(pname, &value);
                return value > 0 ? static_cast<uint32_t>(value) : 0u;
            };
            auto querySamples = [](GLenum target, GLenum internalFmt) -> uint32_t
            {
                GLint count = 0;
                glGetInternalformativ(target, internalFmt, GL_NUM_SAMPLE_COUNTS, 1, &count);
                if (count <= 0)
                {
                    return 0u;
                }
                GLint samples = 0;
                glGetInternalformativ(target, internalFmt, GL_SAMPLES, 1, &samples);
                return samples > 0 ? static_cast<uint32_t>(samples) : 0u;
            };

            const bool hasQuery = (glad_glGetInternalformativ != nullptr);
            const uint32_t maxColorSamples = queryLimit(GL_MAX_COLOR_TEXTURE_SAMPLES);
            const uint32_t maxDepthSamples = queryLimit(GL_MAX_DEPTH_TEXTURE_SAMPLES);

            for (uint32_t i = 0; i < kPixelFormatCount; ++i)
            {
                const PixelFormat format = static_cast<PixelFormat>(i);
                const GLenum internalFmt = GL4Mapping::getInternalFormat(format);
                if (internalFmt == GL_NONE || PixelFormatUtil::isCompressed(format))
                {
                    continue;
                }

                if (hasQuery)
                {
                    mMaxTextureSamples[i] = querySamples(GL_TEXTURE_2D_MULTISAMPLE, internalFmt);
                    mMaxArrayTextureSamples[i] = querySamples(GL_TEXTURE_2D_MULTISAMPLE_ARRAY, internalFmt);
                }
                else
                {
                    const uint32_t limit = GL4Mapping::isDepthFormat(format) ? maxDepthSamples : maxColorSamples;
                    mMaxTextureSamples[i] = limit;
                    mMaxArrayTextureSamples[i] = limit;
                }
            }

            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE,
                "MSAA limits: RGBA8=%u, D24S8=%u, D32F=%u (internalformat query %s)",
                mMaxTextureSamples[static_cast<uint32_t>(PixelFormat::E_PF_R8G8B8A8)],
                mMaxTextureSamples[static_cast<uint32_t>(PixelFormat::E_PF_D24_UNORM_S8_UINT)],
                mMaxTextureSamples[static_cast<uint32_t>(PixelFormat::E_PF_D32_FLOAT)],
                hasQuery ? "available" : "unavailable");
        }

        for (uint32_t i = 0; i < kPixelFormatCount; ++i)
        {
            mCapabilities.formatSupport[i] = queryFormatSupport(static_cast<PixelFormat>(i), has43);
        }
        mCapabilities.logFormatSupport(LOG_TAG_GL4CONTEXTBASE);

        while (glGetError() != GL_NO_ERROR) {}
    }

    //--------------------------------------------------------------------------

    uint32_t GL4ContextBase::queryFormatSupport(PixelFormat format, bool has43) const
    {
        const GLenum internalFmt = GL4Mapping::getInternalFormat(format);
        if (internalFmt == GL_NONE)
        {
            return kFormatSupportNone;
        }

        if (PixelFormatUtil::isCompressed(format))
        {
            // 压缩格式只能采样，按扩展判断即可：RGTC 从 3.0、BPTC 从 4.2 起是核心功能
            // （glad 只生成到 3.3 的版本标记，4.3 以下看扩展字符串），
            // S3TC 始终是扩展，它的 sRGB 变体还要 GL_EXT_texture_sRGB
            bool available = true;
            switch (format)
            {
            case PixelFormat::E_PF_BC1_UNORM:
            case PixelFormat::E_PF_BC2_UNORM:
            case PixelFormat::E_PF_BC3_UNORM:
                available = GLAD_GL_EXT_texture_compression_s3tc != 0;
                break;
            case PixelFormat::E_PF_BC1_SRGB:
            case PixelFormat::E_PF_BC2_SRGB:
            case PixelFormat::E_PF_BC3_SRGB:
                available = GLAD_GL_EXT_texture_compression_s3tc != 0 && GLAD_GL_EXT_texture_sRGB != 0;
                break;
            case PixelFormat::E_PF_BC6H_UF16:
            case PixelFormat::E_PF_BC6H_SF16:
            case PixelFormat::E_PF_BC7_UNORM:
            case PixelFormat::E_PF_BC7_SRGB:
                available = has43 || GLAD_GL_ARB_texture_compression_bptc != 0;
                break;
            default:
                break;
            }
            return available ? (kFormatSupportTexture | kFormatSupportLinearFilter) : kFormatSupportNone;
        }

        const bool isDepth = PixelFormatUtil::isDepthFormat(format);
        const bool isInteger = PixelFormatUtil::isIntegerFormat(format);
        // 整数格式与 D3D11 一致不给 MSAA：D3D11 的 ResolveSubresource 不支持整数格式
        const bool hasMSAA = mMaxTextureSamples[static_cast<uint32_t>(format)] > 1 && !isInteger;
        // image load / store 没有 sRGB 格式，要靠 texture view 换成线性格式，本后端未实现
        const bool allowUAV = !PixelFormatUtil::isSRGB(format);

        uint32_t result = kFormatSupportNone;

        if (has43)
        {
            // ARB_internalformat_query2 从 GL 4.3 起是核心功能
            auto query = [internalFmt](GLenum target, GLenum pname) -> GLint
            {
                GLint value = GL_NONE;
                glGetInternalformativ(target, internalFmt, pname, 1, &value);
                return value;
            };
            // CAVEAT 表示能用但可能走慢路径，这里也算支持
            auto supported = [](GLint value) -> bool
            {
                return value == GL_FULL_SUPPORT || value == GL_CAVEAT_SUPPORT;
            };

            if (query(GL_TEXTURE_2D, GL_INTERNALFORMAT_SUPPORTED) != GL_TRUE)
            {
                return kFormatSupportNone;
            }

            if (supported(query(GL_TEXTURE_2D, GL_FRAGMENT_TEXTURE)))
            {
                result |= kFormatSupportTexture;
            }
            if (supported(query(GL_TEXTURE_2D, GL_FILTER)))
            {
                result |= kFormatSupportLinearFilter;
            }

            if (isDepth)
            {
                if (query(GL_TEXTURE_2D, GL_DEPTH_RENDERABLE) == GL_TRUE)
                {
                    result |= kFormatSupportDepthStencil;
                }
            }
            else
            {
                if (query(GL_TEXTURE_2D, GL_COLOR_RENDERABLE) == GL_TRUE)
                {
                    result |= kFormatSupportRenderTarget;
                    if (supported(query(GL_TEXTURE_2D, GL_FRAMEBUFFER_BLEND)))
                    {
                        result |= kFormatSupportBlend;
                    }
                }
                if (mCapabilities.supportsUnorderedAccess && allowUAV
                    && supported(query(GL_TEXTURE_2D, GL_SHADER_IMAGE_STORE)))
                {
                    result |= kFormatSupportUnorderedAccess;
                }
                if (mCapabilities.supportsStructuredBuffer && allowUAV
                    && query(GL_TEXTURE_BUFFER, GL_INTERNALFORMAT_SUPPORTED) == GL_TRUE)
                {
                    result |= kFormatSupportTypedBuffer;
                }
            }
        }
        else
        {
            // 没有 query2 时按 GL 规范的必选格式表估计：引擎登记的格式都是必选纹理格式，
            // 颜色格式都可渲染；UAV 与 typed 缓冲本身就要求 4.3，不会走到这里
            result |= kFormatSupportTexture;
            if (isDepth)
            {
                result |= kFormatSupportDepthStencil;
            }
            else
            {
                result |= kFormatSupportRenderTarget;
                if (!isInteger)
                {
                    result |= kFormatSupportLinearFilter | kFormatSupportBlend;
                }
            }
        }

        if (hasMSAA && (result & (kFormatSupportRenderTarget | kFormatSupportDepthStencil)) != 0)
        {
            result |= kFormatSupportMultisample;
        }

        // glGenerateTextureMipmap 要求可过滤的颜色渲染目标
        if ((result & (kFormatSupportRenderTarget | kFormatSupportLinearFilter))
            == (kFormatSupportRenderTarget | kFormatSupportLinearFilter))
        {
            result |= kFormatSupportGenerateMips;
        }

        return result;
    }

    //--------------------------------------------------------------------------

    void GL4ContextBase::syncWindowResetNotificationStrategy(const char *contextName)
    {
        const char *tag = (contextName != nullptr) ? contextName : "window";
        const bool hasResetEntry = hasGraphicsResetStatusEntry();
        bool strategyQueryValid = false;
        const GLenum windowStrategy = queryCurrentResetNotificationStrategy(mHasGL45, strategyQueryValid);
        const GLenum effectiveWindowStrategy = strategyQueryValid ? windowStrategy : GL_NO_RESET_NOTIFICATION;

        const bool matchesDummy = (effectiveWindowStrategy == mResetNotificationStrategy);
        if (!matchesDummy)
        {
            mResetNotificationStrategyConsistent = false;
        }

        const bool windowSupportsReset = hasResetEntry
            && strategyQueryValid
            && (windowStrategy == GL_LOSE_CONTEXT_ON_RESET);

        if (mCapabilities.supportsDeviceLostDetection && windowSupportsReset && matchesDummy)
        {
            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE,
                "GL4 [%s] context verified reset notification strategy: %s (0x%04X), consistent with dummy context.",
                tag,
                getResetNotificationStrategyName(windowStrategy),
                static_cast<unsigned int>(windowStrategy));
        }
        else if (mCapabilities.supportsDeviceLostDetection)
        {
            // 窗口上下文回退或策略不一致：单调降级为不支持，避免虚报能力
            mCapabilities.supportsDeviceLostDetection = false;
            mResetNotificationStrategy = effectiveWindowStrategy;
            T3D_LOG_WARNING(LOG_TAG_GL4CONTEXTBASE,
                "GL4 [%s] context downgraded device lost detection to unsupported: hasEntry=%d, queryValid=%d, windowStrategy=%s (0x%04X), matchesDummy=%d.",
                tag,
                hasResetEntry ? 1 : 0,
                strategyQueryValid ? 1 : 0,
                getResetNotificationStrategyName(effectiveWindowStrategy),
                static_cast<unsigned int>(effectiveWindowStrategy),
                matchesDummy ? 1 : 0);
        }
        else
        {
            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE,
                "GL4 [%s] context keeps device lost detection unsupported: queryValid=%d, windowStrategy=%s (0x%04X), matchesDummy=%d.",
                tag,
                strategyQueryValid ? 1 : 0,
                getResetNotificationStrategyName(effectiveWindowStrategy),
                static_cast<unsigned int>(effectiveWindowStrategy),
                matchesDummy ? 1 : 0);
        }
    }

    //--------------------------------------------------------------------------

    uint32_t GL4ContextBase::getMaxTextureSamples(PixelFormat format, bool isArray) const
    {
        const uint32_t index = static_cast<uint32_t>(format);
        if (index >= kPixelFormatCount)
        {
            return 0;
        }
        return isArray ? mMaxArrayTextureSamples[index] : mMaxTextureSamples[index];
    }

    //--------------------------------------------------------------------------

    TResult GL4ContextBase::initDummyContext()
    {
        TResult ret = T3D_OK;

        do
        {
#if defined(T3D_OS_WINDOWS)
            // 注册一个不可见的 dummy 窗口类
            const wchar_t *className = L"Tiny3DGL4DummyWindow";
            WNDCLASSW wc = {};
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = className;
            RegisterClassW(&wc);

            // 创建不可见的 dummy 窗口
            mDummyHWND = CreateWindowExW(
                0, className, L"", WS_POPUP,
                0, 0, 1, 1,
                nullptr, nullptr, wc.hInstance, nullptr);
            if (mDummyHWND == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "Failed to create dummy window !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }

            mDummyHDC = GetDC(mDummyHWND);
            if (mDummyHDC == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "Failed to get dummy HDC !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }

            // 设置像素格式（必须与正式窗口兼容）
            PIXELFORMATDESCRIPTOR pfd = {};
            pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
            pfd.nVersion = 1;
            pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
            pfd.iPixelType = PFD_TYPE_RGBA;
            pfd.cColorBits = 32;
            pfd.cDepthBits = 24;
            pfd.cStencilBits = 8;
            pfd.iLayerType = PFD_MAIN_PLANE;

            int pixelFormat = ChoosePixelFormat(mDummyHDC, &pfd);
            if (pixelFormat == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "ChoosePixelFormat failed for dummy window !");
                ret = T3D_ERR_GL4_SET_PIXEL_FORMAT;
                break;
            }

            if (!SetPixelFormat(mDummyHDC, pixelFormat, &pfd))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "SetPixelFormat failed for dummy window !");
                ret = T3D_ERR_GL4_SET_PIXEL_FORMAT;
                break;
            }

            // 创建 GL 上下文
            mDummyHGLRC = wglCreateContext(mDummyHDC);
            if (mDummyHGLRC == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "wglCreateContext failed for dummy window !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }

            if (!wglMakeCurrent(mDummyHDC, mDummyHGLRC))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "wglMakeCurrent failed for dummy window !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }

            // 加载 GLAD
            // 注意：wglGetProcAddress 只能加载 GL 1.2+ 扩展函数，
            // GL 1.1 核心函数（glGenTextures 等）需要从 opengl32.dll 获取。
            // 这里用组合 loader 解决此问题。
            {
                static HMODULE hOpenGL32 = LoadLibrary(TEXT("opengl32.dll"));
                auto combinedLoader = [](const char *name) -> void*
                {
                    // 优先尝试 wglGetProcAddress（GL 1.2+ 扩展）
                    void *proc = (void *)wglGetProcAddress(name);
                    if (proc == nullptr
                        || proc == (void *)0x1 || proc == (void *)0x2
                        || proc == (void *)0x3 || proc == (void *)-1)
                    {
                        // 回退到从 opengl32.dll 加载（GL 1.0/1.1 核心函数）
                        static HMODULE hGL = LoadLibrary(TEXT("opengl32.dll"));
                        proc = (void *)GetProcAddress(hGL, name);
                    }
                    return proc;
                };

                if (!gladLoadGLLoader((GLADloadproc)+combinedLoader))
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "gladLoadGLLoader failed !");
                    ret = T3D_ERR_GL4_GLAD_LOAD;
                    break;
                }
            }

#elif defined(T3D_OS_LINUX)
            mDummyDisplay = XOpenDisplay(nullptr);
            if (mDummyDisplay == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "XOpenDisplay failed for dummy !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }

            int screen = DefaultScreen(mDummyDisplay);
            int attribs[] = {
                GLX_RGBA,
                GLX_RED_SIZE, 8,
                GLX_GREEN_SIZE, 8,
                GLX_BLUE_SIZE, 8,
                GLX_ALPHA_SIZE, 8,
                GLX_DEPTH_SIZE, 24,
                GLX_STENCIL_SIZE, 8,
                GLX_DOUBLEBUFFER,
                None
            };

            XVisualInfo *vi = glXChooseVisual(mDummyDisplay, screen, attribs);
            if (vi == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "glXChooseVisual failed for dummy !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }

            ::Window rootWin = RootWindow(mDummyDisplay, screen);
            XSetWindowAttributes swa = {};
            swa.colormap = XCreateColormap(mDummyDisplay, rootWin, vi->visual, AllocNone);
            mDummyWindow = XCreateWindow(mDummyDisplay, rootWin,
                0, 0, 1, 1, 0, vi->depth, InputOutput, vi->visual,
                CWColormap, &swa);

            mDummyGLXContext = glXCreateContext(mDummyDisplay, vi, nullptr, GL_TRUE);
            XFree(vi);

            if (mDummyGLXContext == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "glXCreateContext failed for dummy !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }

            if (!glXMakeCurrent(mDummyDisplay, mDummyWindow, mDummyGLXContext))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "glXMakeCurrent failed for dummy !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }

            if (!gladLoadGLLoader((GLADloadproc)glXGetProcAddress))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "gladLoadGLLoader failed !");
                ret = T3D_ERR_GL4_GLAD_LOAD;
                break;
            }
#endif

            mGLADLoaded = true;

#if defined(T3D_OS_WINDOWS)
            // 获取 WGL 扩展函数指针（用于 MSAA 像素格式选择、Core Profile 创建与 robustness 核对）
            mWglChoosePixelFormatARB = (PFNWGLCHOOSEPIXELFORMATARBPROC)wglGetProcAddress("wglChoosePixelFormatARB");
            mWglGetExtensionsStringARB = (PFNWGLGETEXTENSIONSSTRINGARBPROC)wglGetProcAddress("wglGetExtensionsStringARB");
            mWglCreateContextAttribsARB = (PFNWGLCREATECONTEXTATTRIBSARBPROC)wglGetProcAddress("wglCreateContextAttribsARB");

            const char *wglExtensions = nullptr;
            if (mWglGetExtensionsStringARB != nullptr)
            {
                wglExtensions = mWglGetExtensionsStringARB(mDummyHDC);
            }
            else
            {
                auto wglGetExtEXT = (PFNWGLGETEXTENSIONSSTRINGEXTPROC)wglGetProcAddress("wglGetExtensionsStringEXT");
                if (wglGetExtEXT != nullptr)
                {
                    wglExtensions = wglGetExtEXT();
                }
            }
            mHasWglCreateContextRobustness = hasExtensionToken(wglExtensions, "WGL_ARB_create_context_robustness");
            mUseLoseContextOnReset = false;

            if (mWglChoosePixelFormatARB != nullptr)
            {
                T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE, "wglChoosePixelFormatARB is available, MSAA pixel format selection enabled.");
            }
            else
            {
                T3D_LOG_WARNING(LOG_TAG_GL4CONTEXTBASE, "wglChoosePixelFormatARB is NOT available, MSAA will be disabled for render windows.");
            }

            if (mHasWglCreateContextRobustness)
            {
                T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE, "WGL_ARB_create_context_robustness is supported, will request WGL_LOSE_CONTEXT_ON_RESET_ARB.");
            }
            else
            {
                T3D_LOG_WARNING(LOG_TAG_GL4CONTEXTBASE, "WGL_ARB_create_context_robustness is NOT available, device lost notification will downgrade.");
            }

            // 升级 dummy 上下文为 Core Profile（RenderDoc 要求通过 wglCreateContextAttribsARB 创建）
            if (mWglCreateContextAttribsARB != nullptr)
            {
                int contextFlags = 0;
#if defined(T3D_DEBUG)
                contextFlags |= WGL_CONTEXT_DEBUG_BIT_ARB;
#endif
                auto createDummyCoreContext = [&](bool withLoseOnReset) -> HGLRC
                {
                    int attribs[16] {};
                    int idx = 0;
                    attribs[idx++] = WGL_CONTEXT_MAJOR_VERSION_ARB;
                    attribs[idx++] = 4;
                    attribs[idx++] = WGL_CONTEXT_MINOR_VERSION_ARB;
                    attribs[idx++] = 5;
                    attribs[idx++] = WGL_CONTEXT_FLAGS_ARB;
                    attribs[idx++] = contextFlags;
                    attribs[idx++] = WGL_CONTEXT_PROFILE_MASK_ARB;
                    attribs[idx++] = WGL_CONTEXT_CORE_PROFILE_BIT_ARB;
                    if (withLoseOnReset)
                    {
                        attribs[idx++] = WGL_CONTEXT_RESET_NOTIFICATION_STRATEGY_ARB;
                        attribs[idx++] = WGL_LOSE_CONTEXT_ON_RESET_ARB;
                    }
                    attribs[idx++] = 0;
                    return mWglCreateContextAttribsARB(mDummyHDC, nullptr, attribs);
                };

                HGLRC coreRC = nullptr;
                bool createdWithLoseOnReset = false;

                if (mHasWglCreateContextRobustness)
                {
                    coreRC = createDummyCoreContext(true);
                    if (coreRC != nullptr)
                    {
                        createdWithLoseOnReset = true;
                    }
                    else
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4CONTEXTBASE,
                            "wglCreateContextAttribsARB failed with WGL_LOSE_CONTEXT_ON_RESET_ARB (GetLastError=%lu), retrying without reset notification strategy (device lost detection will downgrade).",
                            static_cast<unsigned long>(::GetLastError()));
                    }
                }

                if (coreRC == nullptr)
                {
                    coreRC = createDummyCoreContext(false);
                }

                if (coreRC != nullptr)
                {
                    if (wglMakeCurrent(mDummyHDC, coreRC))
                    {
                        wglDeleteContext(mDummyHGLRC);
                        mDummyHGLRC = coreRC;
                        mUseLoseContextOnReset = createdWithLoseOnReset;
                        T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE,
                            "Dummy context upgraded to OpenGL 4.5 Core Profile (resetStrategy=%s, RenderDoc compatible).",
                            mUseLoseContextOnReset ? "WGL_LOSE_CONTEXT_ON_RESET_ARB" : "default/GL_NO_RESET_NOTIFICATION");
                    }
                    else
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4CONTEXTBASE,
                            "wglMakeCurrent failed for Core Profile 4.5 dummy context (GetLastError=%lu), keeping legacy context (device lost detection will downgrade).",
                            static_cast<unsigned long>(::GetLastError()));
                        wglDeleteContext(coreRC);
                        wglMakeCurrent(mDummyHDC, mDummyHGLRC);
                    }
                }
                else
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4CONTEXTBASE,
                        "wglCreateContextAttribsARB failed for Core Profile 4.5 (GetLastError=%lu), keeping legacy context (device lost detection will downgrade).",
                        static_cast<unsigned long>(::GetLastError()));
                }
            }
            else
            {
                T3D_LOG_WARNING(LOG_TAG_GL4CONTEXTBASE, "wglCreateContextAttribsARB is NOT available, RenderDoc may not work and device lost detection will downgrade.");
            }
#endif

            setupDebugOutput("dummy");

            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE, "OpenGL Vendor: %s", glGetString(GL_VENDOR));
            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE, "OpenGL Renderer: %s", glGetString(GL_RENDERER));
            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE, "OpenGL Version: %s", glGetString(GL_VERSION));
            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE, "GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
            T3D_LOG_INFO(LOG_TAG_GL4CONTEXTBASE, "GL4 dummy context initialized.");

        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void GL4ContextBase::makeDummyCurrent()
    {
#if defined(T3D_OS_WINDOWS)
        if (mDummyHDC != nullptr && mDummyHGLRC != nullptr)
        {
            wglMakeCurrent(mDummyHDC, mDummyHGLRC);
        }
#elif defined(T3D_OS_LINUX)
        if (mDummyDisplay != nullptr && mDummyWindow != 0 && mDummyGLXContext != nullptr)
        {
            glXMakeCurrent(mDummyDisplay, mDummyWindow, mDummyGLXContext);
        }
#endif
    }

    //--------------------------------------------------------------------------

    void GL4ContextBase::destroyDummyContext()
    {
#if defined(T3D_OS_WINDOWS)
        if (mDummyHGLRC != nullptr)
        {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(mDummyHGLRC);
            mDummyHGLRC = nullptr;
        }

        if (mDummyHDC != nullptr && mDummyHWND != nullptr)
        {
            ReleaseDC(mDummyHWND, mDummyHDC);
            mDummyHDC = nullptr;
        }

        if (mDummyHWND != nullptr)
        {
            DestroyWindow(mDummyHWND);
            mDummyHWND = nullptr;
            UnregisterClassW(L"Tiny3DGL4DummyWindow", GetModuleHandleW(nullptr));
        }
#elif defined(T3D_OS_LINUX)
        if (mDummyGLXContext != nullptr)
        {
            glXMakeCurrent(mDummyDisplay, None, nullptr);
            glXDestroyContext(mDummyDisplay, mDummyGLXContext);
            mDummyGLXContext = nullptr;
        }

        if (mDummyWindow != 0)
        {
            XDestroyWindow(mDummyDisplay, mDummyWindow);
            mDummyWindow = 0;
        }

        if (mDummyDisplay != nullptr)
        {
            XCloseDisplay(mDummyDisplay);
            mDummyDisplay = nullptr;
        }
#endif
    }

    //--------------------------------------------------------------------------

    TResult GL4ContextBase::compileShader(ShaderVariant *shader)
    {
        size_t bytesLength = 0;
        const char *bytes = shader->getBytesCode(bytesLength);
        shader->setBytesCode(bytes, bytesLength);

        return glslangCompileAndReflect(shader);
    }

    //--------------------------------------------------------------------------

    TResult GL4ContextBase::glslangCompileAndReflect(ShaderVariant *shader)
    {
        TResult ret = T3D_OK;

        do
        {
            EShLanguage glslangStage;
            switch (shader->getShaderStage())
            {
            case SHADER_STAGE::kVertex:   glslangStage = EShLangVertex; break;
            case SHADER_STAGE::kPixel:    glslangStage = EShLangFragment; break;
            case SHADER_STAGE::kGeometry: glslangStage = EShLangGeometry; break;
            case SHADER_STAGE::kHull:     glslangStage = EShLangTessControl; break;
            case SHADER_STAGE::kDomain:   glslangStage = EShLangTessEvaluation; break;
            case SHADER_STAGE::kCompute:  glslangStage = EShLangCompute; break;
            default:
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "glslangCompileAndReflect: unsupported shader stage !");
                ret = T3D_ERR_GL4_SHADER_REFLECTION;
                break;
            }

            if (T3D_FAILED(ret))
                break;

            size_t bytesLength = 0;
            const char *source = shader->getBytesCode(bytesLength);

            glslang::TShader glslangShader(glslangStage);
            int sourceLen = static_cast<int>(bytesLength);
            glslangShader.setStringsWithLengths(&source, &sourceLen, 1);

            // 用实际 GL 上限覆盖 glslang 的规范最低值，否则合法 shader 会被误判。
            // 查不到（能力位不支持）就留着默认值，别用 0 去卡。
            TBuiltInResource resources = *GetDefaultResources();
            auto raise = [](int &dst, int actual)
            {
                if (actual > dst) { dst = actual; }
            };
            raise(resources.maxAtomicCounterBindings, mGLSLangLimits.atomicCounterBindings);
            raise(resources.maxComputeAtomicCounters, mGLSLangLimits.computeAtomicCounters);
            raise(resources.maxComputeAtomicCounterBuffers, mGLSLangLimits.computeAtomicCounterBuffers);
            raise(resources.maxFragmentAtomicCounters, mGLSLangLimits.fragmentAtomicCounters);
            raise(resources.maxFragmentAtomicCounterBuffers, mGLSLangLimits.fragmentAtomicCounterBuffers);
            raise(resources.maxCombinedAtomicCounters, mGLSLangLimits.combinedAtomicCounters);
            raise(resources.maxCombinedAtomicCounterBuffers, mGLSLangLimits.combinedAtomicCounterBuffers);
            raise(resources.maxFragmentImageUniforms, mGLSLangLimits.fragmentImageUniforms);
            raise(resources.maxCombinedImageUniforms, mGLSLangLimits.combinedImageUniforms);
            raise(resources.maxCombinedShaderOutputResources, mGLSLangLimits.combinedShaderOutputResources);
            raise(resources.maxImageUnits, mGLSLangLimits.imageUnits);
            raise(resources.maxComputeWorkGroupCountX, mGLSLangLimits.maxComputeWorkGroupCount[0]);
            raise(resources.maxComputeWorkGroupCountY, mGLSLangLimits.maxComputeWorkGroupCount[1]);
            raise(resources.maxComputeWorkGroupCountZ, mGLSLangLimits.maxComputeWorkGroupCount[2]);
            raise(resources.maxComputeWorkGroupSizeX, mGLSLangLimits.maxComputeWorkGroupSize[0]);
            raise(resources.maxComputeWorkGroupSizeY, mGLSLangLimits.maxComputeWorkGroupSize[1]);
            raise(resources.maxComputeWorkGroupSizeZ, mGLSLangLimits.maxComputeWorkGroupSize[2]);

            const int glslVersion = (shader->getShaderStage() == SHADER_STAGE::kCompute) ? 430 : 400;
            if (!glslangShader.parse(&resources, glslVersion, false, EShMsgDefault))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "glslang parse error:\n%s", glslangShader.getInfoLog());
                ret = T3D_ERR_GL4_SHADER_REFLECTION;
                break;
            }

            glslang::TProgram program;
            program.addShader(&glslangShader);

            if (!program.link(EShMsgDefault))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "glslang link error:\n%s", program.getInfoLog());
                ret = T3D_ERR_GL4_SHADER_REFLECTION;
                break;
            }

            if (!program.buildReflection(EShReflectionAllBlockVariables | EShReflectionSeparateBuffers))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "glslang buildReflection failed !");
                ret = T3D_ERR_GL4_SHADER_REFLECTION;
                break;
            }

            GlslangReflectionData data;

            if (shader->getShaderStage() == SHADER_STAGE::kCompute)
            {
                data.localSize[0] = program.getLocalSize(0);
                data.localSize[1] = program.getLocalSize(1);
                data.localSize[2] = program.getLocalSize(2);
            }

            int numBlocks = program.getNumUniformBlocks();
            data.blocks.resize(numBlocks);
            for (int i = 0; i < numBlocks; ++i)
            {
                const auto &block = program.getUniformBlock(i);
                data.blocks[i].name = block.name.c_str();
                data.blocks[i].size = block.size;
            }

            int numUniforms = program.getNumUniformVariables();
            data.uniforms.resize(numUniforms);
            for (int i = 0; i < numUniforms; ++i)
            {
                const auto &uniform = program.getUniform(i);
                data.uniforms[i].name = uniform.name.c_str();
                data.uniforms[i].glDefineType = uniform.glDefineType;
                data.uniforms[i].offset = uniform.offset;
                data.uniforms[i].size = uniform.size;
                data.uniforms[i].blockIndex = uniform.index;
                data.uniforms[i].arrayStride = uniform.arrayStride;
                data.uniforms[i].binding = uniform.getBinding();
            }

            int numBufferBlocks = program.getNumBufferBlocks();
            data.bufferBlocks.resize(numBufferBlocks);
            for (int i = 0; i < numBufferBlocks; ++i)
            {
                const auto &block = program.getBufferBlock(i);
                data.bufferBlocks[i].name = block.name.c_str();
                data.bufferBlocks[i].binding = block.getBinding();
                data.bufferBlocks[i].size = block.size;
                const glslang::TType *blockType = block.getType();
                data.bufferBlocks[i].isReadOnly = (blockType != nullptr && blockType->getQualifier().isReadOnly());
            }

            int numBufVars = program.getNumBufferVariables();
            for (int i = 0; i < numBufVars; ++i)
            {
                const auto &var = program.getBufferVariable(i);
                if (var.index >= 0 && var.index < numBufferBlocks)
                {
                    uint32_t stride = 0;
                    if (var.topLevelArrayStride > 0)
                    {
                        stride = static_cast<uint32_t>(var.topLevelArrayStride);
                    }
                    else if (var.arrayStride > 0)
                    {
                        stride = static_cast<uint32_t>(var.arrayStride);
                    }
                    if (stride > 0 && data.bufferBlocks[var.index].elementStride == 0)
                    {
                        data.bufferBlocks[var.index].elementStride = stride;
                    }
                }
            }

            int numAtomicCounters = program.getNumAtomicCounters();
            data.atomicCounterBindings.resize(numAtomicCounters);
            for (int i = 0; i < numAtomicCounters; ++i)
            {
                data.atomicCounterBindings[i] = program.getAtomicCounter(i).getBinding();
            }

            mReflectionCache[shader] = std::move(data);

        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool GL4ContextBase::mapSamplerGLType(GLenum glDefineType, TEXTURE_TYPE &outTexType)
    {
        switch (glDefineType)
        {
        case GL_SAMPLER_1D:
        case GL_SAMPLER_1D_SHADOW:
        case GL_SAMPLER_1D_ARRAY:
        case GL_SAMPLER_1D_ARRAY_SHADOW:
        case GL_INT_SAMPLER_1D:
        case GL_INT_SAMPLER_1D_ARRAY:
        case GL_UNSIGNED_INT_SAMPLER_1D:
        case GL_UNSIGNED_INT_SAMPLER_1D_ARRAY:
            outTexType = TEXTURE_TYPE::TT_1D;
            return true;
        case GL_SAMPLER_2D:
        case GL_SAMPLER_2D_SHADOW:
        case GL_SAMPLER_2D_MULTISAMPLE:
        case GL_INT_SAMPLER_2D:
        case GL_INT_SAMPLER_2D_MULTISAMPLE:
        case GL_UNSIGNED_INT_SAMPLER_2D:
        case GL_UNSIGNED_INT_SAMPLER_2D_MULTISAMPLE:
            outTexType = TEXTURE_TYPE::TT_2D;
            return true;
        case GL_SAMPLER_2D_ARRAY:
        case GL_SAMPLER_2D_ARRAY_SHADOW:
        case GL_SAMPLER_2D_MULTISAMPLE_ARRAY:
        case GL_INT_SAMPLER_2D_ARRAY:
        case GL_INT_SAMPLER_2D_MULTISAMPLE_ARRAY:
        case GL_UNSIGNED_INT_SAMPLER_2D_ARRAY:
        case GL_UNSIGNED_INT_SAMPLER_2D_MULTISAMPLE_ARRAY:
            outTexType = TEXTURE_TYPE::TT_2D_ARRAY;
            return true;
        case GL_SAMPLER_3D:
        case GL_INT_SAMPLER_3D:
        case GL_UNSIGNED_INT_SAMPLER_3D:
            outTexType = TEXTURE_TYPE::TT_3D;
            return true;
        case GL_SAMPLER_CUBE:
        case GL_SAMPLER_CUBE_SHADOW:
        case GL_INT_SAMPLER_CUBE:
        case GL_UNSIGNED_INT_SAMPLER_CUBE:
            outTexType = TEXTURE_TYPE::TT_CUBE;
            return true;
        case GL_SAMPLER_CUBE_MAP_ARRAY_ARB:
        case GL_SAMPLER_CUBE_MAP_ARRAY_SHADOW_ARB:
        case GL_INT_SAMPLER_CUBE_MAP_ARRAY_ARB:
        case GL_UNSIGNED_INT_SAMPLER_CUBE_MAP_ARRAY_ARB:
            outTexType = TEXTURE_TYPE::TT_CUBE_ARRAY;
            return true;
        default:
            break;
        }
        return false;
    }

    //--------------------------------------------------------------------------

    bool GL4ContextBase::isSamplerBufferGLType(GLenum glDefineType)
    {
        switch (glDefineType)
        {
        case GL_SAMPLER_BUFFER:
        case GL_INT_SAMPLER_BUFFER:
        case GL_UNSIGNED_INT_SAMPLER_BUFFER:
            return true;
        default:
            break;
        }
        return false;
    }

    //--------------------------------------------------------------------------

    bool GL4ContextBase::isImageGLType(GLenum glDefineType, bool &outIsBuffer)
    {
        outIsBuffer = false;
        switch (glDefineType)
        {
        case GL_IMAGE_BUFFER:
        case GL_INT_IMAGE_BUFFER:
        case GL_UNSIGNED_INT_IMAGE_BUFFER:
            outIsBuffer = true;
            return true;
        case GL_IMAGE_1D:
        case GL_IMAGE_2D:
        case GL_IMAGE_3D:
        case GL_IMAGE_2D_RECT:
        case GL_IMAGE_CUBE:
        case GL_IMAGE_1D_ARRAY:
        case GL_IMAGE_2D_ARRAY:
        case GL_IMAGE_CUBE_MAP_ARRAY:
        case GL_IMAGE_2D_MULTISAMPLE:
        case GL_IMAGE_2D_MULTISAMPLE_ARRAY:
        case GL_INT_IMAGE_1D:
        case GL_INT_IMAGE_2D:
        case GL_INT_IMAGE_3D:
        case GL_INT_IMAGE_2D_RECT:
        case GL_INT_IMAGE_CUBE:
        case GL_INT_IMAGE_1D_ARRAY:
        case GL_INT_IMAGE_2D_ARRAY:
        case GL_INT_IMAGE_CUBE_MAP_ARRAY:
        case GL_INT_IMAGE_2D_MULTISAMPLE:
        case GL_INT_IMAGE_2D_MULTISAMPLE_ARRAY:
        case GL_UNSIGNED_INT_IMAGE_1D:
        case GL_UNSIGNED_INT_IMAGE_2D:
        case GL_UNSIGNED_INT_IMAGE_3D:
        case GL_UNSIGNED_INT_IMAGE_2D_RECT:
        case GL_UNSIGNED_INT_IMAGE_CUBE:
        case GL_UNSIGNED_INT_IMAGE_1D_ARRAY:
        case GL_UNSIGNED_INT_IMAGE_2D_ARRAY:
        case GL_UNSIGNED_INT_IMAGE_CUBE_MAP_ARRAY:
        case GL_UNSIGNED_INT_IMAGE_2D_MULTISAMPLE:
        case GL_UNSIGNED_INT_IMAGE_2D_MULTISAMPLE_ARRAY:
            return true;
        default:
            break;
        }
        return false;
    }

    //--------------------------------------------------------------------------

    TResult GL4ContextBase::reflectShaderAllBindings(ShaderVariant *shader, ShaderConstantParams &constantParams, ShaderSamplerParams &samplerParams)
    {
        TResult ret = T3D_OK;

        do
        {
            auto itr = mReflectionCache.find(shader);
            if (itr == mReflectionCache.end())
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "reflectShaderAllBindings: no cached reflection data (compileShader not called?)");
                ret = T3D_ERR_GL4_SHADER_REFLECTION;
                break;
            }

            const GlslangReflectionData &data = itr->second;

            if (shader->getShaderStage() == SHADER_STAGE::kCompute
                && data.localSize[0] > 0 && data.localSize[1] > 0 && data.localSize[2] > 0)
            {
                shader->setThreadGroupSize(data.localSize[0], data.localSize[1], data.localSize[2]);
            }

            // Reflect Uniform Blocks (cbuffers) — iterate block members
            for (int blockIdx = 0; blockIdx < static_cast<int>(data.blocks.size()); ++blockIdx)
            {
                for (const auto &uniform : data.uniforms)
                {
                    if (uniform.blockIndex != blockIdx)
                        continue;

                    TEXTURE_TYPE unusedTexType = TEXTURE_TYPE::TT_2D;
                    bool unusedIsBuf = false;
                    if (mapSamplerGLType(static_cast<GLenum>(uniform.glDefineType), unusedTexType)
                        || isSamplerBufferGLType(static_cast<GLenum>(uniform.glDefineType))
                        || isImageGLType(static_cast<GLenum>(uniform.glDefineType), unusedIsBuf)
                        || uniform.glDefineType == GL_UNSIGNED_INT_ATOMIC_COUNTER)
                    {
                        continue;
                    }

                    const uint32_t elemCount = static_cast<uint32_t>(std::max(1, uniform.size));
                    const bool isArray = (elemCount > 1);
                    auto calcSize = [&](uint32_t elemBytes) -> uint32_t
                    {
                        if (isArray && uniform.arrayStride > 0)
                        {
                            return static_cast<uint32_t>(uniform.arrayStride) * elemCount;
                        }
                        return elemBytes * elemCount;
                    };

                    uint32_t dataSize = 0;
                    ShaderConstantParam::DATA_TYPE dataType = ShaderConstantParam::DATA_TYPE::DT_FLOAT;

                    switch (uniform.glDefineType)
                    {
                    case GL_FLOAT:
                        dataSize = calcSize(sizeof(float));
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_FLOAT_VEC2:
                        dataSize = calcSize(sizeof(float) * 2);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_FLOAT_VEC3:
                        dataSize = calcSize(sizeof(float) * 3);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_FLOAT_VEC4:
                        dataSize = calcSize(sizeof(float) * 4);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_VECTOR4_ARRAY : ShaderConstantParam::DATA_TYPE::DT_VECTOR4;
                        break;
                    case GL_FLOAT_MAT2:
                        dataSize = calcSize(sizeof(float) * 4);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_FLOAT_MAT2x3:
                    case GL_FLOAT_MAT3x2:
                        dataSize = calcSize(sizeof(float) * 6);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_FLOAT_MAT2x4:
                    case GL_FLOAT_MAT4x2:
                        dataSize = calcSize(sizeof(float) * 8);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_FLOAT_MAT3:
                        dataSize = calcSize(sizeof(float) * 9);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_FLOAT_MAT3x4:
                    case GL_FLOAT_MAT4x3:
                        dataSize = calcSize(sizeof(float) * 12);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_FLOAT_MAT4:
                        dataSize = calcSize(sizeof(float) * 16);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_MATRIX4_ARRAY : ShaderConstantParam::DATA_TYPE::DT_MATRIX4;
                        break;
                    case GL_INT:
                    case GL_UNSIGNED_INT:
                        dataSize = calcSize(sizeof(int));
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_INTEGER_ARRAY : ShaderConstantParam::DATA_TYPE::DT_INTEGER;
                        break;
                    case GL_INT_VEC2:
                    case GL_UNSIGNED_INT_VEC2:
                        dataSize = calcSize(sizeof(int) * 2);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_INTEGER_ARRAY : ShaderConstantParam::DATA_TYPE::DT_INTEGER;
                        break;
                    case GL_INT_VEC3:
                    case GL_UNSIGNED_INT_VEC3:
                        dataSize = calcSize(sizeof(int) * 3);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_INTEGER_ARRAY : ShaderConstantParam::DATA_TYPE::DT_INTEGER;
                        break;
                    case GL_INT_VEC4:
                    case GL_UNSIGNED_INT_VEC4:
                        dataSize = calcSize(sizeof(int) * 4);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_INTEGER_ARRAY : ShaderConstantParam::DATA_TYPE::DT_INTEGER;
                        break;
                    case GL_BOOL:
                        dataSize = calcSize(sizeof(int));
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_BOOL_ARRAY : ShaderConstantParam::DATA_TYPE::DT_BOOL;
                        break;
                    case GL_BOOL_VEC2:
                        dataSize = calcSize(sizeof(int) * 2);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_BOOL_ARRAY : ShaderConstantParam::DATA_TYPE::DT_BOOL;
                        break;
                    case GL_BOOL_VEC3:
                        dataSize = calcSize(sizeof(int) * 3);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_BOOL_ARRAY : ShaderConstantParam::DATA_TYPE::DT_BOOL;
                        break;
                    case GL_BOOL_VEC4:
                        dataSize = calcSize(sizeof(int) * 4);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_BOOL_ARRAY : ShaderConstantParam::DATA_TYPE::DT_BOOL;
                        break;
                    case GL_DOUBLE:
                        dataSize = calcSize(sizeof(double));
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_VEC2:
                        dataSize = calcSize(sizeof(double) * 2);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_VEC3:
                        dataSize = calcSize(sizeof(double) * 3);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_VEC4:
                        dataSize = calcSize(sizeof(double) * 4);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_MAT2:
                        dataSize = calcSize(sizeof(double) * 4);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_MAT2x3:
                    case GL_DOUBLE_MAT3x2:
                        dataSize = calcSize(sizeof(double) * 6);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_MAT2x4:
                    case GL_DOUBLE_MAT4x2:
                        dataSize = calcSize(sizeof(double) * 8);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_MAT3:
                        dataSize = calcSize(sizeof(double) * 9);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_MAT3x4:
                    case GL_DOUBLE_MAT4x3:
                        dataSize = calcSize(sizeof(double) * 12);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    case GL_DOUBLE_MAT4:
                        dataSize = calcSize(sizeof(double) * 16);
                        dataType = isArray ? ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY : ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                        break;
                    default:
                        dataSize = uniform.arrayStride > 0
                            ? static_cast<uint32_t>(uniform.arrayStride) * elemCount
                            : static_cast<uint32_t>(std::max(1, data.blocks[blockIdx].size - std::max(0, uniform.offset)));
                        dataType = ShaderConstantParam::DATA_TYPE::DT_STRUCT;
                        break;
                    }

                    // Convert SPIRV-Cross generated names back to original names
                    String cbufferName = data.blocks[blockIdx].name;
                    String cname = uniform.name;

                    if (StringUtil::startsWith(cbufferName, "type_"))
                    {
                        cbufferName = cbufferName.substr(5);
                    }

                    String::size_type dotPos = cname.find('.');
                    if (dotPos != String::npos)
                    {
                        cname = cname.substr(dotPos + 1);
                    }

                    String::size_type bracketPos = cname.find('[');
                    if (bracketPos != String::npos)
                    {
                        cname = cname.substr(0, bracketPos);
                    }

                    ShaderConstantParamPtr param = ShaderConstantParam::create(cbufferName, cname, blockIdx, dataSize, uniform.offset, dataType);
                    constantParams.emplace(param->getName(), param);

                    T3D_LOG_DEBUG(LOG_TAG_GL4CONTEXTBASE, "Shader reflection - UBO: %s -> %s, uniform: %s -> %s, type: %u, size: %u, offset: %d",
                        data.blocks[blockIdx].name.c_str(), cbufferName.c_str(), uniform.name.c_str(), cname.c_str(), dataType, dataSize, uniform.offset);
                }
            }

            // 按 GL 类型识别采样器。glslang 的 uniform.index 语义随版本变化，
            // 用它反推 standalone / block 成员不可靠，直接看类型。
            assignSamplerBindings(data, samplerParams, true);

            ShaderResourceParams resourceParams;

            for (const auto &uniform : data.uniforms)
            {
                TEXTURE_TYPE texType = TEXTURE_TYPE::TT_2D;
                if (mapSamplerGLType(static_cast<GLenum>(uniform.glDefineType), texType))
                {
                    continue;
                }

                if (isSamplerBufferGLType(static_cast<GLenum>(uniform.glDefineType)))
                {
                    const uint32_t binding = (uniform.binding >= 0) ? static_cast<uint32_t>(uniform.binding) : 0u;
                    ShaderResourceParamPtr param = ShaderResourceParam::create(
                        uniform.name, ShaderResourceParam::Kind::kTypedSRV, binding, 0, false);
                    resourceParams.emplace(uniform.name, param);

                    T3D_LOG_DEBUG(LOG_TAG_GL4CONTEXTBASE,
                        "Shader reflection - samplerBuffer resource: %s, kind: %u, binding: %u",
                        uniform.name.c_str(), static_cast<uint32_t>(ShaderResourceParam::Kind::kTypedSRV), binding);
                    continue;
                }

                bool isImageBuf = false;
                if (isImageGLType(static_cast<GLenum>(uniform.glDefineType), isImageBuf))
                {
                    const uint32_t binding = (uniform.binding >= 0) ? static_cast<uint32_t>(uniform.binding) : 0u;
                    const ShaderResourceParam::Kind kind = isImageBuf
                        ? ShaderResourceParam::Kind::kTypedUAV
                        : ShaderResourceParam::Kind::kTextureUAV;
                    ShaderResourceParamPtr param = ShaderResourceParam::create(uniform.name, kind, binding, 0, false);
                    resourceParams.emplace(uniform.name, param);

                    T3D_LOG_DEBUG(LOG_TAG_GL4CONTEXTBASE,
                        "Shader reflection - image resource: %s, kind: %u, binding: %u",
                        uniform.name.c_str(), static_cast<uint32_t>(kind), binding);
                }
            }

            // HLSLCross 生成的计数器是单独的 SSBO 块，不作为资源上报，只给对应的缓冲置 hasCounter
            TSet<String> counterOwners;
            for (const auto &block : data.bufferBlocks)
            {
                BufferBlockName parsed;
                if (parseBufferBlockName(block.name, parsed) && parsed.isCounter)
                {
                    counterOwners.insert(parsed.name);
                }
            }

            for (const auto &block : data.bufferBlocks)
            {
                String name = block.name;
                ShaderResourceParam::Kind kind = block.isReadOnly
                    ? ShaderResourceParam::Kind::kStructuredSRV
                    : ShaderResourceParam::Kind::kStructuredUAV;
                uint32_t elementStride = block.elementStride;
                bool hasCounter = false;

                BufferBlockName parsed;
                if (parseBufferBlockName(block.name, parsed))
                {
                    if (parsed.isCounter)
                    {
                        continue;
                    }

                    name = parsed.name;
                    kind = parsed.kind;
                    hasCounter = (kind == ShaderResourceParam::Kind::kAppendUAV)
                        || (kind == ShaderResourceParam::Kind::kConsumeUAV)
                        || (counterOwners.count(name) > 0);
                }
                else
                {
                    // 手写 GLSL：没有种类信息，只能按 readonly 区分 SRV / UAV，计数器写成与缓冲同 binding 的 atomic_uint
                    for (int acBinding : data.atomicCounterBindings)
                    {
                        if (acBinding == block.binding)
                        {
                            hasCounter = true;
                            break;
                        }
                    }
                }

                // 与 D3D11 反射一致，字节地址缓冲的元素字节数为 0
                if (kind == ShaderResourceParam::Kind::kByteAddressSRV || kind == ShaderResourceParam::Kind::kByteAddressUAV)
                {
                    elementStride = 0;
                }

                const uint32_t binding = (block.binding >= 0) ? static_cast<uint32_t>(block.binding) : 0u;
                ShaderResourceParamPtr param = ShaderResourceParam::create(
                    name, kind, binding, elementStride, hasCounter);
                resourceParams.emplace(name, param);

                T3D_LOG_DEBUG(LOG_TAG_GL4CONTEXTBASE,
                    "Shader reflection - buffer block: %s -> %s, kind: %u, binding: %u, stride: %u, counter: %d",
                    block.name.c_str(), name.c_str(), static_cast<uint32_t>(kind), binding, elementStride, hasCounter ? 1 : 0);
            }

            shader->setShaderResourceParams(resourceParams);

        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GL4ContextBase::reflectSamplerBindings(ShaderVariant *shader, ShaderSamplerParams &samplerParams)
    {
        TResult ret = T3D_OK;

        do
        {
            auto itr = mReflectionCache.find(shader);
            if (itr == mReflectionCache.end())
            {
                T3D_LOG_ERROR(LOG_TAG_GL4CONTEXTBASE, "reflectSamplerBindings: no cached reflection data (compileShader not called?)");
                ret = T3D_ERR_GL4_SHADER_REFLECTION;
                break;
            }

            // 只回填已有的 sampler 参数，不新建 —— 新建是 reflectShaderAllBindings 的职责
            assignSamplerBindings(itr->second, samplerParams, false);

        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool GL4ContextBase::parseRegisterCombinedName(const String &uniformName, CombinedSamplerName &result)
    {
        static const String kPrefix = "T3D_Combined_t";
        static const String kSamplerPrefix = "sampler";

        if (!StringUtil::startsWith(uniformName, kPrefix, false))
        {
            return false;
        }

        String::size_type pos = kPrefix.size();
        auto readNumber = [&uniformName, &pos](uint32_t &value) -> bool
        {
            const String::size_type start = pos;
            uint64_t v = 0;
            while (pos < uniformName.size() && uniformName[pos] >= '0' && uniformName[pos] <= '9')
            {
                v = v * 10 + static_cast<uint64_t>(uniformName[pos] - '0');
                if (v >= UINT32_MAX)
                {
                    return false;
                }
                ++pos;
            }
            value = static_cast<uint32_t>(v);
            return pos > start;
        };
        auto expect = [&uniformName, &pos](char c) -> bool
        {
            if (pos < uniformName.size() && uniformName[pos] == c)
            {
                ++pos;
                return true;
            }
            return false;
        };

        uint32_t texSlot = 0;
        uint32_t samplerSlot = UINT32_MAX;
        uint32_t texNameLen = 0;
        if (!readNumber(texSlot) || !expect('s'))
        {
            return false;
        }
        if (!expect('x') && !readNumber(samplerSlot))
        {
            return false;
        }
        if (!expect('l') || !readNumber(texNameLen) || texNameLen == 0 || pos + texNameLen > uniformName.size())
        {
            return false;
        }

        const String samplerName = uniformName.substr(pos + texNameLen);
        if ((samplerSlot == UINT32_MAX) != samplerName.empty())
        {
            return false;
        }

        result.texName = uniformName.substr(pos, texNameLen);
        result.texSlot = texSlot;
        result.samplerSlot = samplerSlot;
        if (samplerName.empty())
        {
            result.samplerKey.clear();
        }
        else if (samplerName.size() > kSamplerPrefix.size() && StringUtil::startsWith(samplerName, kSamplerPrefix, false))
        {
            result.samplerKey = samplerName.substr(kSamplerPrefix.size());
        }
        else
        {
            // D3D11 反射不接受这种采样器名，这里保持整名作键
            result.samplerKey = samplerName;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    bool GL4ContextBase::parseBufferBlockName(const String &blockName, BufferBlockName &result)
    {
        static const String kPrefix = "T3D_Buffer_";

        struct KindTag
        {
            const char *tag;
            ShaderResourceParam::Kind kind;
            bool isCounter;
        };

        static const KindTag kTags[] =
        {
            { "sb",     ShaderResourceParam::Kind::kStructuredSRV,  false },
            { "rwsb",   ShaderResourceParam::Kind::kStructuredUAV,  false },
            { "bab",    ShaderResourceParam::Kind::kByteAddressSRV, false },
            { "rwbab",  ShaderResourceParam::Kind::kByteAddressUAV, false },
            { "asb",    ShaderResourceParam::Kind::kAppendUAV,      false },
            { "csb",    ShaderResourceParam::Kind::kConsumeUAV,     false },
            { "cnt",    ShaderResourceParam::Kind::kStructuredUAV,  true  },
        };

        if (!StringUtil::startsWith(blockName, kPrefix, false))
        {
            return false;
        }

        const String::size_type tagEnd = blockName.find('l', kPrefix.size());
        if (tagEnd == String::npos)
        {
            return false;
        }

        const String tag = blockName.substr(kPrefix.size(), tagEnd - kPrefix.size());
        const KindTag *kindTag = nullptr;
        for (const KindTag &t : kTags)
        {
            if (tag == t.tag)
            {
                kindTag = &t;
                break;
            }
        }
        if (kindTag == nullptr)
        {
            return false;
        }

        String::size_type pos = tagEnd + 1;
        uint64_t nameLen = 0;
        const String::size_type digitsStart = pos;
        while (pos < blockName.size() && blockName[pos] >= '0' && blockName[pos] <= '9')
        {
            nameLen = nameLen * 10 + static_cast<uint64_t>(blockName[pos] - '0');
            if (nameLen > blockName.size())
            {
                return false;
            }
            ++pos;
        }
        if (pos == digitsStart || nameLen == 0 || pos + nameLen != blockName.size())
        {
            return false;
        }

        result.name = blockName.substr(pos);
        result.kind = kindTag->kind;
        result.isCounter = kindTag->isCounter;
        return true;
    }

    //--------------------------------------------------------------------------

    GL4ContextBase::CombinedSamplerName GL4ContextBase::parseCombinedSamplerName(const String &uniformName)
    {
        static const String kCombinedPrefix = "SPIRV_Cross_Combined";
        static const String kSamplerPrefix = "sampler";
        static const String kDummySampler = "SPIRV_Cross_DummySampler";

        CombinedSamplerName result;
        result.texName = uniformName;
        result.samplerKey = uniformName;

        if (parseRegisterCombinedName(uniformName, result))
        {
            return result;
        }

        if (!StringUtil::startsWith(uniformName, kCombinedPrefix, false))
        {
            return result;
        }

        const String rest = uniformName.substr(kCombinedPrefix.size());

        if (rest.size() > kDummySampler.size() && StringUtil::endsWith(rest, kDummySampler, false))
        {
            result.texName = rest.substr(0, rest.size() - kDummySampler.size());
            result.samplerKey.clear();
            return result;
        }

        String::size_type split = String::npos;
        for (String::size_type pos = rest.find(kSamplerPrefix, 1); pos != String::npos;
            pos = rest.find(kSamplerPrefix, pos + 1))
        {
            if (rest.compare(pos + kSamplerPrefix.size(), String::npos, rest, 0, pos) == 0)
            {
                split = pos;
                break;
            }
        }
        if (split == String::npos)
        {
            split = rest.find(kSamplerPrefix, 1);
        }

        // 采样器名不以 "sampler" 开头时拆不开，D3D11 反射同样不接受这种命名，保持整名
        if (split != String::npos && split + kSamplerPrefix.size() < rest.size())
        {
            result.texName = rest.substr(0, split);
            result.samplerKey = rest.substr(split + kSamplerPrefix.size());
        }

        return result;
    }

    //--------------------------------------------------------------------------

    void GL4ContextBase::assignSamplerBindings(const GlslangReflectionData &data, ShaderSamplerParams &samplerParams, bool createMissing)
    {
        auto findParam = [&samplerParams, createMissing](const String &name) -> ShaderSamplerParam*
        {
            const auto it = samplerParams.find(name);
            if (it != samplerParams.end())
            {
                return it->second.get();
            }
            if (!createMissing)
            {
                return nullptr;
            }
            ShaderSamplerParamPtr param = ShaderSamplerParam::create(name);
            param->clearUsage();
            samplerParams.emplace(name, param);
            return param.get();
        };

        struct SlotTable
        {
            TMap<String, uint32_t> slots;
            TSet<uint32_t> used;

            void reserve(const String &name, uint32_t slot)
            {
                if (slots.emplace(name, slot).second)
                {
                    used.insert(slot);
                }
            }

            uint32_t slotOf(const String &name)
            {
                const auto it = slots.find(name);
                if (it != slots.end())
                {
                    return it->second;
                }
                uint32_t slot = 0;
                while (used.count(slot) > 0)
                {
                    ++slot;
                }
                slots.emplace(name, slot);
                used.insert(slot);
                return slot;
            }
        };

        SlotTable texSlots;
        SlotTable samplerSlots;
        TArray<std::pair<const GlslangUniformInfo*, CombinedSamplerName>> samplers;

        for (auto &item : samplerParams)
        {
            item.second->clearUsage();
        }

        // 先登记名字里带的寄存器号，不带寄存器号的旧名字再按顺序取剩下的槽位，避免两者撞号
        for (const auto &uniform : data.uniforms)
        {
            TEXTURE_TYPE texType = TEXTURE_TYPE::TT_2D;
            if (!mapSamplerGLType(static_cast<GLenum>(uniform.glDefineType), texType))
            {
                continue;
            }

            samplers.emplace_back(&uniform, parseCombinedSamplerName(uniform.name));
            const CombinedSamplerName &parsed = samplers.back().second;
            if (parsed.texSlot != UINT32_MAX)
            {
                texSlots.reserve(parsed.texName, parsed.texSlot);
            }
            if (parsed.samplerSlot != UINT32_MAX)
            {
                samplerSlots.reserve(parsed.samplerKey, parsed.samplerSlot);
            }
        }

        for (const auto &item : samplers)
        {
            const GlslangUniformInfo &uniform = *item.first;
            const CombinedSamplerName &parsed = item.second;

            TEXTURE_TYPE texType = TEXTURE_TYPE::TT_2D;
            mapSamplerGLType(static_cast<GLenum>(uniform.glDefineType), texType);

            const uint32_t texSlot = texSlots.slotOf(parsed.texName);
            ShaderSamplerParam *texParam = findParam(parsed.texName);
            if (texParam != nullptr)
            {
                texParam->setTexBinding(texSlot);
                texParam->setTextureType(texType);
                texParam->setHasTexture(true);
            }

            int32_t samplerSlot = -1;
            if (!parsed.samplerKey.empty())
            {
                samplerSlot = static_cast<int32_t>(samplerSlots.slotOf(parsed.samplerKey));
                ShaderSamplerParam *samplerParam = findParam(parsed.samplerKey);
                if (samplerParam != nullptr)
                {
                    samplerParam->setSamplerBinding(static_cast<uint32_t>(samplerSlot));
                    samplerParam->setHasSampler(true);
                }
            }

            T3D_LOG_DEBUG(LOG_TAG_GL4CONTEXTBASE,
                "Shader reflection - sampler: %s -> texture '%s' t%u, sampler '%s' s%d, type: %d",
                uniform.name.c_str(), parsed.texName.c_str(), texSlot, parsed.samplerKey.c_str(), samplerSlot, texType);
        }
    }

    //--------------------------------------------------------------------------
}
