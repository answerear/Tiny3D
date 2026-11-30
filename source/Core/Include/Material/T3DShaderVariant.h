/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

#ifndef __T3D_SHADER_VARIANT_H__
#define __T3D_SHADER_VARIANT_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Material/T3DShaderKeyword.h"
#include "Material/T3DShaderBinding.h"
#include "Material/T3DShaderResourceParam.h"


namespace Tiny3D
{
    /**
     * \brief 着色器管线阶段
     * \remarks ShaderVariant::compile() 只为 kVertex、kPixel、kCompute、kGeometry、kHull、kDomain 创建 RHIShader。
     *          kUnknown 与 kMax 会触发 T3D_ASSERT，且不创建
     */
    TENUM()
    enum class SHADER_STAGE : uint32_t
    {
        kUnknown = 0,
        kVertex,
        kPixel,
        kCompute,
        kGeometry,
        kHull,
        kDomain,
        kMax
    };

    /**
     * \brief 着色器目标语言
     * \remarks RHIRenderer::getShadingLanguage() 的对应关系：OpenGL 4 为 kGLSL，OpenGL ES 2/3 为 kESSL，
     *          Vulkan 为 kSPIRV，Metal 为 kMSL，其余名称（含 Direct3D、Reference3D、Null）为 kHLSL
     */
    TENUM()
    enum class SHADER_LANGUAGE : uint32_t
    {
        kUnknown = 0,
        kHLSL,      ///< Direct3D、Reference3D、Null 等名称的默认语言
        kGLSL,      ///< OpenGL 4
        kESSL,      ///< OpenGL ES 2/3
        kSPIRV,     ///< Vulkan
        kMSL,       ///< Metal
        kMax
    };

    /**
     * \brief 一份着色器变体：关键字、源码、字节码、反射参数与 RHIShader
     */
    TCLASS()
    class T3D_ENGINE_API ShaderVariant
        : public Object
        , public Noncopyable
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 创建变体，移入关键字并拷入字符串源码
         * \param [in] keyword : 交给新对象的关键字
         * \param [in] code : 源码字符串
         * \return 新建的 ShaderVariant。构造时会 generate() 关键字，并把源码拷入内部缓冲，已编译标记为 false
         */
        static ShaderVariantPtr create(ShaderKeyword &&keyword, const String &code);

        /**
         * \brief 创建变体，移入关键字并拷入原始字节
         * \param [in] keyword : 交给新对象的关键字
         * \param [in] code : 源码字节
         * \param [in] codeLength : 字节数
         * \return 新建的 ShaderVariant。构造时会 generate() 关键字，再调用 setSourceCode，已编译标记为 false
         */
        static ShaderVariantPtr create(ShaderKeyword &&keyword, const char *code, size_t codeLength);

        /// 释放关键字对象，以及源码、字节码缓冲。RHIShader 随成员智能指针释放
        ~ShaderVariant() override;

        /**
         * \brief 用 active RHIContext 编译着色器，并按阶段创建 RHIShader
         * \return 调用成功返回 T3D_OK。进入时 mHasCompiled 已为 true 则整段跳过（不再编译，也不创建 RHIShader），直接返回 T3D_OK。
         *         compileShader 失败，或其后 reflectSamplerBindings 失败时，返回该调用的错误码
         * \note 本函数不写 mHasCompiled。D3D11 在 compileShader 成功后经 setBytesCode 置位；
         *       OpenGL 4 与 OpenGL ES 3 在 compileShader 入口就调用 setBytesCode，失败返回前标记也可能已是 true。
         *       Vulkan 与 Null 的 compileShader 不调用 setBytesCode。
         *       mRHIShader 非空且采样器参数非空时才调用 reflectSamplerBindings。
         *       阶段不是 vertex、pixel、compute、geometry、hull、domain 时触发 T3D_ASSERT，且不给 mRHIShader 赋新值
         */
        TResult compile();

        /// 返回管线阶段
        TPROPERTY(RTTRFuncName="Stage", RTTRFuncType="getter")
        SHADER_STAGE getShaderStage() const { return mShaderStage; }

        /// 保存管线阶段，不触发编译
        TPROPERTY(RTTRFuncName="Stage", RTTRFuncType="setter")
        void setShaderStage(SHADER_STAGE stage) { mShaderStage = stage; }

        /// 返回目标着色语言
        TPROPERTY(RTTRFuncName="Language", RTTRFuncType="getter")
        SHADER_LANGUAGE getLanguage() const { return mLanguage; }

        /// 保存目标着色语言，不触发编译
        TPROPERTY(RTTRFuncName="Language", RTTRFuncType="setter")
        void setLanguage(SHADER_LANGUAGE lang) { mLanguage = lang; }

        /// 返回内部关键字的引用。mShaderKeyword 为空时解引用无效（默认构造后、setShaderKeyword 之前）
        TPROPERTY(RTTRFuncName="ShaderKeyword", RTTRFuncType="getter")
        const ShaderKeyword &getShaderKeyword() const { return *mShaderKeyword; }

        /// 返回已编译标记 mHasCompiled，不表示 RHIShader 一定已创建
        bool hasCompiled() const { return mHasCompiled; }

        /**
         * \brief 取出当前应交给后端的代码
         * \param [out] bytesLength : 已编译时为字节码长度，否则为源码长度
         * \return 已编译时返回字节码指针，否则返回源码指针。对应缓冲还没分配时为 nullptr
         */
        char *getBytesCode(size_t &bytesLength) const
        {
            if (mHasCompiled)
            {
                bytesLength = mByteCodeSize;
                return mByteCode;
            }
            bytesLength = mSourceCodeSize;
            return mSourceCode;
        }

        /**
         * \brief 保存编译字节码，并把已编译标记置为 true
         * \param [in] bytes : 字节码
         * \param [in] bytesLength : 字节数
         * \remarks 不修改源码缓冲
         */
        void setBytesCode(const char *bytes, size_t bytesLength)
        {
            copyByteCode(bytes, bytesLength);
            mHasCompiled = true;
        }

        /**
         * \brief 保存源码，并把已编译标记置为 false
         * \param [in] code : 源码字节
         * \param [in] codeLength : 字节数
         * \remarks 不释放已有字节码，也不清空 RHIShader
         */
        void setSourceCode(const char *code, size_t codeLength)
        {
            copySourceCode(code, codeLength);
            mHasCompiled = false;
        }

        /**
         * \brief 丢掉当前 RHIShader 和字节码长度，并清除已编译标记
         * \remarks 源码保留。字节码分配不释放，只把 mByteCodeSize 置 0。反射参数不动
         */
        void invalidateRHI();

        /**
         * \brief 通过 active RHIContext 反射常量与采样器绑定
         * \return 调用成功返回 T3D_OK。临时 compileShader 失败，或 reflectShaderAllBindings 失败时，返回该调用的错误码
         * \note 进入时若未编译，先 compileShader 再反射。反射成功且进入时未编译，则调用 invalidateRHI() 丢掉临时字节码并清除已编译标记。
         *       临时编译或反射失败时不调用 invalidateRHI()。部分后端还会在这次反射里调用 setShaderResourceParams 或 setThreadGroupSize
         */
        TResult reflect();

        /// 返回常量参数表，未反射时为空
        TPROPERTY(RTTRFuncName="ShaderConstantParams", RTTRFuncType="getter")
        const ShaderConstantParams &getShaderConstantParams() const { return mConstantParams; }

        /// 返回采样器参数表，未反射时为空
        TPROPERTY(RTTRFuncName="ShaderSamplerParams", RTTRFuncType="getter")
        const ShaderSamplerParams &getShaderSamplerParams() const { return mSamplerParams; }

        /// 返回缓冲型资源参数表，未回填时为空
        TPROPERTY(RTTRFuncName="ShaderResourceParams", RTTRFuncType="getter")
        const ShaderResourceParams &getShaderResourceParams() const { return mResourceParams; }

        /**
         * \brief 整体替换缓冲型资源参数
         * \param [in] params : 新的资源参数表
         * \remarks D3D11 与 OpenGL 4 的 reflectShaderAllBindings 在成功路径上调用本方法回填。OpenGL ES 3 与 Vulkan 的该函数不会调用它
         */
        void setShaderResourceParams(const ShaderResourceParams &params) { mResourceParams = params; }

        /**
         * \brief 读出已保存的线程组三维尺寸
         * \param [out] x : X，默认 0
         * \param [out] y : Y，默认 0
         * \param [out] z : Z，默认 0
         */
        void getThreadGroupSize(uint32_t &x, uint32_t &y, uint32_t &z) const
        {
            x = mThreadGroupSize[0];
            y = mThreadGroupSize[1];
            z = mThreadGroupSize[2];
        }

        /**
         * \brief 保存线程组的三维尺寸
         * \param [in] x : X
         * \param [in] y : Y
         * \param [in] z : Z
         * \remarks D3D11 在 compute 阶段反射成功时写入。OpenGL 4 与 OpenGL ES 3 在 compute 且三维 local size 都大于 0 时写入
         */
        void setThreadGroupSize(uint32_t x, uint32_t y, uint32_t z)
        {
            mThreadGroupSize[0] = x;
            mThreadGroupSize[1] = y;
            mThreadGroupSize[2] = z;
        }

        /**
         * \brief 从另一变体复制常量、采样器、资源参数和线程组尺寸
         * \param [in] other : 源变体
         * \remarks 不复制源码、字节码与 RHIShader。ShaderCross 只对 HLSL 基准变体调用 reflect()，再把结果复制到同集合的其它语言变体。
         *          compile() 在采样器参数非空且 mRHIShader 非空时，会按当前后端重新反射 sampler binding
         */
        void copyReflectionParamsFrom(const ShaderVariant &other)
        {
            mConstantParams = other.mConstantParams;
            mSamplerParams = other.mSamplerParams;
            mResourceParams = other.mResourceParams;
            mThreadGroupSize[0] = other.mThreadGroupSize[0];
            mThreadGroupSize[1] = other.mThreadGroupSize[1];
            mThreadGroupSize[2] = other.mThreadGroupSize[2];
        }

        /// 返回 RHI 着色器。尚未创建或已 invalidateRHI 时为 nullptr
        RHIShader *getRHIShader() const { return mRHIShader; }

        /// 设置所属 Pass，可以为 nullptr
        void setPass(Pass *pass) { mPass = pass; }

        /// 返回所属 Pass，未设置时为 nullptr
        Pass *getPass() const { return mPass; }
        
    private:
        /// 默认构造空变体，供 RTTR 反序列化使用。关键字指针为空，已编译标记为 false
        ShaderVariant() = default;

        /**
         * \brief 设置关键字（RTTR setter）
         * \param [in] keyword : 要保存的关键字
         * \remarks 内部指针为空时新建一份拷贝，否则赋值覆盖。不调用 generate()
         */
        TPROPERTY(RTTRFuncName="ShaderKeyword", RTTRFuncType="setter")
        void setShaderKeyword(const ShaderKeyword &keyword)
        {
            if (mShaderKeyword == nullptr)
            {
                mShaderKeyword = T3D_NEW ShaderKeyword(keyword);
            }
            else
            {
                *mShaderKeyword = keyword;
            }
        }

        /**
         * \brief 返回指向内部源码的 Buffer 视图（RTTR getter）
         * \return Data 指向 mSourceCode，DataSize 为源码字节数。没有源码时 Data 为 nullptr。不转移所有权
         */
        TPROPERTY(RTTRFuncName="Code", RTTRFuncType="getter")
        Buffer getSourceCode() const
        {
            Buffer code;
            code.Data = (uint8_t *)mSourceCode;
            code.DataSize = mSourceCodeSize;
            return code;
        }

        /**
         * \brief 用 Buffer 替换源码（RTTR setter）
         * \param [in] code : 源码缓冲，按值传入
         * \remarks 先拷入内部源码并清除已编译标记，再对参数副本调用 release()。release() 会释放 Data，调用方持有的是同一指针
         */
        TPROPERTY(RTTRFuncName="Code", RTTRFuncType="setter")
        void setSourceCode(Buffer code)
        {
            setSourceCode((const char *)code.Data, code.DataSize);
            code.release();
        }

        /// 整体替换常量参数表（RTTR setter）
        TPROPERTY(RTTRFuncName="ShaderConstantParams", RTTRFuncType="setter")
        void setShaderConstantParams(const ShaderConstantParams &params) { mConstantParams = params; }

        /// 整体替换采样器参数表（RTTR setter）
        TPROPERTY(RTTRFuncName="ShaderSamplerParams", RTTRFuncType="setter")
        void setShaderSamplerParams(const ShaderSamplerParams &params) { mSamplerParams = params; }

        /// 整体替换资源参数表（RTTR setter）
        TPROPERTY(RTTRFuncName="ShaderResourceParams", RTTRFuncType="setter")
        void setShaderResourceParamsForRTTR(const ShaderResourceParams &params) { mResourceParams = params; }

        /// 返回线程组 X，默认 0
        TPROPERTY(RTTRFuncName="ThreadGroupSizeX", RTTRFuncType="getter")
        uint32_t getThreadGroupSizeX() const { return mThreadGroupSize[0]; }

        /// 写入线程组 X（RTTR setter）
        TPROPERTY(RTTRFuncName="ThreadGroupSizeX", RTTRFuncType="setter")
        void setThreadGroupSizeX(uint32_t size) { mThreadGroupSize[0] = size; }

        /// 返回线程组 Y，默认 0
        TPROPERTY(RTTRFuncName="ThreadGroupSizeY", RTTRFuncType="getter")
        uint32_t getThreadGroupSizeY() const { return mThreadGroupSize[1]; }

        /// 写入线程组 Y（RTTR setter）
        TPROPERTY(RTTRFuncName="ThreadGroupSizeY", RTTRFuncType="setter")
        void setThreadGroupSizeY(uint32_t size) { mThreadGroupSize[1] = size; }

        /// 返回线程组 Z，默认 0
        TPROPERTY(RTTRFuncName="ThreadGroupSizeZ", RTTRFuncType="getter")
        uint32_t getThreadGroupSizeZ() const { return mThreadGroupSize[2]; }

        /// 写入线程组 Z（RTTR setter）
        TPROPERTY(RTTRFuncName="ThreadGroupSizeZ", RTTRFuncType="setter")
        void setThreadGroupSizeZ(uint32_t size) { mThreadGroupSize[2] = size; }
        
    protected:
        /**
         * \brief 用移动来的关键字和字符串源码构造
         * \param [in] key : 移入新建 ShaderKeyword 后调用 generate()
         * \param [in] code : 源码，拷入内部缓冲，已编译标记为 false
         */
        ShaderVariant(ShaderKeyword &&key, const String &code);

        /**
         * \brief 用移动来的关键字和原始字节构造
         * \param [in] key : 移入新建 ShaderKeyword 后调用 generate()
         * \param [in] code : 源码字节
         * \param [in] codeLength : 字节数。随后 setSourceCode，已编译标记为 false
         */
        ShaderVariant(ShaderKeyword &&key, const char *code, size_t codeLength);

        /**
         * \brief 把源码拷入内部缓冲
         * \param [in] code : 源码字节
         * \param [in] codeSize : 字节数
         * \remarks 容量小于 codeSize 或容量为 0 时，释放旧缓冲并按 codeSize 重新分配，然后 memcpy。不修改已编译标记
         */
        void copySourceCode(const char *code, size_t codeSize)
        {
            if (mSourceCodeCapacity < codeSize || mSourceCodeCapacity == 0)
            {
                T3D_POD_SAFE_DELETE_ARRAY(mSourceCode);
                mSourceCode = T3D_POD_NEW_ARRAY(char, codeSize);
                mSourceCodeCapacity = codeSize;
            }
            memcpy(mSourceCode, code, codeSize);
            mSourceCodeSize = codeSize;
        }

        /**
         * \brief 把字节码拷入内部缓冲
         * \param [in] code : 字节码
         * \param [in] codeSize : 字节数
         * \remarks 容量小于 codeSize 或容量为 0 时，释放旧缓冲并按 codeSize 重新分配，然后 memcpy。不修改已编译标记
         */
        void copyByteCode(const char *code, size_t codeSize)
        {
            if (mByteCodeCapacity < codeSize || mByteCodeCapacity == 0)
            {
                T3D_POD_SAFE_DELETE_ARRAY(mByteCode);
                mByteCode = T3D_POD_NEW_ARRAY(char, codeSize);
                mByteCodeCapacity = codeSize;
            }
            memcpy(mByteCode, code, codeSize);
            mByteCodeSize = codeSize;
        }

    protected:
        /// 所属 Pass，未设置时为 nullptr
        Pass *mPass {nullptr};
        /// 关键字对象。默认构造后为 nullptr，构造函数或 setShaderKeyword 之后非空
        ShaderKeyword   *mShaderKeyword {nullptr};

        /// 管线阶段，默认 kUnknown
        SHADER_STAGE    mShaderStage {SHADER_STAGE::kUnknown};
        /// 目标着色语言，默认 kUnknown
        SHADER_LANGUAGE mLanguage {SHADER_LANGUAGE::kUnknown};

        /// 源码缓冲。compile / reflect 不覆盖它
        char            *mSourceCode {nullptr};
        /// 源码有效字节数
        size_t          mSourceCodeSize {0};
        /// 源码缓冲容量（字节）。为 0 时下次拷贝会重新分配
        size_t          mSourceCodeCapacity {0};

        /// 字节码缓冲。invalidateRHI 不释放这块内存
        char            *mByteCode {nullptr};
        /// 字节码有效字节数。invalidateRHI 后为 0
        size_t          mByteCodeSize {0};
        /// 字节码缓冲容量（字节）。为 0 时下次拷贝会重新分配
        size_t          mByteCodeCapacity {0};

        /// setBytesCode 置 true；setSourceCode 与 invalidateRHI 置 false。compile() 进入时为 true 则整段跳过
        bool            mHasCompiled {false};

        /// reflectShaderAllBindings 写回的常量参数
        ShaderConstantParams    mConstantParams {};

        /// 采样器参数。reflect() 写入；compile() 在参数非空时还会按当前后端重填 binding
        ShaderSamplerParams     mSamplerParams {};

        /// 缓冲型资源参数。D3D11 与 OpenGL 4 的 reflectShaderAllBindings 会回填
        ShaderResourceParams    mResourceParams {};

        /// 线程组尺寸，默认全 0。compute 反射时由部分后端写入
        uint32_t                mThreadGroupSize[3] {0, 0, 0};

        /// compile() 按阶段创建的 RHI 着色器。invalidateRHI 后为空
        RHIShaderPtr    mRHIShader {nullptr};
    };
}


#endif    /*__T3D_SHADER_VARIANT_H__*/
