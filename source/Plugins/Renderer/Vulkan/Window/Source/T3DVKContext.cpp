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


#include "T3DVKContext.h"
#include "T3DVKRenderWindow.h"
#include "T3DVKError.h"
#include "T3DVKRenderBuffer.h"
#include "T3DVKMapping.h"
#include "T3DVKRenderState.h"
#include "T3DVKShader.h"
#include "spirv_reflect.h"
#include <vector>
#include <set>
#include <map>
#include <cstring>


namespace Tiny3D
{
    //--------------------------------------------------------------------------
    // Engine enum -> Vulkan enum mapping helpers
    //--------------------------------------------------------------------------

    static VkCullModeFlags toVkCullMode(CullingMode mode)
    {
        switch (mode)
        {
        case CullingMode::kNone:  return VK_CULL_MODE_NONE;
        case CullingMode::kFront: return VK_CULL_MODE_FRONT_BIT;
        case CullingMode::kBack:  return VK_CULL_MODE_BACK_BIT;
        default:                  return VK_CULL_MODE_BACK_BIT;
        }
    }

    static VkPolygonMode toVkPolygonMode(PolygonMode mode)
    {
        switch (mode)
        {
        case PolygonMode::kPoint:     return VK_POLYGON_MODE_POINT;
        case PolygonMode::kWireframe: return VK_POLYGON_MODE_LINE;
        case PolygonMode::kSolid:     return VK_POLYGON_MODE_FILL;
        default:                      return VK_POLYGON_MODE_FILL;
        }
    }

    static bool preparePacked24Upload(PixelFormat format, const void *src, size_t srcSize,
        uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevels, uint32_t arraySize,
        Buffer &expanded, const void *&uploadPtr, size_t &uploadSize)
    {
        uploadPtr = src;
        uploadSize = srcSize;
        if (!PixelFormatUtil::isPacked24Bit(format) || src == nullptr)
        {
            return true;
        }
        if (!PixelFormatUtil::expandPacked24BitMipChain(format, src, srcSize,
                width, height, depth, mipLevels, arraySize, expanded))
        {
            return false;
        }
        uploadPtr = expanded.Data;
        uploadSize = expanded.DataSize;
        return true;
    }

    static VkCompareOp toVkCompareOp(CompareFunction func)
    {
        switch (func)
        {
        case CompareFunction::kAlwaysFail:   return VK_COMPARE_OP_NEVER;
        case CompareFunction::kAlwaysPass:   return VK_COMPARE_OP_ALWAYS;
        case CompareFunction::kLess:         return VK_COMPARE_OP_LESS;
        case CompareFunction::kLessEqual:    return VK_COMPARE_OP_LESS_OR_EQUAL;
        case CompareFunction::kEqual:        return VK_COMPARE_OP_EQUAL;
        case CompareFunction::kNotEqual:     return VK_COMPARE_OP_NOT_EQUAL;
        case CompareFunction::kGreaterEqual: return VK_COMPARE_OP_GREATER_OR_EQUAL;
        case CompareFunction::kGreater:      return VK_COMPARE_OP_GREATER;
        default:                             return VK_COMPARE_OP_LESS;
        }
    }

    static VkBlendFactor toVkBlendFactor(BlendFactor factor)
    {
        switch (factor)
        {
        case BlendFactor::kOne:              return VK_BLEND_FACTOR_ONE;
        case BlendFactor::kZero:             return VK_BLEND_FACTOR_ZERO;
        case BlendFactor::kDstColor:         return VK_BLEND_FACTOR_DST_COLOR;
        case BlendFactor::kSrcColor:         return VK_BLEND_FACTOR_SRC_COLOR;
        case BlendFactor::kOneMinusDstColor: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        case BlendFactor::kOneMinusSrcColor: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        case BlendFactor::kDstAlpha:         return VK_BLEND_FACTOR_DST_ALPHA;
        case BlendFactor::kSrcAlpha:         return VK_BLEND_FACTOR_SRC_ALPHA;
        case BlendFactor::kOneMinusDstAlpha: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        case BlendFactor::kOneMinusSrcAlpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        case BlendFactor::kSrcAlphaSaturate: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
        case BlendFactor::kBlendConstant:    return VK_BLEND_FACTOR_CONSTANT_COLOR;
        case BlendFactor::kOneMinusBlendConstant: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
        case BlendFactor::kSrc1Color:        return VK_BLEND_FACTOR_SRC1_COLOR;
        case BlendFactor::kOneMinusSrc1Color: return VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
        case BlendFactor::kSrc1Alpha:        return VK_BLEND_FACTOR_SRC1_ALPHA;
        case BlendFactor::kOneMinusSrc1Alpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
        default:                             return VK_BLEND_FACTOR_ONE;
        }
    }

    static VkBlendOp toVkBlendOp(BlendOperation op)
    {
        switch (op)
        {
        case BlendOperation::kAdd:            return VK_BLEND_OP_ADD;
        case BlendOperation::kSubtract:       return VK_BLEND_OP_SUBTRACT;
        case BlendOperation::kReverseSubtract:return VK_BLEND_OP_REVERSE_SUBTRACT;
        case BlendOperation::kMin:            return VK_BLEND_OP_MIN;
        case BlendOperation::kMax:            return VK_BLEND_OP_MAX;
        default:                              return VK_BLEND_OP_ADD;
        }
    }

    static VkStencilOp toVkStencilOp(StencilOp op)
    {
        switch (op)
        {
        case StencilOp::kKeep:    return VK_STENCIL_OP_KEEP;
        case StencilOp::kZero:    return VK_STENCIL_OP_ZERO;
        case StencilOp::kReplace: return VK_STENCIL_OP_REPLACE;
        case StencilOp::kInc:     return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
        case StencilOp::kIncWrap: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
        case StencilOp::kDec:     return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
        case StencilOp::kDecWrap: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
        case StencilOp::kInvert:  return VK_STENCIL_OP_INVERT;
        default:                  return VK_STENCIL_OP_KEEP;
        }
    }

    static VkColorComponentFlags toVkColorWriteMask(uint8_t mask)
    {
        VkColorComponentFlags flags = 0;
        if (mask & kWriteMaskRed)   flags |= VK_COLOR_COMPONENT_R_BIT;
        if (mask & kWriteMaskGreen) flags |= VK_COLOR_COMPONENT_G_BIT;
        if (mask & kWriteMaskBlue)  flags |= VK_COLOR_COMPONENT_B_BIT;
        if (mask & kWriteMaskAlpha) flags |= VK_COLOR_COMPONENT_A_BIT;
        return flags;
    }

    //--------------------------------------------------------------------------

    VKContextPtr VKContext::create()
    {
        VKContextPtr ctx = T3D_NEW VKContext();
        if (ctx && T3D_FAILED(ctx->init()))
        {
            ctx = nullptr;
        }
        return ctx;
    }

    //--------------------------------------------------------------------------

    VKContext::VKContext()
    {
    }

    //--------------------------------------------------------------------------

    VKContext::~VKContext()
    {
        mCurrentRenderTarget = nullptr;

        if (mVkDevice != VK_NULL_HANDLE)
        {
            vkDeviceWaitIdle(mVkDevice);

            // 在途查询的 pool 这里直接销毁，免得 VKQuery 析构时回头经 VK_CONTEXT 取正在析构的本对象
            for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
            {
                for (PendingQuery &pending : mFrameQueries[i])
                {
                    if (pending.Query != nullptr && pending.Query->VkPool != VK_NULL_HANDLE)
                    {
                        vkDestroyQueryPool(mVkDevice, pending.Query->VkPool, nullptr);
                        pending.Query->VkPool = VK_NULL_HANDLE;
                    }
                }
                mFrameQueries[i].clear();
            }

            if (mActiveOcclusionQuery != nullptr && mActiveOcclusionQuery->VkPool != VK_NULL_HANDLE)
            {
                vkDestroyQueryPool(mVkDevice, mActiveOcclusionQuery->VkPool, nullptr);
                mActiveOcclusionQuery->VkPool = VK_NULL_HANDLE;
            }
            mActiveOcclusionQuery = nullptr;
            if (mActivePipelineStatsQuery != nullptr && mActivePipelineStatsQuery->VkPool != VK_NULL_HANDLE)
            {
                vkDestroyQueryPool(mVkDevice, mActivePipelineStatsQuery->VkPool, nullptr);
                mActivePipelineStatsQuery->VkPool = VK_NULL_HANDLE;
            }
            mActivePipelineStatsQuery = nullptr;

            for (size_t i = 0; i < mVkInFlightFences.size(); ++i)
            {
                vkDestroyFence(mVkDevice, mVkInFlightFences[i], nullptr);
                vkDestroySemaphore(mVkDevice, mVkRenderFinishedSemaphores[i], nullptr);
                vkDestroySemaphore(mVkDevice, mVkImageAvailableSemaphores[i], nullptr);
            }
            mVkInFlightFences.clear();
            mVkRenderFinishedSemaphores.clear();
            mVkImageAvailableSemaphores.clear();
            mVkCommandBuffers.clear();

            // Destroy cached pipelines
            for (auto &pair : mPipelineCache)
                vkDestroyPipeline(mVkDevice, pair.second, nullptr);
            mPipelineCache.clear();

            // Destroy cached framebuffers
            for (auto &pair : mFramebufferCache)
                vkDestroyFramebuffer(mVkDevice, pair.second.framebuffer, nullptr);
            mFramebufferCache.clear();

            // Destroy cached render passes
            for (auto &pair : mRenderPassCache)
                vkDestroyRenderPass(mVkDevice, pair.second, nullptr);
            mRenderPassCache.clear();

            // Destroy cached pipeline layouts
            for (auto &pair : mPipelineLayoutCache)
                vkDestroyPipelineLayout(mVkDevice, pair.second, nullptr);
            mPipelineLayoutCache.clear();

            // Destroy cached descriptor set layouts
            for (auto &pair : mDescriptorSetLayoutCache)
                vkDestroyDescriptorSetLayout(mVkDevice, pair.second, nullptr);
            mDescriptorSetLayoutCache.clear();

            if (mVkDescriptorPools[0] != VK_NULL_HANDLE)
            {
                for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
                {
                    if (mVkDescriptorPools[i] != VK_NULL_HANDLE)
                        vkDestroyDescriptorPool(mVkDevice, mVkDescriptorPools[i], nullptr);
                }
            }
            if (mVkDescriptorSetLayout != VK_NULL_HANDLE)
                vkDestroyDescriptorSetLayout(mVkDevice, mVkDescriptorSetLayout, nullptr);
            if (mVkPipelineCache != VK_NULL_HANDLE)
                vkDestroyPipelineCache(mVkDevice, mVkPipelineCache, nullptr);
            if (mVkPipelineLayout != VK_NULL_HANDLE)
                vkDestroyPipelineLayout(mVkDevice, mVkPipelineLayout, nullptr);
            if (mVkRenderPass != VK_NULL_HANDLE)
                vkDestroyRenderPass(mVkDevice, mVkRenderPass, nullptr);
            if (mVkCommandPool != VK_NULL_HANDLE)
                vkDestroyCommandPool(mVkDevice, mVkCommandPool, nullptr);

            vkDestroyDevice(mVkDevice, nullptr);
            mVkDevice = VK_NULL_HANDLE;
        }

#if defined (T3D_DEBUG)
        if (mVkDebugMessenger != VK_NULL_HANDLE)
        {
            auto func = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(mVkInstance, "vkDestroyDebugUtilsMessengerEXT");
            if (func != nullptr)
            {
                func(mVkInstance, mVkDebugMessenger, nullptr);
            }
            mVkDebugMessenger = VK_NULL_HANDLE;
        }
#endif

        if (mVkInstance != VK_NULL_HANDLE)
        {
            vkDestroyInstance(mVkInstance, nullptr);
            mVkInstance = VK_NULL_HANDLE;
        }
    }

    //--------------------------------------------------------------------------

    TResult VKContext::init()
    {
        TResult ret = T3D_OK;

        do
        {
            // 1. Create VkInstance
            VkApplicationInfo appInfo {};
            appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
            appInfo.pApplicationName = "Tiny3D";
            appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
            appInfo.pEngineName = "Tiny3D";
            appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
            appInfo.apiVersion = VK_API_VERSION_1_1;

            std::vector<const char *> extensions;
            extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
            extensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);

            std::vector<const char *> validationLayers;

#if defined (T3D_DEBUG)
            validationLayers.push_back("VK_LAYER_KHRONOS_validation");
#endif

            // debug utils 不只给校验层用，RenderDoc 的 label / 对象名也靠它，可用就开
            {
                uint32_t extCount = 0;
                vkEnumerateInstanceExtensionProperties(nullptr, &extCount, nullptr);
                std::vector<VkExtensionProperties> extProps(extCount);
                vkEnumerateInstanceExtensionProperties(nullptr, &extCount, extProps.data());
                for (const VkExtensionProperties &prop : extProps)
                {
                    if (strcmp(prop.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0)
                    {
                        mDebugUtilsEnabled = true;
                        break;
                    }
                }
#if defined (T3D_DEBUG)
                // 校验层自己也提供 debug utils，枚举不到时照旧开启
                mDebugUtilsEnabled = true;
#endif
                if (mDebugUtilsEnabled)
                {
                    extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
                }
            }

            VkInstanceCreateInfo createInfo {};
            createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
            createInfo.pApplicationInfo = &appInfo;
            createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
            createInfo.ppEnabledExtensionNames = extensions.data();
            createInfo.enabledLayerCount = static_cast<uint32_t>(validationLayers.size());
            createInfo.ppEnabledLayerNames = validationLayers.data();

            VkResult vkResult = vkCreateInstance(&createInfo, nullptr, &mVkInstance);
            if (vkResult != VK_SUCCESS)
            {
                ret = T3D_ERR_VK_CREATE_INSTANCE;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create VkInstance failed ! VK ERROR [%d]", vkResult);
                break;
            }

            loadDebugUtils();

#if defined (T3D_DEBUG)
            // Setup debug messenger
            VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo {};
            debugCreateInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
            debugCreateInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            debugCreateInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            debugCreateInfo.pfnUserCallback = [](VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type, const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData, void *pUserData) -> VkBool32
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Validation: %s", pCallbackData->pMessage);
                return VK_FALSE;
            };

            auto createDebugFunc = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(mVkInstance, "vkCreateDebugUtilsMessengerEXT");
            if (createDebugFunc != nullptr)
            {
                createDebugFunc(mVkInstance, &debugCreateInfo, nullptr, &mVkDebugMessenger);
            }
#endif

            // 2. Pick physical device
            uint32_t deviceCount = 0;
            vkEnumeratePhysicalDevices(mVkInstance, &deviceCount, nullptr);
            if (deviceCount == 0)
            {
                ret = T3D_ERR_VK_CREATE_DEVICE;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "No Vulkan-capable GPU found !");
                break;
            }

            std::vector<VkPhysicalDevice> devices(deviceCount);
            vkEnumeratePhysicalDevices(mVkInstance, &deviceCount, devices.data());
            mVkPhysicalDevice = devices[0]; // Pick first device

            // Find queue families
            uint32_t queueFamilyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(mVkPhysicalDevice, &queueFamilyCount, nullptr);
            std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(mVkPhysicalDevice, &queueFamilyCount, queueFamilies.data());

            for (uint32_t i = 0; i < queueFamilyCount; ++i)
            {
                if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
                {
                    mGraphicsQueueFamily = i;
                    mPresentQueueFamily = i; // Assume same for now
                    break;
                }
            }

            if (mGraphicsQueueFamily == UINT32_MAX)
            {
                ret = T3D_ERR_VK_CREATE_DEVICE;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "No graphics queue family found !");
                break;
            }

            // 3. Create logical device
            std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
            std::set<uint32_t> uniqueQueueFamilies = { mGraphicsQueueFamily, mPresentQueueFamily };

            float queuePriority = 1.0f;
            for (uint32_t queueFamily : uniqueQueueFamilies)
            {
                VkDeviceQueueCreateInfo queueCreateInfo {};
                queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
                queueCreateInfo.queueFamilyIndex = queueFamily;
                queueCreateInfo.queueCount = 1;
                queueCreateInfo.pQueuePriorities = &queuePriority;
                queueCreateInfos.push_back(queueCreateInfo);
            }

            VkPhysicalDeviceFeatures supportedFeatures {};
            vkGetPhysicalDeviceFeatures(mVkPhysicalDevice, &supportedFeatures);

            VkPhysicalDeviceFeatures deviceFeatures {};
            // Scene 线框模式需要 VK_POLYGON_MODE_LINE；未开启 fillModeNonSolid 时非法
            deviceFeatures.fillModeNonSolid = supportedFeatures.fillModeNonSolid;
            // 管线统计查询与精确遮挡计数都是可选特性，不开就不能用
            deviceFeatures.pipelineStatisticsQuery = supportedFeatures.pipelineStatisticsQuery;
            deviceFeatures.occlusionQueryPrecise = supportedFeatures.occlusionQueryPrecise;
            // SRC1_* 混合因子要求开启 dualSrcBlend
            deviceFeatures.dualSrcBlend = supportedFeatures.dualSrcBlend;
            mPipelineStatisticsEnabled = (supportedFeatures.pipelineStatisticsQuery == VK_TRUE);
            mDualSrcBlendEnabled = (supportedFeatures.dualSrcBlend == VK_TRUE);
            mOcclusionPreciseEnabled = (supportedFeatures.occlusionQueryPrecise == VK_TRUE);

            std::vector<const char *> deviceExtensions;
            deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);

            mSamplerFilterMinmaxEnabled = false;
            {
                uint32_t extCount = 0;
                vkEnumerateDeviceExtensionProperties(mVkPhysicalDevice, nullptr, &extCount, nullptr);
                if (extCount > 0)
                {
                    std::vector<VkExtensionProperties> availableExts(extCount);
                    vkEnumerateDeviceExtensionProperties(mVkPhysicalDevice, nullptr, &extCount, availableExts.data());
                    for (const auto &ext : availableExts)
                    {
                        if (std::strcmp(ext.extensionName, VK_EXT_SAMPLER_FILTER_MINMAX_EXTENSION_NAME) == 0)
                        {
                            deviceExtensions.push_back(VK_EXT_SAMPLER_FILTER_MINMAX_EXTENSION_NAME);
                            mSamplerFilterMinmaxEnabled = true;
                            break;
                        }
                    }
                }
            }

            VkDeviceCreateInfo deviceCreateInfo {};
            deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
            deviceCreateInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
            deviceCreateInfo.pQueueCreateInfos = queueCreateInfos.data();
            deviceCreateInfo.pEnabledFeatures = &deviceFeatures;
            deviceCreateInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
            deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions.data();
            deviceCreateInfo.enabledLayerCount = static_cast<uint32_t>(validationLayers.size());
            deviceCreateInfo.ppEnabledLayerNames = validationLayers.data();

            vkResult = vkCreateDevice(mVkPhysicalDevice, &deviceCreateInfo, nullptr, &mVkDevice);
            if (vkResult != VK_SUCCESS)
            {
                ret = T3D_ERR_VK_CREATE_DEVICE;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create VkDevice failed ! VK ERROR [%d]", vkResult);
                break;
            }

            // 4. Get queues
            vkGetDeviceQueue(mVkDevice, mGraphicsQueueFamily, 0, &mVkGraphicsQueue);
            vkGetDeviceQueue(mVkDevice, mPresentQueueFamily, 0, &mVkPresentQueue);

            // 5. Create command pool
            VkCommandPoolCreateInfo poolInfo {};
            poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
            poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
            poolInfo.queueFamilyIndex = mGraphicsQueueFamily;

            vkResult = vkCreateCommandPool(mVkDevice, &poolInfo, nullptr, &mVkCommandPool);
            if (vkResult != VK_SUCCESS)
            {
                ret = T3D_ERR_VK_CREATE_COMMAND_POOL;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create VkCommandPool failed ! VK ERROR [%d]", vkResult);
                break;
            }

            // 6. Allocate command buffers (per frame)
            mVkCommandBuffers.resize(MAX_FRAMES_IN_FLIGHT);
            {
                VkCommandBufferAllocateInfo allocInfo {};
                allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
                allocInfo.commandPool = mVkCommandPool;
                allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
                allocInfo.commandBufferCount = MAX_FRAMES_IN_FLIGHT;

                vkResult = vkAllocateCommandBuffers(mVkDevice, &allocInfo, mVkCommandBuffers.data());
                if (vkResult != VK_SUCCESS)
                {
                    ret = T3D_ERR_VK_ALLOCATE_COMMAND_BUFFER;
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Allocate VkCommandBuffers failed ! VK ERROR [%d]", vkResult);
                    break;
                }
            }

            // 7. Create sync objects (per frame)
            mVkImageAvailableSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
            mVkRenderFinishedSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
            mVkInFlightFences.resize(MAX_FRAMES_IN_FLIGHT);

            {
                VkSemaphoreCreateInfo semaphoreInfo {};
                semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

                VkFenceCreateInfo fenceInfo {};
                fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
                fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

                for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
                {
                    if (vkCreateSemaphore(mVkDevice, &semaphoreInfo, nullptr, &mVkImageAvailableSemaphores[i]) != VK_SUCCESS ||
                        vkCreateSemaphore(mVkDevice, &semaphoreInfo, nullptr, &mVkRenderFinishedSemaphores[i]) != VK_SUCCESS ||
                        vkCreateFence(mVkDevice, &fenceInfo, nullptr, &mVkInFlightFences[i]) != VK_SUCCESS)
                    {
                        ret = T3D_ERR_VK_CREATE_SEMAPHORE;
                        T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create sync objects for frame %d failed !", i);
                        break;
                    }
                }
                if (T3D_FAILED(ret))
                    break;
            }

            // 8. Create pipeline cache
            VkPipelineCacheCreateInfo pipelineCacheInfo {};
            pipelineCacheInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
            vkCreatePipelineCache(mVkDevice, &pipelineCacheInfo, nullptr, &mVkPipelineCache);

            // 9. Create descriptor pool (per-frame)
            {
                VkDescriptorPoolSize poolSizes[] = {
                    { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, MAX_DESCRIPTOR_SETS * 4 },
                    { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_DESCRIPTOR_SETS * 4 },
                    { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAX_DESCRIPTOR_SETS * 2 },
                    { VK_DESCRIPTOR_TYPE_SAMPLER, MAX_DESCRIPTOR_SETS * 2 },
                };

                VkDescriptorPoolCreateInfo poolInfo {};
                poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
                poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
                poolInfo.maxSets = MAX_DESCRIPTOR_SETS;
                poolInfo.poolSizeCount = 4;
                poolInfo.pPoolSizes = poolSizes;

                for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
                {
                    vkResult = vkCreateDescriptorPool(mVkDevice, &poolInfo, nullptr, &mVkDescriptorPools[i]);
                    if (vkResult != VK_SUCCESS)
                    {
                        ret = T3D_ERR_VK_CREATE_PIPELINE;
                        T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create VkDescriptorPool[%u] failed ! VK ERROR [%d]", i, vkResult);
                        break;
                    }
                }
                if (T3D_FAILED(ret))
                    break;
            }

            // 10. 填充能力位
            fillCapabilities();

        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void VKContext::fillCapabilities()
    {
        VkPhysicalDeviceProperties props {};
        vkGetPhysicalDeviceProperties(mVkPhysicalDevice, &props);

        // 实例化是 Vulkan 核心功能，无条件支持；startInstance 同样是核心参数
        mCapabilities.supportsInstancing = true;
        mCapabilities.supportsBaseInstance = true;

        // 以下能力当前后端未实现对应 RHI 接口，保持 false 走上层降级路径
        mCapabilities.supportsCompute = false;
        mCapabilities.supportsUnorderedAccess = false;
        // 清除不依赖 UAV 绑定：图像走 vkCmdClearColorImage，缓冲走 vkCmdFillBuffer
        mCapabilities.supportsUnorderedAccessClear = true;
        mCapabilities.supportsStructuredBuffer = false;
        mCapabilities.supportsIndirectDraw = false;
        mCapabilities.supportsIndirectDispatch = false;
        mCapabilities.supportsAppendConsumeBuffer = false;
        // 子资源视图是核心功能；GS 尚未接入，分层渲染保持 false
        mCapabilities.supportsTextureSubresourceViews = true;
        mCapabilities.supportsLayeredRendering = false;
        // 纹理目标的深度附件用只读布局 + LOAD；深度与模板分开只读的布局要 Vulkan 1.1
        mCapabilities.supportsReadOnlyDepthStencil = true;

        // 遮挡查询是核心功能，非零即可见，所以二值遮挡直接复用；条件渲染要 VK_EXT_conditional_rendering，暂不接
        mCapabilities.supportsOcclusionQuery = true;
        mCapabilities.supportsBinaryOcclusionQuery = true;
        mCapabilities.supportsPipelineStatisticsQuery = mPipelineStatisticsEnabled;
        mCapabilities.supportsPredication = false;
        mCapabilities.supportsDebugAnnotations = (mVkCmdBeginDebugUtilsLabel != nullptr);
        mCapabilities.supportsDualSourceBlend = mDualSrcBlendEnabled;
        mCapabilities.maxColorAttachments = std::min<uint32_t>(props.limits.maxColorAttachments, T3D_MAX_RENDER_TARGET);
        mCapabilities.supportsConstantBufferOffset = true;
        mCapabilities.supportsConstantBufferNoOverwrite = true;
        mCapabilities.constantBufferOffsetAlignment = static_cast<uint32_t>(props.limits.minUniformBufferOffsetAlignment);
        mCapabilities.supportsDeviceLostDetection = true;
        mCapabilities.supportsSamplerMinMax = mSamplerFilterMinmaxEnabled;
        // Vulkan 原生使用 [0, 1] 裁剪空间深度，直接支持 Reversed-Z
        mClipDepthZeroToOne = true;
        mCapabilities.supportsReversedZ = true;

        {
            uint32_t queueFamilyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(mVkPhysicalDevice, &queueFamilyCount, nullptr);
            std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(mVkPhysicalDevice, &queueFamilyCount, queueFamilies.data());
            const uint32_t validBits = (mGraphicsQueueFamily < queueFamilyCount)
                ? queueFamilies[mGraphicsQueueFamily].timestampValidBits : 0;
            mCapabilities.supportsTimestampQuery = (validBits > 0) && (props.limits.timestampPeriod > 0.0f);
            mTimestampMask = (validBits >= 64) ? ~0ull : ((1ull << validBits) - 1);
            mTimestampPeriod = static_cast<double>(props.limits.timestampPeriod);
        }

        for (uint32_t i = 0; i < 3; ++i)
        {
            mCapabilities.maxDispatchGroupCount[i] = props.limits.maxComputeWorkGroupCount[i];
            mCapabilities.maxComputeGroupSize[i] = props.limits.maxComputeWorkGroupSize[i];
        }
        mCapabilities.maxComputeSharedMemory = props.limits.maxComputeSharedMemorySize;
        mCapabilities.maxUnorderedAccessSlots = props.limits.maxPerStageDescriptorStorageBuffers;

        const bool colorMSAA = (props.limits.framebufferColorSampleCounts & ~VK_SAMPLE_COUNT_1_BIT) != 0;
        const bool depthMSAA = (props.limits.framebufferDepthSampleCounts & ~VK_SAMPLE_COUNT_1_BIT) != 0;

        for (uint32_t i = 0; i < kPixelFormatCount; ++i)
        {
            const PixelFormat format = static_cast<PixelFormat>(i);
            const VkFormat vkFormat = VKMapping::get(format);
            if (vkFormat == VK_FORMAT_UNDEFINED)
            {
                mCapabilities.formatSupport[i] = kFormatSupportNone;
                continue;
            }

            VkFormatProperties fmtProps {};
            vkGetPhysicalDeviceFormatProperties(mVkPhysicalDevice, vkFormat, &fmtProps);
            const VkFormatFeatureFlags features = fmtProps.optimalTilingFeatures;

            uint32_t support = kFormatSupportNone;
            if ((features & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0)
            {
                support |= kFormatSupportTexture;
            }
            if ((features & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0)
            {
                support |= kFormatSupportLinearFilter;
            }
            if ((features & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) != 0)
            {
                support |= kFormatSupportRenderTarget;
                // 整数格式与 D3D11 一致不给 MSAA，D3D11 的 Resolve 不支持整数格式
                if (colorMSAA && !PixelFormatUtil::isIntegerFormat(format))
                {
                    support |= kFormatSupportMultisample;
                }
            }
            if ((features & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT) != 0)
            {
                support |= kFormatSupportBlend;
            }
            if ((features & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0)
            {
                support |= kFormatSupportDepthStencil;
                if (depthMSAA)
                {
                    support |= kFormatSupportMultisample;
                }
            }
            // 能力位与 supportsUnorderedAccess / supportsStructuredBuffer 保持一致
            if (mCapabilities.supportsUnorderedAccess && (features & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) != 0)
            {
                support |= kFormatSupportUnorderedAccess;
            }
            if (mCapabilities.supportsStructuredBuffer
                && (fmtProps.bufferFeatures & VK_FORMAT_FEATURE_UNIFORM_TEXEL_BUFFER_BIT) != 0)
            {
                support |= kFormatSupportTypedBuffer;
            }
            // generateMips 走 vkCmdBlitImage，需要线性过滤以及 blit 源/目标能力
            if ((support & (kFormatSupportRenderTarget | kFormatSupportLinearFilter))
                    == (kFormatSupportRenderTarget | kFormatSupportLinearFilter)
                && (features & VK_FORMAT_FEATURE_BLIT_SRC_BIT) != 0
                && (features & VK_FORMAT_FEATURE_BLIT_DST_BIT) != 0)
            {
                support |= kFormatSupportGenerateMips;
            }

            mCapabilities.formatSupport[i] = support;
        }
        mCapabilities.logFormatSupport(LOG_TAG_VKRENDERER);
    }

    //--------------------------------------------------------------------------

    bool VKContext::handleVkResult(VkResult vr, const char *operation)
    {
        if (vr != VK_ERROR_DEVICE_LOST)
        {
            return false;
        }

        DeviceLostInfo info;
        info.reason = DeviceLostReason::kDeviceRemoved;
        info.nativeCode = static_cast<int64_t>(vr);
        info.backend = "Vulkan";
        info.operation = (operation != nullptr) ? operation : "Vulkan";
        info.message = "VK_ERROR_DEVICE_LOST: Logical or physical Vulkan device has been lost";

        T3D_LOG_ERROR(LOG_TAG_VKRENDERER,
            "Vulkan device lost during %s ! VkResult=%d",
            info.operation.c_str(), static_cast<int>(vr));

        reportDeviceLost(info);
        return true;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::swapBackBuffer(VKRenderWindow *renderWindow)
    {
        if (isDeviceLost())
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        TResult ret = T3D_OK;

        // Present
        VkSemaphore waitSemaphores[] = { mVkRenderFinishedSemaphores[mCurrentFrame] };

        VkPresentInfoKHR presentInfo {};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = waitSemaphores;

        VkSwapchainKHR swapChains[] = { renderWindow->VkSwapChain };
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = swapChains;
        presentInfo.pImageIndices = &mCurrentImageIndex;

        const VkResult presentRes = vkQueuePresentKHR(mVkPresentQueue, &presentInfo);
        if (handleVkResult(presentRes, "vkQueuePresentKHR"))
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        // Advance frame index
        mCurrentFrame = (mCurrentFrame + 1) % MAX_FRAMES_IN_FLIGHT;

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::beginRender()
    {
        if (isDeviceLost())
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        if (mCurrentRenderWindow == nullptr)
            return T3D_OK;

        TResult ret = T3D_OK;

        // Wait for this frame's fence
        const VkResult waitRes = vkWaitForFences(mVkDevice, 1, &mVkInFlightFences[mCurrentFrame], VK_TRUE, UINT64_MAX);
        if (handleVkResult(waitRes, "vkWaitForFences"))
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }
        vkResetFences(mVkDevice, 1, &mVkInFlightFences[mCurrentFrame]);

        // Reset descriptor pool to reclaim all descriptor sets from previous frame
        vkResetDescriptorPool(mVkDevice, mVkDescriptorPools[mCurrentFrame], 0);

        // Acquire next image
        const VkResult acquireRes = vkAcquireNextImageKHR(mVkDevice, mCurrentRenderWindow->VkSwapChain, UINT64_MAX,
            mVkImageAvailableSemaphores[mCurrentFrame], VK_NULL_HANDLE, &mCurrentImageIndex);
        if (handleVkResult(acquireRes, "vkAcquireNextImageKHR"))
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }
        mCurrentRenderWindow->VkCurrentImageIndex = mCurrentImageIndex;

        // Reset and begin command buffer
        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        vkResetCommandBuffer(cmdBuf, 0);

        VkCommandBufferBeginInfo beginInfo {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        vkBeginCommandBuffer(cmdBuf, &beginInfo);

        mFrameRecording = true;
        mFrameCounter++;
        mDebugGroupDepth = 0;

        // 本帧槽的 fence 已经等过，上一轮在这个槽上发起的查询结果都在了
        resolveFrameQueries(mCurrentFrame, cmdBuf);

        // Transition swapchain image from UNDEFINED to TRANSFER_DST
        insertImageBarrier(cmdBuf, mCurrentRenderWindow->VkSwapChainImages[mCurrentImageIndex],
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::endRender()
    {
        auto discardActive = [this](VKQueryPtr &slot, VkCommandBuffer cmdBuf)
        {
            if (slot == nullptr)
            {
                return;
            }
            VKQueryPtr active = slot;
            slot = nullptr;

            uint32_t discardedSerial = 0;
            if (active->isActive())
            {
                active->markEnd(LOG_TAG_VKRENDERER, discardedSerial);
            }
            if (cmdBuf != VK_NULL_HANDLE && active->VkPool != VK_NULL_HANDLE)
            {
                vkCmdEndQuery(cmdBuf, active->VkPool, mCurrentFrame);
                active->LastEndFrame = mFrameCounter;

                PendingQuery pending;
                pending.Query = active;
                pending.Serial = discardedSerial;
                pending.Discard = true;
                mFrameQueries[mCurrentFrame].push_back(pending);
            }
            if (discardedSerial != 0)
            {
                active->publish(discardedSerial, QueryStatus::kInvalid, QueryResult());
            }
            T3D_LOG_WARNING(LOG_TAG_VKRENDERER,
                "endRender : %s query was still active across frame boundary; ending and invalidating serial %u !",
                getQueryTypeName(active->getQueryType()), discardedSerial);
        };

        if (isDeviceLost())
        {
            discardActive(mActiveOcclusionQuery, VK_NULL_HANDLE);
            discardActive(mActivePipelineStatsQuery, VK_NULL_HANDLE);
            mFrameRecording = false;
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        if (mCurrentRenderWindow == nullptr)
        {
            discardActive(mActiveOcclusionQuery, VK_NULL_HANDLE);
            discardActive(mActivePipelineStatsQuery, VK_NULL_HANDLE);
            return T3D_OK;
        }

        TResult ret = T3D_OK;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];

        // 未配对的活跃查询在提交前自动闭合、作废并在下一轮复用槽位前 reset
        discardActive(mActiveOcclusionQuery, cmdBuf);
        discardActive(mActivePipelineStatsQuery, cmdBuf);

        // 没配对的调试分组在提交前补齐，否则校验层报 label 不平衡
        while (mDebugGroupDepth > 0 && mVkCmdEndDebugUtilsLabel != nullptr)
        {
            mVkCmdEndDebugUtilsLabel(cmdBuf);
            mDebugGroupDepth--;
        }
        mDebugGroupDepth = 0;
        mFrameRecording = false;

        // Transition swapchain image to PRESENT_SRC
        insertImageBarrier(cmdBuf, mCurrentRenderWindow->VkSwapChainImages[mCurrentImageIndex],
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_ACCESS_TRANSFER_WRITE_BIT, 0,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);

        vkEndCommandBuffer(cmdBuf);

        // Submit
        VkSubmitInfo submitInfo {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;

        VkSemaphore waitSemaphores[] = { mVkImageAvailableSemaphores[mCurrentFrame] };
        VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_TRANSFER_BIT };
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuf;

        VkSemaphore signalSemaphores[] = { mVkRenderFinishedSemaphores[mCurrentFrame] };
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = signalSemaphores;

        const VkResult submitRes = vkQueueSubmit(mVkGraphicsQueue, 1, &submitInfo, mVkInFlightFences[mCurrentFrame]);
        if (handleVkResult(submitRes, "vkQueueSubmit"))
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    VkImageLayout VKContext::getDepthAttachmentLayout(uint32_t depthReadOnly)
    {
        // 深度与模板分开只读的两种布局是 Vulkan 1.1 核心（VK_KHR_maintenance2）
        switch (depthReadOnly & kReadOnlyDepthStencil)
        {
        case kReadOnlyDepthStencil: return VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        case kReadOnlyDepth:        return VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL;
        case kReadOnlyStencil:      return VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL;
        default:                    return VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        }
    }

    //--------------------------------------------------------------------------

    VkRenderPass VKContext::getOrCreateRenderPass(VkFormat colorFormat, VkFormat depthFormat, bool hasColor, bool depthOnly,
        uint32_t depthReadOnly)
    {
        // Compute a hash from the parameters
        size_t hash = 0;
        hash ^= std::hash<uint32_t>{}((uint32_t)colorFormat) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)depthFormat) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)hasColor) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)depthOnly) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}(depthReadOnly) + 0x9e3779b9 + (hash << 6) + (hash >> 2);

        auto it = mRenderPassCache.find(hash);
        if (it != mRenderPassCache.end())
            return it->second;

        std::vector<VkAttachmentDescription> attachments;
        VkAttachmentReference colorAttachmentRef {};
        VkAttachmentReference depthAttachmentRef {};

        VkSubpassDescription subpass {};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;

        if (hasColor && !depthOnly)
        {
            VkAttachmentDescription colorAttachment {};
            colorAttachment.format = colorFormat;
            colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
            colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            colorAttachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            attachments.push_back(colorAttachment);

            colorAttachmentRef.attachment = 0;
            colorAttachmentRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            subpass.colorAttachmentCount = 1;
            subpass.pColorAttachments = &colorAttachmentRef;
        }

        if (depthFormat != VK_FORMAT_UNDEFINED)
        {
            VkAttachmentDescription depthAttachment {};
            depthAttachment.format = depthFormat;
            depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
            depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            depthAttachment.storeOp = depthOnly ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
            depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            // 只读的部分必须保留进入 pass 前的内容，pass 结束后也不能丢弃
            if ((depthReadOnly & kReadOnlyDepth) != 0)
            {
                depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
                depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            }
            if ((depthReadOnly & kReadOnlyStencil) != 0)
            {
                depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
                depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
            }
            const VkImageLayout depthLayout = getDepthAttachmentLayout(depthReadOnly);
            if (depthReadOnly != kDepthStencilWritable)
            {
                depthAttachment.initialLayout = depthLayout;
            }
            depthAttachment.finalLayout = depthLayout;
            attachments.push_back(depthAttachment);

            depthAttachmentRef.attachment = (uint32_t)(attachments.size() - 1);
            depthAttachmentRef.layout = depthLayout;
            subpass.pDepthStencilAttachment = &depthAttachmentRef;
        }

        if (depthOnly)
        {
            subpass.colorAttachmentCount = 0;
            subpass.pColorAttachments = nullptr;
        }

        VkSubpassDependency dependency {};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dependency.srcAccessMask = 0;
        dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        if (depthReadOnly != kDepthStencilWritable)
        {
            dependency.dstAccessMask |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        }

        VkRenderPassCreateInfo renderPassInfo {};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        renderPassInfo.attachmentCount = (uint32_t)attachments.size();
        renderPassInfo.pAttachments = attachments.data();
        renderPassInfo.subpassCount = 1;
        renderPassInfo.pSubpasses = &subpass;
        renderPassInfo.dependencyCount = 1;
        renderPassInfo.pDependencies = &dependency;

        VkRenderPass renderPass = VK_NULL_HANDLE;
        VkResult result = vkCreateRenderPass(mVkDevice, &renderPassInfo, nullptr, &renderPass);
        if (result != VK_SUCCESS)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create render pass for RT ! VK ERROR [%d]", result);
            return VK_NULL_HANDLE;
        }

        mRenderPassCache[hash] = renderPass;
        return renderPass;
    }

    //--------------------------------------------------------------------------

    VkFramebuffer VKContext::getOrCreateFramebuffer(VkRenderPass renderPass, VkExtent2D &outExtent)
    {
        if (mCurrentRenderTarget == nullptr)
            return VK_NULL_HANDLE;

        bool depthOnly = (mCurrentRenderTarget->getNumOfRenderTextures() == 0);
        const TextureSubresource &colorSub = mCurrentRenderTarget->getColorSubresource(0);
        const TextureSubresource &depthSub = mCurrentRenderTarget->getDepthStencilSubresource();

        // 渲染目标指针 + 附件子资源作为缓存键：同一 RT 切换 Cube 面 / mip 会得到不同的帧缓冲
        size_t hash = std::hash<uintptr_t>{}((uintptr_t)mCurrentRenderTarget.get());
        hash ^= std::hash<uint64_t>{}((uint64_t)renderPass) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint64_t>{}(colorSub.key()) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint64_t>{}(depthSub.key()) + 0x9e3779b9 + (hash << 6) + (hash >> 2);

        auto it = mFramebufferCache.find(hash);
        if (it != mFramebufferCache.end())
        {
            outExtent = it->second.extent;
            return it->second.framebuffer;
        }

        std::vector<VkImageView> attachments;
        uint32_t width = 0, height = 0;
        uint32_t layers = 0;

        if (!depthOnly)
        {
            // Color attachment
            const RenderTexturePtr &colorRT = mCurrentRenderTarget->getRenderTexture();
            VKPixelBuffer2D *vkColorPB = static_cast<VKPixelBuffer2D *>(colorRT->getPixelBuffer()->getRHIResource().get());
            uint32_t colorLayers = 1;
            VkImageView view = getVkSubresourceView(vkColorPB, colorSub, true, &colorLayers);
            if (view == VK_NULL_HANDLE)
                return VK_NULL_HANDLE;
            attachments.push_back(view);
            layers = colorLayers;
        }

        // Depth attachment
        RenderTexturePtr depthStencilRT = mCurrentRenderTarget->getDepthStencil();
        if (depthStencilRT != nullptr)
        {
            VKPixelBuffer2D *vkDSPB = static_cast<VKPixelBuffer2D *>(depthStencilRT->getPixelBuffer()->getRHIResource().get());
            uint32_t depthLayers = 1;
            VkImageView view = getVkSubresourceView(vkDSPB, depthSub, true, &depthLayers);
            if (view == VK_NULL_HANDLE)
                return VK_NULL_HANDLE;
            attachments.push_back(view);
            layers = (layers == 0 || depthLayers < layers) ? depthLayers : layers;
        }

        if (!mCurrentRenderTarget->getAttachmentSize(width, height))
            return VK_NULL_HANDLE;

        if (attachments.empty() || width == 0 || height == 0)
            return VK_NULL_HANDLE;

        VkFramebufferCreateInfo fbInfo {};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = renderPass;
        fbInfo.attachmentCount = (uint32_t)attachments.size();
        fbInfo.pAttachments = attachments.data();
        fbInfo.width = width;
        fbInfo.height = height;
        fbInfo.layers = layers > 0 ? layers : 1;

        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        VkResult result = vkCreateFramebuffer(mVkDevice, &fbInfo, nullptr, &framebuffer);
        if (result != VK_SUCCESS)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create framebuffer for RT ! VK ERROR [%d]", result);
            return VK_NULL_HANDLE;
        }

        outExtent = { width, height };
        mFramebufferCache[hash] = { framebuffer, outExtent };
        return framebuffer;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::beginPass()
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        TResult ret = T3D_OK;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];

        if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            if (mCurrentRenderWindow == nullptr)
                return T3D_OK;

            // Transition swapchain image from TRANSFER_DST to COLOR_ATTACHMENT_OPTIMAL
            insertImageBarrier(cmdBuf, mCurrentRenderWindow->VkSwapChainImages[mCurrentImageIndex],
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

            // Transition depth image to DEPTH_STENCIL_ATTACHMENT_OPTIMAL
            insertImageBarrier(cmdBuf, mCurrentRenderWindow->VkDepthImage,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);

            // Begin render pass
            VkRenderPassBeginInfo renderPassInfo {};
            renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            renderPassInfo.renderPass = mVkRenderPass;
            renderPassInfo.framebuffer = mCurrentRenderWindow->VkFramebuffers[mCurrentImageIndex];
            renderPassInfo.renderArea.offset = {0, 0};
            renderPassInfo.renderArea.extent = mCurrentRenderWindow->VkSwapChainExtent;

            // Provide clear values for LOAD_OP_CLEAR attachments (color + depth)
            VkClearValue clearValues[2] {};
            clearValues[0].color = {{mClearColors[0].red(), mClearColors[0].green(), mClearColors[0].blue(), mClearColors[0].alpha()}};
            clearValues[1].depthStencil = {1.0f, 0};
            renderPassInfo.clearValueCount = 2;
            renderPassInfo.pClearValues = clearValues;

            mCurrentPassRenderPass = mVkRenderPass;
            mCurrentPassExtent = mCurrentRenderWindow->VkSwapChainExtent;

            vkCmdBeginRenderPass(cmdBuf, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

            // Set viewport and scissor (negative height flips Y to match OpenGL/D3D convention)
            VkViewport viewport {};
            viewport.x = 0.0f;
            viewport.y = (float)mCurrentRenderWindow->VkSwapChainExtent.height;
            viewport.width = (float)mCurrentRenderWindow->VkSwapChainExtent.width;
            viewport.height = -(float)mCurrentRenderWindow->VkSwapChainExtent.height;
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;
            vkCmdSetViewport(cmdBuf, 0, 1, &viewport);

            VkRect2D scissor {};
            scissor.offset = {0, 0};
            scissor.extent = mCurrentRenderWindow->VkSwapChainExtent;
            vkCmdSetScissor(cmdBuf, 0, 1, &scissor);
            mPendingScissorValid = false;
        }
        else
        {
            // Render to texture
            bool depthOnly = (mCurrentRenderTarget->getNumOfRenderTextures() == 0);
            VkFormat colorFormat = VK_FORMAT_UNDEFINED;
            VkFormat depthFormat = VK_FORMAT_UNDEFINED;
            bool hasColor = !depthOnly;

            if (hasColor)
            {
                const RenderTexturePtr &colorRT = mCurrentRenderTarget->getRenderTexture();
                VKPixelBuffer2D *vkColorPB = static_cast<VKPixelBuffer2D *>(colorRT->getPixelBuffer()->getRHIResource().get());
                PixelBuffer2D *pb2d = static_cast<PixelBuffer2D *>(colorRT->getPixelBuffer());
                colorFormat = VKMapping::get(pb2d->getDescriptor().format);

                // Transition color to COLOR_ATTACHMENT_OPTIMAL
                insertImageBarrier(cmdBuf, vkColorPB->VkTex,
                    vkColorPB->VkCurrentLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
                vkColorPB->VkCurrentLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            }

            mCurrentPassDepthReadOnly = kDepthStencilWritable;
            mCurrentPassReadOnlyDepthImage = VK_NULL_HANDLE;
            mCurrentPassReadOnlyDepthLayout = VK_IMAGE_LAYOUT_UNDEFINED;

            RenderTexturePtr depthStencilRT = mCurrentRenderTarget->getDepthStencil();
            if (depthStencilRT != nullptr)
            {
                VKPixelBuffer2D *vkDSPB = static_cast<VKPixelBuffer2D *>(depthStencilRT->getPixelBuffer()->getRHIResource().get());
                PixelBuffer2D *dsPB2D = static_cast<PixelBuffer2D *>(depthStencilRT->getPixelBuffer());
                depthFormat = VKMapping::get(dsPB2D->getDescriptor().format);

                VkImageAspectFlags dsAspect = VK_IMAGE_ASPECT_DEPTH_BIT;
                if (hasStencilComponent(depthFormat))
                    dsAspect |= VK_IMAGE_ASPECT_STENCIL_BIT;

                uint32_t readOnly = mCurrentRenderTarget->getDepthStencilReadOnly();
                if (!hasStencilComponent(depthFormat))
                {
                    readOnly &= ~kReadOnlyStencil;
                }
                const VkImageLayout depthLayout = getDepthAttachmentLayout(readOnly);

                if (readOnly == kDepthStencilWritable)
                {
                    // Transition depth to DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                    insertImageBarrier(cmdBuf, vkDSPB->VkTex,
                        vkDSPB->VkCurrentLayout, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                        0, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                        dsAspect);
                }
                else
                {
                    // 只读 pass 会边测试边采样，等之前对这张深度的读写都完成后再换布局
                    insertImageBarrier(cmdBuf, vkDSPB->VkTex,
                        vkDSPB->VkCurrentLayout, depthLayout,
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        dsAspect);
                    mCurrentPassDepthReadOnly = readOnly;
                    if ((readOnly & kReadOnlyDepth) != 0)
                    {
                        mCurrentPassReadOnlyDepthImage = vkDSPB->VkTex;
                        mCurrentPassReadOnlyDepthLayout = depthLayout;
                    }
                }
                vkDSPB->VkCurrentLayout = depthLayout;
            }

            // Get or create render pass and framebuffer
            VkRenderPass renderPass = getOrCreateRenderPass(colorFormat, depthFormat, hasColor, depthOnly, mCurrentPassDepthReadOnly);
            if (renderPass == VK_NULL_HANDLE)
                return T3D_ERR_VK_CREATE_RENDER_PASS;

            VkExtent2D extent {};
            VkFramebuffer framebuffer = getOrCreateFramebuffer(renderPass, extent);
            if (framebuffer == VK_NULL_HANDLE)
                return T3D_ERR_VK_CREATE_FRAMEBUFFER;

            mCurrentPassRenderPass = renderPass;
            mCurrentPassExtent = extent;

            // Begin render pass
            VkRenderPassBeginInfo renderPassInfo {};
            renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            renderPassInfo.renderPass = renderPass;
            renderPassInfo.framebuffer = framebuffer;
            renderPassInfo.renderArea.offset = {0, 0};
            renderPassInfo.renderArea.extent = extent;

            // Provide clear values for LOAD_OP_CLEAR attachments
            VkClearValue clearValues[2] {};
            uint32_t clearValueCount = 0;
            if (hasColor && !depthOnly)
            {
                const RenderTexturePtr &colorRT = mCurrentRenderTarget->getRenderTexture();
                const PixelBuffer2D *pb2d = static_cast<const PixelBuffer2D *>(colorRT->getPixelBuffer());
                if (PixelFormatUtil::isIntegerFormat(pb2d->getDescriptor().format))
                {
                    clearValues[clearValueCount].color.uint32[0] = mClearColors[0].red() > 0.0f ? static_cast<uint32_t>(mClearColors[0].red()) : 0u;
                    clearValues[clearValueCount].color.uint32[1] = mClearColors[0].green() > 0.0f ? static_cast<uint32_t>(mClearColors[0].green()) : 0u;
                    clearValues[clearValueCount].color.uint32[2] = mClearColors[0].blue() > 0.0f ? static_cast<uint32_t>(mClearColors[0].blue()) : 0u;
                    clearValues[clearValueCount].color.uint32[3] = mClearColors[0].alpha() > 0.0f ? static_cast<uint32_t>(mClearColors[0].alpha()) : 0u;
                }
                else
                {
                    clearValues[clearValueCount].color = {{mClearColors[0].red(), mClearColors[0].green(), mClearColors[0].blue(), mClearColors[0].alpha()}};
                }
                clearValueCount++;
            }
            if (depthFormat != VK_FORMAT_UNDEFINED)
            {
                clearValues[clearValueCount].depthStencil = {1.0f, 0};
                clearValueCount++;
            }
            renderPassInfo.clearValueCount = clearValueCount;
            renderPassInfo.pClearValues = clearValues;

            vkCmdBeginRenderPass(cmdBuf, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

            // Set viewport and scissor (negative height flips Y to match OpenGL/D3D convention)
            VkViewport viewport {};
            viewport.x = 0.0f;
            viewport.y = (float)extent.height;
            viewport.width = (float)extent.width;
            viewport.height = -(float)extent.height;
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;
            vkCmdSetViewport(cmdBuf, 0, 1, &viewport);

            VkRect2D scissor {};
            scissor.offset = {0, 0};
            scissor.extent = extent;
            vkCmdSetScissor(cmdBuf, 0, 1, &scissor);
            mPendingScissorValid = false;
        }

        mRenderPassActive = true;

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::endPass()
    {
        if (!mRenderPassActive)
            return T3D_OK;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];

        vkCmdEndRenderPass(cmdBuf);

        if (mCurrentRenderTarget != nullptr && mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            // Transition swapchain image back to TRANSFER_DST for potential blit operations
            insertImageBarrier(cmdBuf, mCurrentRenderWindow->VkSwapChainImages[mCurrentImageIndex],
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        }
        else if (mCurrentRenderTarget != nullptr && mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_TEXTURE)
        {
            bool depthOnly = (mCurrentRenderTarget->getNumOfRenderTextures() == 0);

            if (!depthOnly)
            {
                // Transition color render texture to SHADER_READ_ONLY for sampling
                const RenderTexturePtr &colorRT = mCurrentRenderTarget->getRenderTexture();
                VKPixelBuffer2D *vkColorPB = static_cast<VKPixelBuffer2D *>(colorRT->getPixelBuffer()->getRHIResource().get());
                insertImageBarrier(cmdBuf, vkColorPB->VkTex,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                vkColorPB->VkCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            }

            // Transition depth to SHADER_READ_ONLY (for shadow map sampling)
            RenderTexturePtr depthStencilRT = mCurrentRenderTarget->getDepthStencil();
            if (depthStencilRT != nullptr)
            {
                VKPixelBuffer2D *vkDSPB = static_cast<VKPixelBuffer2D *>(depthStencilRT->getPixelBuffer()->getRHIResource().get());
                PixelBuffer2D *dsPB2D = static_cast<PixelBuffer2D *>(depthStencilRT->getPixelBuffer());
                VkFormat depthFormat = VKMapping::get(dsPB2D->getDescriptor().format);

                VkImageAspectFlags dsAspect = VK_IMAGE_ASPECT_DEPTH_BIT;
                if (hasStencilComponent(depthFormat))
                    dsAspect |= VK_IMAGE_ASPECT_STENCIL_BIT;

                // 只读 pass 里深度还在被采样，换布局前要等片元着色器读完
                insertImageBarrier(cmdBuf, vkDSPB->VkTex,
                    vkDSPB->VkCurrentLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                    dsAspect);
                vkDSPB->VkCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            }
        }

        mCurrentPassDepthReadOnly = kDepthStencilWritable;
        mCurrentPassReadOnlyDepthImage = VK_NULL_HANDLE;
        mCurrentPassReadOnlyDepthLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        mRenderPassActive = false;
        mVkCurrentPipeline = VK_NULL_HANDLE;

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void VKContext::insertImageBarrier(VkCommandBuffer cmdBuf, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout, VkAccessFlags srcAccess, VkAccessFlags dstAccess, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage, VkImageAspectFlags aspect)
    {
        VkImageMemoryBarrier barrier {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = aspect;
        // 布局按整张图像跟踪，因此屏障覆盖全部 mip / 层
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        barrier.srcAccessMask = srcAccess;
        barrier.dstAccessMask = dstAccess;

        vkCmdPipelineBarrier(cmdBuf, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    //--------------------------------------------------------------------------

    RHIRenderTargetPtr VKContext::createRenderWindow(RenderWindow *renderWindow)
    {
        VKRenderWindowPtr vkRenderWindow = VKRenderWindow::create(renderWindow);

        TResult ret = T3D_OK;

        do
        {
            const RenderWindowDesc &desc = renderWindow->getDescriptor();

            // Create Win32 surface
            SysWMInfo info;
            renderWindow->getSystemInfo(info);

            VkWin32SurfaceCreateInfoKHR surfaceCreateInfo {};
            surfaceCreateInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
            surfaceCreateInfo.hwnd = (HWND)info.hWnd;
            surfaceCreateInfo.hinstance = GetModuleHandle(nullptr);

            VkResult vkResult = vkCreateWin32SurfaceKHR(mVkInstance, &surfaceCreateInfo, nullptr, &vkRenderWindow->VkSurface);
            if (vkResult != VK_SUCCESS)
            {
                ret = T3D_ERR_VK_CREATE_SURFACE;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create Win32 surface failed ! VK ERROR [%d]", vkResult);
                break;
            }

            // Verify present support
            VkBool32 presentSupport = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(mVkPhysicalDevice, mPresentQueueFamily, vkRenderWindow->VkSurface, &presentSupport);
            if (!presentSupport)
            {
                ret = T3D_ERR_VK_CREATE_SURFACE;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Queue family does not support present !");
                break;
            }

            ret = createRenderWindow(vkRenderWindow, desc.Width, desc.Height, desc.MSAA.Count, desc.MSAA.Quality);
        } while (false);

        if (T3D_FAILED(ret))
        {
            vkRenderWindow = nullptr;
        }
        else
        {
            mCurrentRenderWindow = vkRenderWindow;
        }

        return vkRenderWindow;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::createRenderWindow(VKRenderWindow *vkRenderWindow, uint32_t w, uint32_t h, uint32_t MSAACount, uint32_t MSAAQuality)
    {
        TResult ret = T3D_OK;

        do
        {
            // Query swap chain support
            VkSurfaceCapabilitiesKHR capabilities;
            vkGetPhysicalDeviceSurfaceCapabilitiesKHR(mVkPhysicalDevice, vkRenderWindow->VkSurface, &capabilities);

            uint32_t formatCount;
            vkGetPhysicalDeviceSurfaceFormatsKHR(mVkPhysicalDevice, vkRenderWindow->VkSurface, &formatCount, nullptr);
            std::vector<VkSurfaceFormatKHR> formats(formatCount);
            vkGetPhysicalDeviceSurfaceFormatsKHR(mVkPhysicalDevice, vkRenderWindow->VkSurface, &formatCount, formats.data());

            // Choose format
            VkSurfaceFormatKHR surfaceFormat = formats[0];
            for (const auto &f : formats)
            {
                if (f.format == VK_FORMAT_B8G8R8A8_UNORM && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                {
                    surfaceFormat = f;
                    break;
                }
            }

            // Choose extent
            VkExtent2D extent;
            if (capabilities.currentExtent.width != UINT32_MAX)
            {
                extent = capabilities.currentExtent;
            }
            else
            {
                extent.width = std::max(capabilities.minImageExtent.width, std::min(capabilities.maxImageExtent.width, w));
                extent.height = std::max(capabilities.minImageExtent.height, std::min(capabilities.maxImageExtent.height, h));
            }

            uint32_t imageCount = capabilities.minImageCount + 1;
            if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount)
            {
                imageCount = capabilities.maxImageCount;
            }

            // Create swap chain
            VkSwapchainCreateInfoKHR swapCreateInfo {};
            swapCreateInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
            swapCreateInfo.surface = vkRenderWindow->VkSurface;
            swapCreateInfo.minImageCount = imageCount;
            swapCreateInfo.imageFormat = surfaceFormat.format;
            swapCreateInfo.imageColorSpace = surfaceFormat.colorSpace;
            swapCreateInfo.imageExtent = extent;
            swapCreateInfo.imageArrayLayers = 1;
            swapCreateInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            swapCreateInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
            swapCreateInfo.preTransform = capabilities.currentTransform;
            swapCreateInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
            swapCreateInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
            swapCreateInfo.clipped = VK_TRUE;
            swapCreateInfo.oldSwapchain = VK_NULL_HANDLE;

            VkResult vkResult = vkCreateSwapchainKHR(mVkDevice, &swapCreateInfo, nullptr, &vkRenderWindow->VkSwapChain);
            if (vkResult != VK_SUCCESS)
            {
                ret = T3D_ERR_VK_CREATE_SWAPCHAIN;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create swapchain failed ! VK ERROR [%d]", vkResult);
                break;
            }

            vkRenderWindow->VkSwapChainImageFormat = surfaceFormat.format;
            vkRenderWindow->VkSwapChainExtent = extent;

            // Get swap chain images
            vkGetSwapchainImagesKHR(mVkDevice, vkRenderWindow->VkSwapChain, &imageCount, nullptr);
            vkRenderWindow->VkSwapChainImages.resize(imageCount);
            vkGetSwapchainImagesKHR(mVkDevice, vkRenderWindow->VkSwapChain, &imageCount, vkRenderWindow->VkSwapChainImages.data());

            // Create image views
            vkRenderWindow->VkSwapChainImageViews.resize(imageCount);
            for (uint32_t i = 0; i < imageCount; ++i)
            {
                vkRenderWindow->VkSwapChainImageViews[i] = createVkImageView(vkRenderWindow->VkSwapChainImages[i], surfaceFormat.format, VK_IMAGE_ASPECT_COLOR_BIT);
            }

            // Create render pass (if not already created)
            if (mVkRenderPass == VK_NULL_HANDLE)
            {
                VkAttachmentDescription colorAttachment {};
                colorAttachment.format = surfaceFormat.format;
                colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
                colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
                colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

                VkAttachmentDescription depthAttachment {};
                depthAttachment.format = VK_FORMAT_D32_SFLOAT;
                depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
                depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
                depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
                depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

                VkAttachmentReference colorAttachmentRef {};
                colorAttachmentRef.attachment = 0;
                colorAttachmentRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

                VkAttachmentReference depthAttachmentRef {};
                depthAttachmentRef.attachment = 1;
                depthAttachmentRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

                VkSubpassDescription subpass {};
                subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
                subpass.colorAttachmentCount = 1;
                subpass.pColorAttachments = &colorAttachmentRef;
                subpass.pDepthStencilAttachment = &depthAttachmentRef;

                VkSubpassDependency dependency {};
                dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
                dependency.dstSubpass = 0;
                dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
                dependency.srcAccessMask = 0;
                dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
                dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

                VkAttachmentDescription attachments[] = { colorAttachment, depthAttachment };

                VkRenderPassCreateInfo renderPassInfo {};
                renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
                renderPassInfo.attachmentCount = 2;
                renderPassInfo.pAttachments = attachments;
                renderPassInfo.subpassCount = 1;
                renderPassInfo.pSubpasses = &subpass;
                renderPassInfo.dependencyCount = 1;
                renderPassInfo.pDependencies = &dependency;

                vkResult = vkCreateRenderPass(mVkDevice, &renderPassInfo, nullptr, &mVkRenderPass);
                if (vkResult != VK_SUCCESS)
                {
                    ret = T3D_ERR_VK_CREATE_RENDER_PASS;
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create render pass failed ! VK ERROR [%d]", vkResult);
                    break;
                }
            }

            // Create depth image
            createVkImage(extent.width, extent.height, VK_FORMAT_D32_SFLOAT, VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                vkRenderWindow->VkDepthImage, vkRenderWindow->VkDepthImageMemory);
            vkRenderWindow->VkDepthImageView = createVkImageView(vkRenderWindow->VkDepthImage, VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT);

            // Create framebuffers
            vkRenderWindow->VkFramebuffers.resize(imageCount);
            for (uint32_t i = 0; i < imageCount; ++i)
            {
                VkImageView attachments[] = { vkRenderWindow->VkSwapChainImageViews[i], vkRenderWindow->VkDepthImageView };

                VkFramebufferCreateInfo fbInfo {};
                fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
                fbInfo.renderPass = mVkRenderPass;
                fbInfo.attachmentCount = 2;
                fbInfo.pAttachments = attachments;
                fbInfo.width = extent.width;
                fbInfo.height = extent.height;
                fbInfo.layers = 1;

                vkResult = vkCreateFramebuffer(mVkDevice, &fbInfo, nullptr, &vkRenderWindow->VkFramebuffers[i]);
                if (vkResult != VK_SUCCESS)
                {
                    ret = T3D_ERR_VK_CREATE_FRAMEBUFFER;
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create framebuffer failed ! VK ERROR [%d]", vkResult);
                    break;
                }
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::resizeRenderWindow(VKRenderWindow *rw, uint32_t w, uint32_t h)
    {
        TResult ret = T3D_OK;

        do
        {
            vkDeviceWaitIdle(mVkDevice);

            // Cleanup old resources
            for (auto fb : rw->VkFramebuffers)
                vkDestroyFramebuffer(mVkDevice, fb, nullptr);
            rw->VkFramebuffers.clear();

            for (auto iv : rw->VkSwapChainImageViews)
                vkDestroyImageView(mVkDevice, iv, nullptr);
            rw->VkSwapChainImageViews.clear();

            if (rw->VkDepthImageView != VK_NULL_HANDLE)
                vkDestroyImageView(mVkDevice, rw->VkDepthImageView, nullptr);
            if (rw->VkDepthImage != VK_NULL_HANDLE)
                vkDestroyImage(mVkDevice, rw->VkDepthImage, nullptr);
            if (rw->VkDepthImageMemory != VK_NULL_HANDLE)
                vkFreeMemory(mVkDevice, rw->VkDepthImageMemory, nullptr);

            VkSwapchainKHR oldSwapchain = rw->VkSwapChain;
            rw->VkSwapChain = VK_NULL_HANDLE;
            if (oldSwapchain != VK_NULL_HANDLE)
                vkDestroySwapchainKHR(mVkDevice, oldSwapchain, nullptr);

            // Recreate
            ret = createRenderWindow(rw, w, h, 1, 0);
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::resizeRenderTexture(RenderTexture *rt, uint32_t w, uint32_t h)
    {
        (void)rt;
        (void)w;
        (void)h;
        T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "resizeRenderTexture : not implemented on Vulkan yet !");
        return T3D_ERR_NOT_IMPLEMENT;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::resizeRenderTarget(RenderTarget *rt, uint32_t w, uint32_t h)
    {
        // TODO: dispatch to resizeRenderWindow or resizeRenderTexture
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr VKContext::createRenderTexture(PixelBuffer2D *buffer)
    {
        VKPixelBuffer2DPtr vkPixelBuffer = VKPixelBuffer2D::create();

        TResult ret = T3D_OK;

        do
        {
            if (buffer == nullptr)
            {
                ret = T3D_ERR_INVALID_POINTER;
                break;
            }

            const auto &desc = buffer->getDescriptor();
            if (desc.width == 0 || desc.height == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "createRenderTexture : invalid size [%u x %u] !", desc.width, desc.height);
                ret = T3D_ERR_INVALID_PARAM;
                break;
            }
            if (!mCapabilities.checkRenderTextureFormat(LOG_TAG_VKRENDERER, "createRenderTexture", desc.format,
                desc.sampleDesc.Count, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
                || !mCapabilities.checkRenderTextureLayout(LOG_TAG_VKRENDERER, "createRenderTexture", desc, buffer->getGPUAccess()))
            {
                ret = T3D_ERR_INVALID_PARAM;
                break;
            }
            VkFormat format = VKMapping::get(desc.format);
            const uint32_t mipLevels = desc.mipmaps > 0 ? desc.mipmaps : 1;
            const uint32_t layers = desc.arraySize > 0 ? desc.arraySize : 1;
            const bool cubemap = desc.cubemap;
            VkImageViewType sampleViewType = VK_IMAGE_VIEW_TYPE_2D;
            if (cubemap)
            {
                sampleViewType = (layers == 6) ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
            }
            else if (layers > 1)
            {
                sampleViewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
            }
            const VkImageViewType attachViewType = (layers > 1) ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
            vkPixelBuffer->VkMipLevels = mipLevels;
            vkPixelBuffer->VkLayers = layers;
            vkPixelBuffer->VkCubemap = cubemap;
            vkPixelBuffer->VkPixelFormat = format;

            // Determine usage and aspect based on format
            VkImageUsageFlags usage;
            VkImageAspectFlags aspect;

            if (isDepthFormat(format))
            {
                usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
                aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
                if (hasStencilComponent(format))
                    aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
            }
            else
            {
                usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            }

            // Create image for render texture
            ret = createVkImage(desc.width, desc.height, format, VK_IMAGE_TILING_OPTIMAL,
                usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                vkPixelBuffer->VkTex, vkPixelBuffer->VkTexMemory,
                mipLevels, layers, cubemap ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0);
            if (T3D_FAILED(ret))
                break;

            // Create image view(s)
            if (isDepthFormat(format))
            {
                // Attachment view: full depth+stencil aspect for framebuffer
                vkPixelBuffer->VkDSView = createVkImageView(vkPixelBuffer->VkTex, format, aspect,
                    attachViewType, 0, 1, 0, layers);
                // Sampling view: depth-only aspect (Vulkan spec requires single aspect for descriptor sampling)
                vkPixelBuffer->VkTexView = createVkImageView(vkPixelBuffer->VkTex, format, VK_IMAGE_ASPECT_DEPTH_BIT,
                    sampleViewType, 0, mipLevels, 0, layers);
            }
            else
            {
                vkPixelBuffer->VkTexView = createVkImageView(vkPixelBuffer->VkTex, format, aspect,
                    sampleViewType, 0, mipLevels, 0, layers);
                if (mipLevels == 1 && sampleViewType == attachViewType)
                {
                    vkPixelBuffer->VkRTView = vkPixelBuffer->VkTexView;
                }
                else
                {
                    vkPixelBuffer->VkRTView = createVkImageView(vkPixelBuffer->VkTex, format, aspect,
                        attachViewType, 0, 1, 0, layers);
                }
            }
        } while (false);

        if (T3D_FAILED(ret))
        {
            vkPixelBuffer = nullptr;
        }

        return vkPixelBuffer;
    }

    //--------------------------------------------------------------------------

    VkImageView VKContext::getVkSubresourceView(VKPixelBuffer2D *pb, const TextureSubresource &sub, bool attachment,
        uint32_t *outLayers)
    {
        if (pb == nullptr || pb->VkTex == VK_NULL_HANDLE || pb->VkPixelFormat == VK_FORMAT_UNDEFINED)
        {
            return VK_NULL_HANDLE;
        }

        TextureSubresource r;
        if (!sub.resolve(pb->VkMipLevels, pb->VkLayers, r))
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Texture subresource (mip %u, slice %u) is out of range (mips %u, layers %u) !",
                sub.mipLevel, sub.firstSlice, pb->VkMipLevels, pb->VkLayers);
            return VK_NULL_HANDLE;
        }
        if (attachment)
        {
            r.mipCount = 1;
        }

        if (outLayers != nullptr)
        {
            *outLayers = r.sliceCount;
        }

        const bool allLayers = (r.firstSlice == 0 && r.sliceCount == pb->VkLayers);
        if (allLayers && r.mipLevel == 0)
        {
            if (attachment)
            {
                return isDepthFormat(pb->VkPixelFormat) ? pb->VkDSView : pb->VkRTView;
            }
            if (r.mipCount == pb->VkMipLevels)
            {
                return pb->VkTexView;
            }
        }

        const uint64_t key = r.key() | (attachment ? (1ull << 63) : 0ull);
        auto it = pb->VkSubViews.find(key);
        if (it != pb->VkSubViews.end())
        {
            return it->second;
        }

        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        if (isDepthFormat(pb->VkPixelFormat))
        {
            aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
            if (attachment && hasStencilComponent(pb->VkPixelFormat))
            {
                aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
            }
        }

        // 与 D3D11 一致：单层资源用 2D；数组 / Cube 全选保留原维度；部分层一律 2D 数组
        VkImageViewType viewType = VK_IMAGE_VIEW_TYPE_2D;
        if (pb->VkLayers > 1)
        {
            viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
            if (!attachment && allLayers && pb->VkCubemap)
            {
                viewType = (pb->VkLayers == 6) ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
            }
        }

        VkImageView view = createVkImageView(pb->VkTex, pb->VkPixelFormat, aspect, viewType,
            r.mipLevel, r.mipCount, r.firstSlice, r.sliceCount);
        if (view != VK_NULL_HANDLE)
        {
            pb->VkSubViews.emplace(key, view);
        }
        return view;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setRenderTarget(RenderTarget *renderTarget)
    {
        if (renderTarget == nullptr)
        {
            return resetRenderTarget();
        }

        TResult ret = mCapabilities.checkRenderTarget(LOG_TAG_VKRENDERER, "setRenderTarget", renderTarget);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        // 窗口 pass 只用交换链自带的深度，外挂深度在这里不生效，只读也就无从谈起
        if (renderTarget->getType() == RenderTarget::Type::E_RT_WINDOW
            && renderTarget->getDepthStencilReadOnly() != kDepthStencilWritable)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "setRenderTarget : read-only depth stencil is only supported on render texture targets !");
            return T3D_ERR_INVALID_PARAM;
        }

        mCurrentRenderTarget = renderTarget;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setRenderTarget(RenderWindow *renderWindow, RenderTexture *depthStencil)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setRenderTarget(const RenderTexturePtr *renderTexture, uint32_t numOfTextures, RenderTexture *depthStencil)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::resetRenderTarget()
    {
        mCurrentRenderTarget = nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setViewport(const Viewport &viewport)
    {
        // Viewport is set during command buffer recording in render()
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height)
    {
        mPendingScissor.offset.x = x;
        mPendingScissor.offset.y = y;
        mPendingScissor.extent.width = width;
        mPendingScissor.extent.height = height;
        mPendingScissorValid = true;

        // 已在 render pass 内则可立即写入；否则等 render() 再应用
        if (mRenderPassActive)
        {
            VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
            vkCmdSetScissor(cmdBuf, 0, 1, &mPendingScissor);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    namespace
    {
        VkClearColorValue makeVkClearColorValue(PixelFormat format, const ColorRGBA &color)
        {
            VkClearColorValue value {};
            if (PixelFormatUtil::isIntegerFormat(format))
            {
                value.uint32[0] = color.red() > 0.0f ? static_cast<uint32_t>(color.red()) : 0u;
                value.uint32[1] = color.green() > 0.0f ? static_cast<uint32_t>(color.green()) : 0u;
                value.uint32[2] = color.blue() > 0.0f ? static_cast<uint32_t>(color.blue()) : 0u;
                value.uint32[3] = color.alpha() > 0.0f ? static_cast<uint32_t>(color.alpha()) : 0u;
            }
            else
            {
                value.float32[0] = color.red();
                value.float32[1] = color.green();
                value.float32[2] = color.blue();
                value.float32[3] = color.alpha();
            }
            return value;
        }
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearColorAttachmentImpl(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        if (mCurrentRenderTarget == nullptr || attachmentIndex >= T3D_MAX_RENDER_TARGET)
            return T3D_OK;

        mClearColors[attachmentIndex] = color;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        const bool isWindow = (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW);

        PixelFormat format = PixelFormat::E_PF_R8G8B8A8;
        if (!isWindow)
        {
            const RenderTexturePtr &rt = mCurrentRenderTarget->getRenderTexture(attachmentIndex);
            if (rt == nullptr || rt->getPixelBuffer() == nullptr)
                return T3D_OK;
            format = static_cast<const PixelBuffer2D *>(rt->getPixelBuffer())->getDescriptor().format;
        }

        const VkClearColorValue clearVal = makeVkClearColorValue(format, color);

        if (mRenderPassActive)
        {
            VkClearAttachment attachment {};
            attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            attachment.colorAttachment = attachmentIndex;
            attachment.clearValue.color = clearVal;

            VkClearRect rect {};
            rect.rect.offset = {0, 0};
            rect.rect.extent = mCurrentPassExtent;
            rect.baseArrayLayer = 0;
            rect.layerCount = 1;
            vkCmdClearAttachments(cmdBuf, 1, &attachment, 1, &rect);
            return T3D_OK;
        }

        if (isWindow)
        {
            VKRenderWindow *vkWin = static_cast<VKRenderWindow *>(mCurrentRenderTarget->getRenderWindow()->getRHIRenderWindow());
            VkImage image = vkWin->VkSwapChainImages[vkWin->VkCurrentImageIndex];

            VkImageSubresourceRange range {};
            range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            range.levelCount = 1;
            range.layerCount = 1;
            vkCmdClearColorImage(cmdBuf, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearVal, 1, &range);
        }
        else
        {
            const RenderTexturePtr &rt = mCurrentRenderTarget->getRenderTexture(attachmentIndex);
            VKPixelBuffer2D *vkPB = static_cast<VKPixelBuffer2D *>(rt->getPixelBuffer()->getRHIResource().get());
            const PixelBuffer2DDesc &desc = static_cast<const PixelBuffer2D *>(rt->getPixelBuffer())->getDescriptor();

            TextureSubresource resolved {};
            if (!mCurrentRenderTarget->getColorSubresource(attachmentIndex).resolve(desc.mipmaps, desc.arraySize, resolved))
            {
                resolved.mipLevel = 0;
                resolved.mipCount = 1;
                resolved.firstSlice = 0;
                resolved.sliceCount = 1;
            }

            // Transition to TRANSFER_DST using tracked layout
            insertImageBarrier(cmdBuf, vkPB->VkTex,
                vkPB->VkCurrentLayout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
            vkPB->VkCurrentLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

            VkImageSubresourceRange range {};
            range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            range.baseMipLevel = resolved.mipLevel;
            range.levelCount = 1;
            range.baseArrayLayer = resolved.firstSlice;
            range.layerCount = resolved.sliceCount;
            vkCmdClearColorImage(cmdBuf, vkPB->VkTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearVal, 1, &range);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearColor(const ColorRGBA &color)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        const uint32_t count = RHICapabilities::getColorOutputCount(mCurrentRenderTarget.get());
        for (uint32_t i = 0; i < count; ++i)
        {
            const TResult ret = clearColorAttachmentImpl(i, color);
            if (T3D_FAILED(ret))
                return ret;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        const TResult checkRet = RHICapabilities::checkClearColorAttachment(
            LOG_TAG_VKRENDERER, "clearColor", mCurrentRenderTarget.get(), attachmentIndex);
        if (T3D_FAILED(checkRet))
            return checkRet;

        return clearColorAttachmentImpl(attachmentIndex, color);
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearColor(const ColorArray &colors)
    {
        if (mCurrentRenderTarget == nullptr || colors.empty())
            return T3D_OK;

        const uint32_t colorCount = static_cast<uint32_t>(colors.size());
        const TResult checkRet = RHICapabilities::checkClearColorArray(
            LOG_TAG_VKRENDERER, "clearColor", mCurrentRenderTarget.get(), colorCount);
        if (T3D_FAILED(checkRet))
            return checkRet;

        for (uint32_t i = 0; i < colorCount; ++i)
        {
            const TResult attachRet = RHICapabilities::checkClearColorAttachment(
                LOG_TAG_VKRENDERER, "clearColor", mCurrentRenderTarget.get(), i);
            if (T3D_FAILED(attachRet))
                return attachRet;
        }

        for (uint32_t i = 0; i < colorCount; ++i)
        {
            const TResult ret = clearColorAttachmentImpl(i, colors[i]);
            if (T3D_FAILED(ret))
                return ret;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearDepth(Real depth)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        if (mCurrentRenderTarget->getDepthStencil() == nullptr)
            return T3D_OK;

        if (RHICapabilities::filterDepthStencilClear(LOG_TAG_VKRENDERER, "clearDepth", mCurrentRenderTarget.get(), kReadOnlyDepth) == 0)
            return T3D_OK;

        RenderTexturePtr depthStencil = mCurrentRenderTarget->getDepthStencil();

        if (depthStencil == nullptr)
            return T3D_OK;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        VKPixelBuffer2D *vkDS = static_cast<VKPixelBuffer2D *>(depthStencil->getPixelBuffer()->getRHIResource().get());

        // D24S8 requires both DEPTH+STENCIL in barrier aspectMask
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;

        insertImageBarrier(cmdBuf, vkDS->VkTex,
            vkDS->VkCurrentLayout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            aspect);
        vkDS->VkCurrentLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

        // 与 D3D11_CLEAR_DEPTH 一致只清深度，模板可能是只读的
        VkClearDepthStencilValue clearValue = {depth, 0};
        VkImageSubresourceRange range {};
        range.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        range.levelCount = 1;
        range.layerCount = 1;
        vkCmdClearDepthStencilImage(cmdBuf, vkDS->VkTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearValue, 1, &range);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearDepthStencil(Real depth, uint32_t stencil)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        if (mCurrentRenderTarget->getDepthStencil() == nullptr)
            return T3D_OK;

        const uint32_t parts = RHICapabilities::filterDepthStencilClear(LOG_TAG_VKRENDERER, "clearDepthStencil",
            mCurrentRenderTarget.get(), kReadOnlyDepthStencil);
        if (parts == kReadOnlyDepth)
            return clearDepth(depth);
        if (parts == kReadOnlyStencil)
            return clearStencil(stencil);
        if (parts == 0)
            return T3D_OK;

        RenderTexturePtr depthStencilRT = mCurrentRenderTarget->getDepthStencil();

        if (depthStencilRT == nullptr)
            return T3D_OK;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        VKPixelBuffer2D *vkDS = static_cast<VKPixelBuffer2D *>(depthStencilRT->getPixelBuffer()->getRHIResource().get());

        insertImageBarrier(cmdBuf, vkDS->VkTex,
            vkDS->VkCurrentLayout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
        vkDS->VkCurrentLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

        VkClearDepthStencilValue clearValue = {depth, stencil};
        VkImageSubresourceRange range {};
        range.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        range.levelCount = 1;
        range.layerCount = 1;
        vkCmdClearDepthStencilImage(cmdBuf, vkDS->VkTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearValue, 1, &range);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearStencil(uint32_t stencil)
    {
        if (mCurrentRenderTarget == nullptr || mCurrentRenderTarget->getDepthStencil() == nullptr)
            return T3D_OK;

        if (RHICapabilities::filterDepthStencilClear(LOG_TAG_VKRENDERER, "clearStencil", mCurrentRenderTarget.get(), kReadOnlyStencil) == 0)
            return T3D_OK;

        RenderTexturePtr depthStencilRT = mCurrentRenderTarget->getDepthStencil();
        PixelBuffer2D *buffer = static_cast<PixelBuffer2D *>(depthStencilRT->getPixelBuffer());
        if (buffer == nullptr)
            return T3D_OK;

        const PixelFormat format = buffer->getDescriptor().format;
        if (!PixelFormatUtil::hasStencil(format))
        {
            return T3D_OK;
        }

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        VKPixelBuffer2D *vkDS = static_cast<VKPixelBuffer2D *>(buffer->getRHIResource().get());

        insertImageBarrier(cmdBuf, vkDS->VkTex,
            vkDS->VkCurrentLayout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_IMAGE_ASPECT_STENCIL_BIT);
        vkDS->VkCurrentLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

        VkClearDepthStencilValue clearValue = {1.0f, stencil};
        VkImageSubresourceRange range {};
        range.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
        range.levelCount = 1;
        range.layerCount = 1;
        vkCmdClearDepthStencilImage(cmdBuf, vkDS->VkTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearValue, 1, &range);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIBlendStatePtr VKContext::createBlendState(BlendState *state)
    {
        if (!mCapabilities.checkBlendDesc(LOG_TAG_VKRENDERER, "createBlendState", state->getStateDesc()))
        {
            return nullptr;
        }

        // Vulkan blend state is part of pipeline creation, store desc for later
        VKBlendStatePtr vkState = VKBlendState::create();
        return vkState;
    }

    //--------------------------------------------------------------------------

    RHIDepthStencilStatePtr VKContext::createDepthStencilState(DepthStencilState *state)
    {
        VKDepthStencilStatePtr vkState = VKDepthStencilState::create();
        return vkState;
    }

    //--------------------------------------------------------------------------

    RHIRasterizerStatePtr VKContext::createRasterizerState(RasterizerState *state)
    {
        VKRasterizerStatePtr vkState = VKRasterizerState::create();
        return vkState;
    }

    //--------------------------------------------------------------------------

    RHISamplerStatePtr VKContext::createSamplerState(SamplerState *state)
    {
        if (state == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "createSamplerState : sampler state is null !");
            return nullptr;
        }

        const SamplerDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkSamplerDesc(LOG_TAG_VKRENDERER, "createSamplerState", desc))
        {
            return nullptr;
        }

        VKSamplerStatePtr vkState = VKSamplerState::create();

        VkSamplerReductionModeCreateInfoEXT reductionInfo {};
        VkSamplerCreateInfo samplerInfo {};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        if (desc.ReductionMode != SamplerReductionMode::kStandard)
        {
            reductionInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_REDUCTION_MODE_CREATE_INFO_EXT;
            reductionInfo.reductionMode = (desc.ReductionMode == SamplerReductionMode::kMin)
                ? VK_SAMPLER_REDUCTION_MODE_MIN_EXT : VK_SAMPLER_REDUCTION_MODE_MAX_EXT;
            samplerInfo.pNext = &reductionInfo;
        }
        samplerInfo.magFilter = VKMapping::get(desc.MagFilter);
        samplerInfo.minFilter = VKMapping::get(desc.MinFilter);
        samplerInfo.mipmapMode = VKMapping::getMipmapMode(desc.MipFilter);
        samplerInfo.addressModeU = VKMapping::get(desc.AddressU);
        samplerInfo.addressModeV = VKMapping::get(desc.AddressV);
        samplerInfo.addressModeW = VKMapping::get(desc.AddressW);
        samplerInfo.mipLodBias = desc.MipLODBias;
        samplerInfo.anisotropyEnable = (desc.MaxAnisotropy > 1) ? VK_TRUE : VK_FALSE;
        samplerInfo.maxAnisotropy = (float)desc.MaxAnisotropy;
        samplerInfo.compareEnable = desc.IsComparison ? VK_TRUE : VK_FALSE;
        samplerInfo.compareOp = VKMapping::get(desc.CompareFunc);
        samplerInfo.minLod = desc.MinLOD;
        samplerInfo.maxLod = (desc.MipFilter == FilterOptions::kNone) ? 0.0f : desc.MaxLOD;
        samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        samplerInfo.unnormalizedCoordinates = VK_FALSE;

        VkResult vkResult = vkCreateSampler(mVkDevice, &samplerInfo, nullptr, &vkState->VkSamp);
        if (vkResult != VK_SUCCESS)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create VkSampler ! VK ERROR [%d]", vkResult);
            vkState = nullptr;
        }
        else
        {
            vkState->VkDev = mVkDevice;
        }

        return vkState;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setBlendState(BlendState *state)
    {
        if (state != nullptr)
        {
            // createBlendState rejected the desc, it must not reach pipeline creation
            if (state->getRHIState() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "setBlendState : blend state was rejected by createBlendState !");
                return T3D_ERR_INVALID_PARAM;
            }
            if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_VKRENDERER, "setBlendState",
                state->getStateDesc(), mCurrentRenderTarget.get()))
            {
                return T3D_ERR_INVALID_PARAM;
            }
            mCurrentBlendDesc = state->getStateDesc();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setBlendConstant(const ColorRGBA &color)
    {
        mBlendConstant[0] = color.red();
        mBlendConstant[1] = color.green();
        mBlendConstant[2] = color.blue();
        mBlendConstant[3] = color.alpha();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setDepthStencilState(DepthStencilState *state)
    {
        if (state != nullptr)
        {
            mCurrentDepthStencilDesc = state->getStateDesc();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setRasterizerState(RasterizerState *state)
    {
        if (state != nullptr)
        {
            mCurrentRasterizerDesc = state->getStateDesc();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIVertexDeclarationPtr VKContext::createVertexDeclaration(VertexDeclaration *decl)
    {
        VKVertexDeclarationPtr vkDecl = VKVertexDeclaration::create();
        return vkDecl;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setVertexDeclaration(VertexDeclaration *decl)
    {
        if (decl == nullptr)
            return T3D_OK;

        mVertexBindings.clear();
        mVertexAttributes.clear();

        const VertexAttributes &attrs = decl->getAttributes();

        // Collect unique bindings (slots)
        std::set<uint32_t> slots;
        for (size_t i = 0; i < attrs.size(); ++i)
        {
            slots.insert(attrs[i].getSlot());
        }

        // Create binding descriptions
        for (uint32_t slot : slots)
        {
            // 同一 slot 内的 InputRate 已由 VertexDeclaration::validateInputRates() 保证一致，
            // 因此取第一个匹配属性的速率即可
            VertexAttribute::InputRate rate = VertexAttribute::InputRate::kPerVertex;
            uint32_t stepRate = 0;
            for (size_t i = 0; i < attrs.size(); ++i)
            {
                if (attrs[i].getSlot() == slot)
                {
                    rate = attrs[i].getInputRate();
                    stepRate = attrs[i].getInstanceStepRate();
                    break;
                }
            }

            if (rate == VertexAttribute::InputRate::kPerInstance && stepRate > 1)
            {
                T3D_LOG_WARNING(LOG_TAG_VKRENDERER,
                    "Vulkan core does not support instance step rate > 1 (slot %u, rate %u), fallback to 1 !",
                    slot, stepRate);
            }

            VkVertexInputBindingDescription binding {};
            binding.binding = slot;
            binding.stride = decl->getVertexSize(slot);
            binding.inputRate = (rate == VertexAttribute::InputRate::kPerInstance)
                ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX;
            mVertexBindings.push_back(binding);
        }

        // Create attribute descriptions
        for (size_t i = 0; i < attrs.size(); ++i)
        {
            VkVertexInputAttributeDescription attr {};
            attr.location = (uint32_t)i;
            attr.binding = attrs[i].getSlot();
            attr.format = VKMapping::get(attrs[i].getType());
            attr.offset = attrs[i].getOffset();
            mVertexAttributes.push_back(attr);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIVertexBufferPtr VKContext::createVertexBuffer(VertexBuffer *buffer)
    {
        VKVertexBufferPtr vkBuffer = VKVertexBuffer::create();

        do
        {
            VkDeviceSize bufferSize = buffer->getBufferSize();

            TResult ret = T3D_OK;

            do
            {
                VkResult vkResult;
                ret = createVkBuffer(bufferSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                    vkBuffer->VkBuf, vkBuffer->VkBufMemory);
                if (T3D_FAILED(ret))
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create vertex buffer !");
                    break;
                }

                // Copy data if available
                if (buffer->getBuffer().Data != nullptr)
                {
                    void *data = nullptr;
                    vkResult = vkMapMemory(mVkDevice, vkBuffer->VkBufMemory, 0, bufferSize, 0, &data);
                    if (vkResult == VK_SUCCESS)
                    {
                        memcpy(data, buffer->getBuffer().Data, (size_t)bufferSize);
                        vkUnmapMemory(mVkDevice, vkBuffer->VkBufMemory);
                    }
                }
            } while (false);

            if (T3D_FAILED(ret))
            {
                vkBuffer = nullptr;
                break;
            }
        } while (false);

        return vkBuffer;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets)
    {
        if (buffers.empty())
            return T3D_OK;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];

        std::vector<VkBuffer> vkBuffers(buffers.size());
        std::vector<VkDeviceSize> vkOffsets(buffers.size());

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            VKVertexBuffer *vkVB = static_cast<VKVertexBuffer *>(buffers[i]->getRHIResource().get());
            vkBuffers[i] = vkVB->VkBuf;
            vkOffsets[i] = (i < offsets.size()) ? (VkDeviceSize)offsets[i] : 0;
        }

        vkCmdBindVertexBuffers(cmdBuf, startSlot, (uint32_t)vkBuffers.size(), vkBuffers.data(), vkOffsets.data());

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIIndexBufferPtr VKContext::createIndexBuffer(IndexBuffer *buffer)
    {
        VKIndexBufferPtr vkBuffer = VKIndexBuffer::create();

        do
        {
            VkDeviceSize bufferSize = buffer->getBufferSize();

            TResult ret = T3D_OK;

            do
            {
                ret = createVkBuffer(bufferSize, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                    vkBuffer->VkBuf, vkBuffer->VkBufMemory);
                if (T3D_FAILED(ret))
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create index buffer !");
                    break;
                }

                if (buffer->getBuffer().Data != nullptr)
                {
                    void *data = nullptr;
                    VkResult vkResult = vkMapMemory(mVkDevice, vkBuffer->VkBufMemory, 0, bufferSize, 0, &data);
                    if (vkResult == VK_SUCCESS)
                    {
                        memcpy(data, buffer->getBuffer().Data, (size_t)bufferSize);
                        vkUnmapMemory(mVkDevice, vkBuffer->VkBufMemory);
                    }
                }
            } while (false);

            if (T3D_FAILED(ret))
            {
                vkBuffer = nullptr;
                break;
            }
        } while (false);

        return vkBuffer;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setIndexBuffer(IndexBuffer *buffer)
    {
        if (buffer == nullptr)
            return T3D_OK;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        VKIndexBuffer *vkIB = static_cast<VKIndexBuffer *>(buffer->getRHIResource().get());
        VkIndexType indexType = VKMapping::get(buffer->getIndexType());

        vkCmdBindIndexBuffer(cmdBuf, vkIB->VkBuf, 0, indexType);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIConstantBufferPtr VKContext::createConstantBuffer(ConstantBuffer *buffer)
    {
        VKConstantBufferPtr vkBuffer = VKConstantBuffer::create();

        do
        {
            VkDeviceSize bufferSize = buffer->getBufferSize();

            TResult ret = T3D_OK;

            do
            {
                ret = createVkBuffer(bufferSize, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                    vkBuffer->VkBuf, vkBuffer->VkBufMemory);
                if (T3D_FAILED(ret))
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create constant buffer !");
                    break;
                }

                if (buffer->getBuffer().Data != nullptr)
                {
                    void *data = nullptr;
                    VkResult vkResult = vkMapMemory(mVkDevice, vkBuffer->VkBufMemory, 0, bufferSize, 0, &data);
                    if (vkResult == VK_SUCCESS)
                    {
                        memcpy(data, buffer->getBuffer().Data, (size_t)bufferSize);
                        vkUnmapMemory(mVkDevice, vkBuffer->VkBufMemory);
                    }
                }
            } while (false);

            if (T3D_FAILED(ret))
            {
                vkBuffer = nullptr;
                break;
            }
        } while (false);

        return vkBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer1DPtr VKContext::createPixelBuffer1D(PixelBuffer1D *buffer)
    {
        VKPixelBuffer1DPtr vkBuffer = VKPixelBuffer1D::create();
        return vkBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr VKContext::createPixelBuffer2D(PixelBuffer2D *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }
        const auto &srcDesc = buffer->getDescriptor();
        if (!RHICapabilities::checkTextureLayout(LOG_TAG_VKRENDERER, "createPixelBuffer2D",
                2, srcDesc.width, srcDesc.height, 1, srcDesc.arraySize, srcDesc.mipmaps, false, srcDesc.sampleDesc.Count)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_VKRENDERER, "createPixelBuffer2D",
                srcDesc.format, 2, srcDesc.width, srcDesc.height,
                srcDesc.sampleDesc.Count, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        VKPixelBuffer2DPtr vkBuffer = VKPixelBuffer2D::create();

        do
        {
            const auto &desc = buffer->getDescriptor();

            TResult ret = T3D_OK;

            do
            {
                VkFormat format = VKMapping::get(desc.format);
                const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                const bool hasLayout = PixelFormatUtil::isCompressed(desc.format)
                    || PixelFormatUtil::getBytesPerPixel(desc.format) > 0;

                VkImageCreateInfo imageInfo {};
                imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
                imageInfo.imageType = VK_IMAGE_TYPE_2D;
                imageInfo.extent = { desc.width, desc.height, 1 };
                imageInfo.mipLevels = mipLevels;
                imageInfo.arrayLayers = 1;
                imageInfo.format = format;
                imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
                imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
                imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

                if (vkCreateImage(mVkDevice, &imageInfo, nullptr, &vkBuffer->VkTex) != VK_SUCCESS)
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create 2D texture !");
                    ret = T3D_ERR_VK_CREATE_IMAGE;
                    break;
                }

                VkMemoryRequirements memRequirements;
                vkGetImageMemoryRequirements(mVkDevice, vkBuffer->VkTex, &memRequirements);

                VkMemoryAllocateInfo allocInfo {};
                allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
                allocInfo.allocationSize = memRequirements.size;
                allocInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

                if (vkAllocateMemory(mVkDevice, &allocInfo, nullptr, &vkBuffer->VkTexMemory) != VK_SUCCESS)
                {
                    vkDestroyImage(mVkDevice, vkBuffer->VkTex, nullptr);
                    vkBuffer->VkTex = VK_NULL_HANDLE;
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to allocate 2D texture memory !");
                    ret = T3D_ERR_VK_ALLOCATE_MEMORY;
                    break;
                }

                vkBindImageMemory(mVkDevice, vkBuffer->VkTex, vkBuffer->VkTexMemory, 0);

                VkImageViewCreateInfo viewInfo {};
                viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
                viewInfo.image = vkBuffer->VkTex;
                viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
                viewInfo.format = format;
                viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                viewInfo.subresourceRange.baseMipLevel = 0;
                viewInfo.subresourceRange.levelCount = mipLevels;
                viewInfo.subresourceRange.baseArrayLayer = 0;
                viewInfo.subresourceRange.layerCount = 1;
                vkCreateImageView(mVkDevice, &viewInfo, nullptr, &vkBuffer->VkTexView);

                // Upload data if available
                if (buffer->getBuffer().Data != nullptr && hasLayout)
                {
                    Buffer expanded;
                    const void *uploadPtr = nullptr;
                    size_t uploadSize = 0;
                    if (!preparePacked24Upload(desc.format, buffer->getBuffer().Data, buffer->getBuffer().DataSize,
                            desc.width, desc.height, 1, mipLevels, 1, expanded, uploadPtr, uploadSize))
                    {
                        T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "createPixelBuffer2D : failed to expand packed 24-bit data !");
                        ret = T3D_ERR_INVALID_PARAM;
                        break;
                    }
                    VkDeviceSize imageSize = static_cast<VkDeviceSize>(uploadSize);
                    VkBuffer stagingBuffer;
                    VkDeviceMemory stagingBufferMemory;
                    createVkBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        stagingBuffer, stagingBufferMemory);

                    void *data = nullptr;
                    vkMapMemory(mVkDevice, stagingBufferMemory, 0, imageSize, 0, &data);
                    memcpy(data, uploadPtr, uploadSize);
                    vkUnmapMemory(mVkDevice, stagingBufferMemory);
                    expanded.release();

                    VkCommandBuffer cmdBuf = beginSingleTimeCommands();

                    VkImageMemoryBarrier barrier {};
                    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    barrier.image = vkBuffer->VkTex;
                    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                    barrier.subresourceRange.baseMipLevel = 0;
                    barrier.subresourceRange.levelCount = mipLevels;
                    barrier.subresourceRange.baseArrayLayer = 0;
                    barrier.subresourceRange.layerCount = 1;
                    barrier.srcAccessMask = 0;
                    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                    vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);

                    TArray<VkBufferImageCopy> regions;
                    VkDeviceSize offset = 0;
                    for (uint32_t level = 0; level < mipLevels; ++level)
                    {
                        const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                        const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                        const VkDeviceSize levelSize = PixelFormatUtil::isPacked24Bit(desc.format)
                            ? static_cast<VkDeviceSize>(mipW) * mipH * 4u
                            : PixelFormatUtil::getSliceSize(desc.format, mipW, mipH);
                        if (offset + levelSize > imageSize)
                        {
                            break;
                        }
                        VkBufferImageCopy region {};
                        region.bufferOffset = offset;
                        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                        region.imageSubresource.mipLevel = level;
                        region.imageSubresource.baseArrayLayer = 0;
                        region.imageSubresource.layerCount = 1;
                        region.imageExtent = { mipW, mipH, 1 };
                        regions.push_back(region);
                        offset += levelSize;
                    }
                    if (!regions.empty())
                    {
                        vkCmdCopyBufferToImage(cmdBuf, stagingBuffer, vkBuffer->VkTex,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            static_cast<uint32_t>(regions.size()), regions.data());
                    }

                    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                    vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);

                    endSingleTimeCommands(cmdBuf);

                    vkBuffer->VkCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

                    vkDestroyBuffer(mVkDevice, stagingBuffer, nullptr);
                    vkFreeMemory(mVkDevice, stagingBufferMemory, nullptr);
                }
            } while (false);

            if (T3D_FAILED(ret))
            {
                vkBuffer = nullptr;
                break;
            }
        } while (false);

        return vkBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer3DPtr VKContext::createPixelBuffer3D(PixelBuffer3D *buffer)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------

    RHIPixelBufferCubemapPtr VKContext::createPixelBufferCubemap(PixelBufferCubemap *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }
        const auto &srcDesc = buffer->getDescriptor();
        if (!RHICapabilities::checkTextureLayout(LOG_TAG_VKRENDERER, "createPixelBufferCubemap",
                2, srcDesc.width, srcDesc.height, 1, srcDesc.arraySize, srcDesc.mipmaps, true, srcDesc.sampleDesc.Count)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_VKRENDERER, "createPixelBufferCubemap",
                srcDesc.format, 2, srcDesc.width, srcDesc.height, 1,
                (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        VKPixelBufferCubemapPtr vkBuffer = VKPixelBufferCubemap::create();

        do
        {
            const auto &desc = buffer->getDescriptor();
            const uint32_t faceCount = PixelBufferCubemap::FACE_COUNT;
            VkFormat format = VKMapping::get(desc.format);

            TResult ret = T3D_OK;

            do
            {
                // 6 层 + CUBE_COMPATIBLE，才能建出 VK_IMAGE_VIEW_TYPE_CUBE
                VkImageCreateInfo imageInfo {};
                imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
                imageInfo.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
                imageInfo.imageType = VK_IMAGE_TYPE_2D;
                imageInfo.extent = { desc.width, desc.height, 1 };
                imageInfo.mipLevels = 1;
                imageInfo.arrayLayers = faceCount;
                imageInfo.format = format;
                imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
                imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
                imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
                imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

                VkResult vkResult = vkCreateImage(mVkDevice, &imageInfo, nullptr, &vkBuffer->VkTex);
                if (vkResult != VK_SUCCESS)
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create cubemap image ! VK ERROR [%d]", vkResult);
                    ret = T3D_ERR_VK_CREATE_IMAGE;
                    break;
                }

                VkMemoryRequirements memRequirements;
                vkGetImageMemoryRequirements(mVkDevice, vkBuffer->VkTex, &memRequirements);

                VkMemoryAllocateInfo allocInfo {};
                allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
                allocInfo.allocationSize = memRequirements.size;
                allocInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

                vkResult = vkAllocateMemory(mVkDevice, &allocInfo, nullptr, &vkBuffer->VkTexMemory);
                if (vkResult != VK_SUCCESS)
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to allocate cubemap image memory ! VK ERROR [%d]", vkResult);
                    ret = T3D_ERR_VK_ALLOCATE_MEMORY;
                    break;
                }

                vkBindImageMemory(mVkDevice, vkBuffer->VkTex, vkBuffer->VkTexMemory, 0);

                VkImageViewCreateInfo viewInfo {};
                viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
                viewInfo.image = vkBuffer->VkTex;
                viewInfo.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
                viewInfo.format = format;
                viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                viewInfo.subresourceRange.baseMipLevel = 0;
                viewInfo.subresourceRange.levelCount = 1;
                viewInfo.subresourceRange.baseArrayLayer = 0;
                viewInfo.subresourceRange.layerCount = faceCount;

                vkResult = vkCreateImageView(mVkDevice, &viewInfo, nullptr, &vkBuffer->VkTexView);
                if (vkResult != VK_SUCCESS)
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create cubemap image view ! VK ERROR [%d]", vkResult);
                    ret = T3D_ERR_VK_CREATE_IMAGE_VIEW;
                    break;
                }

                if (buffer->getBuffer().Data != nullptr)
                {
                    Buffer expanded;
                    const void *uploadPtr = nullptr;
                    size_t uploadSize = 0;
                    if (!preparePacked24Upload(desc.format, buffer->getBuffer().Data, buffer->getBuffer().DataSize,
                            desc.width, desc.height, 1, 1, faceCount, expanded, uploadPtr, uploadSize))
                    {
                        T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "createPixelBufferCubemap : failed to expand packed 24-bit data !");
                        ret = T3D_ERR_INVALID_PARAM;
                        break;
                    }
                    VkDeviceSize imageSize = static_cast<VkDeviceSize>(uploadSize);
                    const VkDeviceSize faceSize = PixelFormatUtil::isPacked24Bit(desc.format)
                        ? static_cast<VkDeviceSize>(desc.width) * desc.height * 4u
                        : PixelFormatUtil::getSliceSize(desc.format, desc.width, desc.height);

                    VkBuffer stagingBuffer;
                    VkDeviceMemory stagingBufferMemory;
                    createVkBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        stagingBuffer, stagingBufferMemory);

                    void *data = nullptr;
                    vkMapMemory(mVkDevice, stagingBufferMemory, 0, imageSize, 0, &data);
                    memcpy(data, uploadPtr, uploadSize);
                    vkUnmapMemory(mVkDevice, stagingBufferMemory);
                    expanded.release();

                    transitionCubemapLayout(vkBuffer->VkTex, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

                    VkCommandBuffer cmdBuf = beginSingleTimeCommands();
                    VkBufferImageCopy regions[PixelBufferCubemap::FACE_COUNT] = {};
                    for (uint32_t face = 0; face < faceCount; ++face)
                    {
                        regions[face].bufferOffset = face * faceSize;
                        regions[face].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                        regions[face].imageSubresource.mipLevel = 0;
                        regions[face].imageSubresource.baseArrayLayer = face;
                        regions[face].imageSubresource.layerCount = 1;
                        regions[face].imageExtent = { desc.width, desc.height, 1 };
                    }
                    vkCmdCopyBufferToImage(cmdBuf, stagingBuffer, vkBuffer->VkTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, faceCount, regions);
                    endSingleTimeCommands(cmdBuf);

                    transitionCubemapLayout(vkBuffer->VkTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                    vkBuffer->VkCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

                    vkDestroyBuffer(mVkDevice, stagingBuffer, nullptr);
                    vkFreeMemory(mVkDevice, stagingBufferMemory, nullptr);
                }
            } while (false);

            if (T3D_FAILED(ret))
            {
                vkBuffer = nullptr;
                break;
            }
        } while (false);

        return vkBuffer;
    }

    //--------------------------------------------------------------------------

    void VKContext::transitionCubemapLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout)
    {
        VkCommandBuffer commandBuffer = beginSingleTimeCommands();

        VkImageMemoryBarrier barrier {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = PixelBufferCubemap::FACE_COUNT;

        VkPipelineStageFlags sourceStage;
        VkPipelineStageFlags destinationStage;

        if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
        {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        }
        else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        {
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        }
        else
        {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = 0;
            sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        }

        vkCmdPipelineBarrier(commandBuffer, sourceStage, destinationStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        endSingleTimeCommands(commandBuffer);
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr VKContext::createVertexShader(ShaderVariant *shader)
    {
        VKVertexShaderPtr vkShader = VKVertexShader::create();

        do
        {
            TResult ret = T3D_OK;

            do
            {
                size_t bytecodeLength = 0;
                const char *bytecode = shader->getBytesCode(bytecodeLength);

                VkShaderModuleCreateInfo createInfo {};
                createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
                createInfo.codeSize = bytecodeLength;
                createInfo.pCode = reinterpret_cast<const uint32_t *>(bytecode);

                VkResult vkResult = vkCreateShaderModule(mVkDevice, &createInfo, nullptr, &vkShader->VkModule);
                if (vkResult != VK_SUCCESS)
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create vertex shader module ! VK ERROR [%d]", vkResult);
                    ret = T3D_ERR_VK_CREATE_SHADER_MODULE;
                    break;
                }

                // Extract entry point name and binding info from SPIR-V via spirv-reflect
                SpvReflectShaderModule spvModule;
                SpvReflectResult spvResult = spvReflectCreateShaderModule(bytecodeLength, bytecode, &spvModule);
                if (spvResult == SPV_REFLECT_RESULT_SUCCESS)
                {
                    if (spvModule.entry_point_count > 0)
                    {
                        vkShader->EntryPoint = spvModule.entry_points[0].name;
                    }

                    // Extract descriptor bindings
                    uint32_t bindingCount = 0;
                    spvReflectEnumerateDescriptorBindings(&spvModule, &bindingCount, nullptr);
                    if (bindingCount > 0)
                    {
                        std::vector<SpvReflectDescriptorBinding*> spvBindings(bindingCount);
                        spvReflectEnumerateDescriptorBindings(&spvModule, &bindingCount, spvBindings.data());

                        for (uint32_t i = 0; i < bindingCount; ++i)
                        {
                            VKShaderBindingInfo info {};
                            info.binding = spvBindings[i]->binding;
                            info.set = spvBindings[i]->set;
                            info.descriptorType = (VkDescriptorType)spvBindings[i]->descriptor_type;
                            info.descriptorCount = spvBindings[i]->count;
                            info.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
                            vkShader->Bindings.push_back(info);
                        }
                    }

                    spvReflectDestroyShaderModule(&spvModule);
                }
            } while (false);

            if (T3D_FAILED(ret))
            {
                vkShader = nullptr;
                break;
            }
        } while (false);

        return vkShader;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setVertexShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            mCurrentVSModule = VK_NULL_HANDLE;
            mCurrentVSEntryPoint = "main";
            mCurrentVSBindings.clear();
            return T3D_OK;
        }

        VKVertexShader *vkShader = static_cast<VKVertexShader *>(shader->getRHIShader());
        if (vkShader != nullptr)
        {
            mCurrentVSModule = vkShader->VkModule;
            mCurrentVSEntryPoint = vkShader->EntryPoint;

            // Convert binding info to VkDescriptorSetLayoutBinding
            mCurrentVSBindings.clear();
            for (const auto &b : vkShader->Bindings)
            {
                VkDescriptorSetLayoutBinding layoutBinding {};
                layoutBinding.binding = b.binding;
                layoutBinding.descriptorType = b.descriptorType;
                layoutBinding.descriptorCount = b.descriptorCount;
                layoutBinding.stageFlags = b.stageFlags;
                mCurrentVSBindings.push_back(layoutBinding);
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        if (!mCapabilities.checkConstantBufferRanges(LOG_TAG_VKRENDERER, "setVSConstantBuffers", buffers, ranges, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        mCurrentVSCBStartSlot = startSlot;
        mCurrentVSConstantBuffers.clear();
        mCurrentVSConstantBufferOffsets.clear();
        mCurrentVSConstantBufferSizes.clear();

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] != nullptr && buffers[i]->getRHIResource() != nullptr)
            {
                VKConstantBuffer *vkCB = static_cast<VKConstantBuffer *>(buffers[i]->getRHIResource().get());
                const ConstantBufferRange range = (i < ranges.size()) ? ranges[i] : ConstantBufferRange{};
                const VkDeviceSize bufSize = static_cast<VkDeviceSize>(buffers[i]->getGPUSizeInBytes());
                const VkDeviceSize offset = static_cast<VkDeviceSize>(range.offset);
                const VkDeviceSize bindSize = (range.size > 0)
                    ? static_cast<VkDeviceSize>(range.size)
                    : (bufSize - offset);
                mCurrentVSConstantBuffers.push_back(vkCB->VkBuf);
                mCurrentVSConstantBufferOffsets.push_back(offset);
                mCurrentVSConstantBufferSizes.push_back(bindSize);
            }
            else
            {
                mCurrentVSConstantBuffers.push_back(VK_NULL_HANDLE);
                mCurrentVSConstantBufferOffsets.push_back(0);
                mCurrentVSConstantBufferSizes.push_back(0);
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        // VS texture bindings not commonly used, but store for completeness
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setVSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr VKContext::createPixelShader(ShaderVariant *shader)
    {
        VKPixelShaderPtr vkShader = VKPixelShader::create();

        do
        {
            TResult ret = T3D_OK;

            do
            {
                size_t bytecodeLength = 0;
                const char *bytecode = shader->getBytesCode(bytecodeLength);

                // Use spirv-reflect to remap PS bindings before creating VkShaderModule
                SpvReflectShaderModule spvModule;
                SpvReflectResult spvResult = spvReflectCreateShaderModule(bytecodeLength, bytecode, &spvModule);
                if (spvResult != SPV_REFLECT_RESULT_SUCCESS)
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create spirv-reflect module for pixel shader !");
                    ret = T3D_ERR_VK_CREATE_SHADER_MODULE;
                    break;
                }

                // Extract entry point name
                if (spvModule.entry_point_count > 0)
                {
                    vkShader->EntryPoint = spvModule.entry_points[0].name;
                }

                // Remap all PS descriptor bindings by +PS_BINDING_OFFSET
                uint32_t bindingCount = 0;
                spvReflectEnumerateDescriptorBindings(&spvModule, &bindingCount, nullptr);
                if (bindingCount > 0)
                {
                    std::vector<SpvReflectDescriptorBinding*> spvBindings(bindingCount);
                    spvReflectEnumerateDescriptorBindings(&spvModule, &bindingCount, spvBindings.data());

                    for (uint32_t i = 0; i < bindingCount; ++i)
                    {
                        uint32_t newBinding = spvBindings[i]->binding + PS_BINDING_OFFSET;
                        spvReflectChangeDescriptorBindingNumbers(&spvModule, spvBindings[i],
                            newBinding, SPV_REFLECT_SET_NUMBER_DONT_CHANGE);
                    }

                    // Re-enumerate after remap to get updated binding info
                    spvReflectEnumerateDescriptorBindings(&spvModule, &bindingCount, nullptr);
                    spvBindings.resize(bindingCount);
                    spvReflectEnumerateDescriptorBindings(&spvModule, &bindingCount, spvBindings.data());

                    for (uint32_t i = 0; i < bindingCount; ++i)
                    {
                        VKShaderBindingInfo info {};
                        info.binding = spvBindings[i]->binding;
                        info.set = spvBindings[i]->set;
                        info.descriptorType = (VkDescriptorType)spvBindings[i]->descriptor_type;
                        info.descriptorCount = spvBindings[i]->count;
                        info.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
                        vkShader->Bindings.push_back(info);
                    }
                }

                // Create VkShaderModule from modified SPIR-V bytecode
                VkShaderModuleCreateInfo createInfo {};
                createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
                createInfo.codeSize = spvReflectGetCodeSize(&spvModule);
                createInfo.pCode = spvReflectGetCode(&spvModule);

                VkResult vkResult = vkCreateShaderModule(mVkDevice, &createInfo, nullptr, &vkShader->VkModule);
                if (vkResult != VK_SUCCESS)
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create pixel shader module ! VK ERROR [%d]", vkResult);
                    ret = T3D_ERR_VK_CREATE_SHADER_MODULE;
                    spvReflectDestroyShaderModule(&spvModule);
                    break;
                }

                spvReflectDestroyShaderModule(&spvModule);
            } while (false);

            if (T3D_FAILED(ret))
            {
                vkShader = nullptr;
                break;
            }
        } while (false);

        return vkShader;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setPixelShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            mCurrentPSModule = VK_NULL_HANDLE;
            mCurrentPSEntryPoint = "main";
            mCurrentPSBindings.clear();
            return T3D_OK;
        }

        VKPixelShader *vkShader = static_cast<VKPixelShader *>(shader->getRHIShader());
        if (vkShader != nullptr)
        {
            mCurrentPSModule = vkShader->VkModule;
            mCurrentPSEntryPoint = vkShader->EntryPoint;

            // Convert binding info to VkDescriptorSetLayoutBinding
            mCurrentPSBindings.clear();
            for (const auto &b : vkShader->Bindings)
            {
                VkDescriptorSetLayoutBinding layoutBinding {};
                layoutBinding.binding = b.binding;
                layoutBinding.descriptorType = b.descriptorType;
                layoutBinding.descriptorCount = b.descriptorCount;
                layoutBinding.stageFlags = b.stageFlags;
                mCurrentPSBindings.push_back(layoutBinding);
            }
        }

        return T3D_OK;
    }
    TResult VKContext::setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        if (!mCapabilities.checkConstantBufferRanges(LOG_TAG_VKRENDERER, "setPSConstantBuffers", buffers, ranges, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        mCurrentPSCBStartSlot = startSlot;
        mCurrentPSConstantBuffers.clear();
        mCurrentPSConstantBufferOffsets.clear();
        mCurrentPSConstantBufferSizes.clear();

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] != nullptr && buffers[i]->getRHIResource() != nullptr)
            {
                VKConstantBuffer *vkCB = static_cast<VKConstantBuffer *>(buffers[i]->getRHIResource().get());
                const ConstantBufferRange range = (i < ranges.size()) ? ranges[i] : ConstantBufferRange{};
                const VkDeviceSize bufSize = static_cast<VkDeviceSize>(buffers[i]->getGPUSizeInBytes());
                const VkDeviceSize offset = static_cast<VkDeviceSize>(range.offset);
                const VkDeviceSize bindSize = (range.size > 0)
                    ? static_cast<VkDeviceSize>(range.size)
                    : (bufSize - offset);
                mCurrentPSConstantBuffers.push_back(vkCB->VkBuf);
                mCurrentPSConstantBufferOffsets.push_back(offset);
                mCurrentPSConstantBufferSizes.push_back(bindSize);
            }
            else
            {
                mCurrentPSConstantBuffers.push_back(VK_NULL_HANDLE);
                mCurrentPSConstantBufferOffsets.push_back(0);
                mCurrentPSConstantBufferSizes.push_back(0);
            }
        }

        return T3D_OK;
    }

    TResult VKContext::setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        mCurrentPSTexStartSlot = startSlot;
        mCurrentPSImageViews.clear();
        mCurrentPSImages.clear();

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            RHIResource *rhiResource = buffers[i] != nullptr ? buffers[i]->getRHIResource().get() : nullptr;
            const bool hasSub = i < subresources.size() && !subresources[i].isDefault();
            if (rhiResource != nullptr
                && rhiResource->getResourceType() == RHIResource::ResourceType::kPixelBufferCubemap)
            {
                mCurrentPSImageViews.push_back(static_cast<VKPixelBufferCubemap *>(rhiResource)->VkTexView);
                mCurrentPSImages.push_back(VK_NULL_HANDLE);
            }
            else if (rhiResource != nullptr && hasSub
                && rhiResource->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
            {
                // 只有渲染纹理记录了 mip / 层数，普通纹理的子资源视图暂不支持
                VKPixelBuffer2D *pb = static_cast<VKPixelBuffer2D *>(rhiResource);
                VkImageView view = getVkSubresourceView(pb, subresources[i], false);
                mCurrentPSImageViews.push_back(view != VK_NULL_HANDLE ? view : pb->VkTexView);
                mCurrentPSImages.push_back(pb->VkTex);
            }
            else if (rhiResource != nullptr)
            {
                mCurrentPSImageViews.push_back(static_cast<VKPixelBuffer2D *>(rhiResource)->VkTexView);
                mCurrentPSImages.push_back(static_cast<VKPixelBuffer2D *>(rhiResource)->VkTex);
            }
            else
            {
                mCurrentPSImageViews.push_back(VK_NULL_HANDLE);
                mCurrentPSImages.push_back(VK_NULL_HANDLE);
            }
        }

        return T3D_OK;
    }

    TResult VKContext::setPSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        mCurrentPSSamplerStartSlot = startSlot;
        mCurrentPSSamplers.clear();

        for (size_t i = 0; i < samplers.size(); ++i)
        {
            if (samplers[i] != nullptr)
            {
                VKSamplerState *vkSampler = static_cast<VKSamplerState *>(samplers[i]->getRHIResource().get());
                mCurrentPSSamplers.push_back(vkSampler->VkSamp);
            }
            else
            {
                mCurrentPSSamplers.push_back(VK_NULL_HANDLE);
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr VKContext::createHullShader(ShaderVariant *shader)
    {
        VKHullShaderPtr vkShader = VKHullShader::create();
        // Same pattern as vertex/pixel shader
        return vkShader;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setHullShader(ShaderVariant *shader) { return T3D_OK; }
    TResult VKContext::setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges) { return T3D_OK; }
    TResult VKContext::setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources) { return T3D_OK; }
    TResult VKContext::setHSSamplers(uint32_t startSlot, const Samplers &samplers) { return T3D_OK; }

    //--------------------------------------------------------------------------

    RHIShaderPtr VKContext::createDomainShader(ShaderVariant *shader)
    {
        VKDomainShaderPtr vkShader = VKDomainShader::create();
        return vkShader;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setDomainShader(ShaderVariant *shader) { return T3D_OK; }
    TResult VKContext::setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges) { return T3D_OK; }
    TResult VKContext::setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources) { return T3D_OK; }
    TResult VKContext::setDSSamplers(uint32_t startSlot, const Samplers &samplers) { return T3D_OK; }

    //--------------------------------------------------------------------------

    RHIShaderPtr VKContext::createGeometryShader(ShaderVariant *shader)
    {
        VKGeometryShaderPtr vkShader = VKGeometryShader::create();
        return vkShader;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setGeometryShader(ShaderVariant *shader) { return T3D_OK; }
    TResult VKContext::setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges) { return T3D_OK; }
    TResult VKContext::setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources) { return T3D_OK; }
    TResult VKContext::setGSSamplers(uint32_t startSlot, const Samplers &samplers) { return T3D_OK; }

    //--------------------------------------------------------------------------

    RHIShaderPtr VKContext::createComputeShader(ShaderVariant *shader)
    {
        VKComputeShaderPtr vkShader = VKComputeShader::create();
        return vkShader;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setComputeShader(ShaderVariant *shader) { return T3D_OK; }
    TResult VKContext::setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges) { return T3D_OK; }
    TResult VKContext::setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources) { return T3D_OK; }
    TResult VKContext::setCSSamplers(uint32_t startSlot, const Samplers &samplers) { return T3D_OK; }

    //--------------------------------------------------------------------------

    TResult VKContext::setPrimitiveType(PrimitiveType primitive)
    {
        mVkPrimitiveTopology = VKMapping::get(primitive);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    VkDescriptorSetLayout VKContext::getOrCreateDescriptorSetLayout(size_t &outHash)
    {
        // Merge VS and PS bindings, combining stageFlags for same binding number
        std::map<uint32_t, VkDescriptorSetLayoutBinding> mergedBindings;

        for (const auto &b : mCurrentVSBindings)
        {
            auto it = mergedBindings.find(b.binding);
            if (it != mergedBindings.end())
                it->second.stageFlags |= b.stageFlags;
            else
                mergedBindings[b.binding] = b;
        }

        for (const auto &b : mCurrentPSBindings)
        {
            auto it = mergedBindings.find(b.binding);
            if (it != mergedBindings.end())
                it->second.stageFlags |= b.stageFlags;
            else
                mergedBindings[b.binding] = b;
        }

        // Compute hash
        size_t hash = 0;
        for (const auto &pair : mergedBindings)
        {
            hash ^= std::hash<uint32_t>{}(pair.second.binding) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
            hash ^= std::hash<uint32_t>{}((uint32_t)pair.second.descriptorType) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
            hash ^= std::hash<uint32_t>{}(pair.second.stageFlags) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        }
        outHash = hash;

        // Check cache
        auto it = mDescriptorSetLayoutCache.find(hash);
        if (it != mDescriptorSetLayoutCache.end())
            return it->second;

        // Create new descriptor set layout
        std::vector<VkDescriptorSetLayoutBinding> bindingsVec;
        for (const auto &pair : mergedBindings)
            bindingsVec.push_back(pair.second);

        VkDescriptorSetLayoutCreateInfo layoutInfo {};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = (uint32_t)bindingsVec.size();
        layoutInfo.pBindings = bindingsVec.data();

        VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
        VkResult result = vkCreateDescriptorSetLayout(mVkDevice, &layoutInfo, nullptr, &dsl);
        if (result != VK_SUCCESS)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create descriptor set layout ! VK ERROR [%d]", result);
            return VK_NULL_HANDLE;
        }

        mDescriptorSetLayoutCache[hash] = dsl;
        return dsl;
    }

    //--------------------------------------------------------------------------

    VkPipelineLayout VKContext::getOrCreatePipelineLayout(VkDescriptorSetLayout dsl, size_t dslHash)
    {
        auto it = mPipelineLayoutCache.find(dslHash);
        if (it != mPipelineLayoutCache.end())
            return it->second;

        VkPipelineLayoutCreateInfo pipelineLayoutInfo {};
        pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pipelineLayoutInfo.setLayoutCount = 1;
        pipelineLayoutInfo.pSetLayouts = &dsl;

        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        VkResult result = vkCreatePipelineLayout(mVkDevice, &pipelineLayoutInfo, nullptr, &pipelineLayout);
        if (result != VK_SUCCESS)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create pipeline layout ! VK ERROR [%d]", result);
            return VK_NULL_HANDLE;
        }

        mPipelineLayoutCache[dslHash] = pipelineLayout;
        return pipelineLayout;
    }

    //--------------------------------------------------------------------------

    VkPipeline VKContext::getOrCreatePipeline()
    {
        // Compute a hash for the current pipeline state
        size_t hash = 0;
        hash ^= std::hash<uint64_t>{}((uint64_t)mCurrentVSModule) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint64_t>{}((uint64_t)mCurrentPSModule) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)mVkPrimitiveTopology) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<size_t>{}(mVertexAttributes.size()) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<size_t>{}(mVertexBindings.size()) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        // Include render pass in hash since pipeline must be compatible
        VkRenderPass currentRP = mCurrentPassRenderPass != VK_NULL_HANDLE ? mCurrentPassRenderPass : mVkRenderPass;
        hash ^= std::hash<uint64_t>{}((uint64_t)currentRP) + 0x9e3779b9 + (hash << 6) + (hash >> 2);

        // Include render state in hash (excluding depth bias values which are dynamic)
        hash ^= std::hash<uint32_t>{}((uint32_t)mCurrentRasterizerDesc.CullMode) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)mCurrentRasterizerDesc.FillMode) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)mCurrentRasterizerDesc.FrontAnticlockwise) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)mCurrentDepthStencilDesc.DepthTestEnable) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)mCurrentDepthStencilDesc.DepthWriteEnable) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)mCurrentDepthStencilDesc.DepthFunc) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)mCurrentDepthStencilDesc.StencilEnable) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        // Blend state for RT[0]
        const auto &rt0Blend = mCurrentBlendDesc.RenderTargetStates[0];
        hash ^= std::hash<uint32_t>{}((uint32_t)rt0Blend.BlendEnable) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)rt0Blend.SrcBlend) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)rt0Blend.DestBlend) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)rt0Blend.BlendOp) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)rt0Blend.SrcBlendAlpha) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)rt0Blend.DstBlendAlpha) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)rt0Blend.BlendOpAlpha) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint32_t>{}((uint32_t)rt0Blend.ColorMask) + 0x9e3779b9 + (hash << 6) + (hash >> 2);

        // Check cache
        auto it = mPipelineCache.find(hash);
        if (it != mPipelineCache.end())
            return it->second;

        // Determine if this is a depth-only pass (no pixel shader)
        bool hasPixelShader = (mCurrentPSModule != VK_NULL_HANDLE);

        // Create new pipeline
        VkPipelineShaderStageCreateInfo shaderStages[2] {};
        uint32_t stageCount = 1;

        shaderStages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        shaderStages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        shaderStages[0].module = mCurrentVSModule;
        shaderStages[0].pName = mCurrentVSEntryPoint.c_str();

        if (hasPixelShader)
        {
            shaderStages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            shaderStages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            shaderStages[1].module = mCurrentPSModule;
            shaderStages[1].pName = mCurrentPSEntryPoint.c_str();
            stageCount = 2;
        }

        // Vertex input state
        VkPipelineVertexInputStateCreateInfo vertexInputInfo {};
        vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vertexInputInfo.vertexBindingDescriptionCount = (uint32_t)mVertexBindings.size();
        vertexInputInfo.pVertexBindingDescriptions = mVertexBindings.data();
        vertexInputInfo.vertexAttributeDescriptionCount = (uint32_t)mVertexAttributes.size();
        vertexInputInfo.pVertexAttributeDescriptions = mVertexAttributes.data();

        // Input assembly
        VkPipelineInputAssemblyStateCreateInfo inputAssembly {};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = mVkPrimitiveTopology;
        inputAssembly.primitiveRestartEnable = VK_FALSE;

        // Viewport state (dynamic)
        VkPipelineViewportStateCreateInfo viewportState {};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;

        // Rasterization — read from cached desc
        VkPipelineRasterizationStateCreateInfo rasterizer {};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.depthClampEnable = VK_FALSE;
        rasterizer.rasterizerDiscardEnable = VK_FALSE;
        rasterizer.polygonMode = toVkPolygonMode(mCurrentRasterizerDesc.FillMode);
        rasterizer.lineWidth = 1.0f;
        rasterizer.cullMode = toVkCullMode(mCurrentRasterizerDesc.CullMode);
        rasterizer.frontFace = mCurrentRasterizerDesc.FrontAnticlockwise ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
        // Always enable depth bias (dynamic state); when not needed, values are set to 0
        rasterizer.depthBiasEnable = VK_TRUE;
        rasterizer.depthBiasConstantFactor = 0.0f;  // dynamic
        rasterizer.depthBiasSlopeFactor = 0.0f;     // dynamic
        rasterizer.depthBiasClamp = 0.0f;           // dynamic

        // Multisampling
        VkPipelineMultisampleStateCreateInfo multisampling {};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.sampleShadingEnable = VK_FALSE;
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        // Depth stencil — read from cached desc
        VkPipelineDepthStencilStateCreateInfo depthStencil {};
        depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthTestEnable = mCurrentDepthStencilDesc.DepthTestEnable ? VK_TRUE : VK_FALSE;
        depthStencil.depthWriteEnable = mCurrentDepthStencilDesc.DepthWriteEnable ? VK_TRUE : VK_FALSE;
        depthStencil.depthCompareOp = toVkCompareOp(mCurrentDepthStencilDesc.DepthFunc);
        depthStencil.depthBoundsTestEnable = VK_FALSE;
        depthStencil.stencilTestEnable = mCurrentDepthStencilDesc.StencilEnable ? VK_TRUE : VK_FALSE;
        if (mCurrentDepthStencilDesc.StencilEnable)
        {
            depthStencil.front.failOp = toVkStencilOp(mCurrentDepthStencilDesc.FrontFace.StencilFailOp);
            depthStencil.front.passOp = toVkStencilOp(mCurrentDepthStencilDesc.FrontFace.StencilPassOp);
            depthStencil.front.depthFailOp = toVkStencilOp(mCurrentDepthStencilDesc.FrontFace.StencilDepthFailOp);
            depthStencil.front.compareOp = toVkCompareOp(mCurrentDepthStencilDesc.FrontFace.StencilFunc);
            depthStencil.front.compareMask = mCurrentDepthStencilDesc.StencilReadMask;
            depthStencil.front.writeMask = mCurrentDepthStencilDesc.StencilWriteMask;
            depthStencil.front.reference = mCurrentDepthStencilDesc.StencilRef;

            depthStencil.back.failOp = toVkStencilOp(mCurrentDepthStencilDesc.BackFace.StencilFailOp);
            depthStencil.back.passOp = toVkStencilOp(mCurrentDepthStencilDesc.BackFace.StencilPassOp);
            depthStencil.back.depthFailOp = toVkStencilOp(mCurrentDepthStencilDesc.BackFace.StencilDepthFailOp);
            depthStencil.back.compareOp = toVkCompareOp(mCurrentDepthStencilDesc.BackFace.StencilFunc);
            depthStencil.back.compareMask = mCurrentDepthStencilDesc.StencilReadMask;
            depthStencil.back.writeMask = mCurrentDepthStencilDesc.StencilWriteMask;
            depthStencil.back.reference = mCurrentDepthStencilDesc.StencilRef;
        }

        // 只读布局下写深度 / 模板是未定义行为。currentRP 已按只读位区分，管线缓存不会混用
        if ((mCurrentPassDepthReadOnly & kReadOnlyDepth) != 0)
        {
            depthStencil.depthWriteEnable = VK_FALSE;
        }
        if ((mCurrentPassDepthReadOnly & kReadOnlyStencil) != 0)
        {
            depthStencil.front.writeMask = 0;
            depthStencil.back.writeMask = 0;
        }

        // Color blending — read from cached desc
        VkPipelineColorBlendAttachmentState colorBlendAttachment {};
        colorBlendAttachment.colorWriteMask = toVkColorWriteMask(rt0Blend.ColorMask);
        colorBlendAttachment.blendEnable = rt0Blend.BlendEnable ? VK_TRUE : VK_FALSE;
        if (rt0Blend.BlendEnable)
        {
            colorBlendAttachment.srcColorBlendFactor = toVkBlendFactor(rt0Blend.SrcBlend);
            colorBlendAttachment.dstColorBlendFactor = toVkBlendFactor(rt0Blend.DestBlend);
            colorBlendAttachment.colorBlendOp = toVkBlendOp(rt0Blend.BlendOp);
            colorBlendAttachment.srcAlphaBlendFactor = toVkBlendFactor(rt0Blend.SrcBlendAlpha);
            colorBlendAttachment.dstAlphaBlendFactor = toVkBlendFactor(rt0Blend.DstBlendAlpha);
            colorBlendAttachment.alphaBlendOp = toVkBlendOp(rt0Blend.BlendOpAlpha);
        }

        VkPipelineColorBlendStateCreateInfo colorBlending {};
        colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlending.logicOpEnable = VK_FALSE;

        // Depth-only pass: no color attachments in render pass
        bool isDepthOnlyPass = (mCurrentRenderTarget != nullptr
            && mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_TEXTURE
            && mCurrentRenderTarget->getNumOfRenderTextures() == 0);

        if (isDepthOnlyPass)
        {
            colorBlending.attachmentCount = 0;
            colorBlending.pAttachments = nullptr;
        }
        else
        {
            colorBlending.attachmentCount = 1;
            colorBlending.pAttachments = &colorBlendAttachment;
        }

        // Dynamic state — viewport, scissor, depth bias and blend constants (RHIContext::setBlendConstant)
        VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS,
            VK_DYNAMIC_STATE_BLEND_CONSTANTS };
        VkPipelineDynamicStateCreateInfo dynamicState {};
        dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamicState.dynamicStateCount = 4;
        dynamicState.pDynamicStates = dynamicStates;

        // Create pipeline
        VkGraphicsPipelineCreateInfo pipelineInfo {};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipelineInfo.stageCount = stageCount;
        pipelineInfo.pStages = shaderStages;
        pipelineInfo.pVertexInputState = &vertexInputInfo;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pViewportState = &viewportState;
        pipelineInfo.pRasterizationState = &rasterizer;
        pipelineInfo.pMultisampleState = &multisampling;
        pipelineInfo.pDepthStencilState = &depthStencil;
        pipelineInfo.pColorBlendState = &colorBlending;
        pipelineInfo.pDynamicState = &dynamicState;

        // Dynamic descriptor set layout and pipeline layout
        size_t dslHash = 0;
        VkDescriptorSetLayout dsl = getOrCreateDescriptorSetLayout(dslHash);
        VkPipelineLayout pipelineLayout = getOrCreatePipelineLayout(dsl, dslHash);
        pipelineInfo.layout = pipelineLayout;

        // Use current render pass (set by beginPass)
        pipelineInfo.renderPass = currentRP;
        pipelineInfo.subpass = 0;

        VkPipeline pipeline = VK_NULL_HANDLE;
        VkResult result = vkCreateGraphicsPipelines(mVkDevice, mVkPipelineCache, 1, &pipelineInfo, nullptr, &pipeline);
        if (result != VK_SUCCESS)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to create graphics pipeline ! VK ERROR [%d]", result);
            return VK_NULL_HANDLE;
        }

        mPipelineCache[hash] = pipeline;
        return pipeline;
    }

    //--------------------------------------------------------------------------

    VkImageLayout VKContext::getPSImageLayout(size_t index) const
    {
        if (mCurrentPassReadOnlyDepthImage != VK_NULL_HANDLE && index < mCurrentPSImages.size()
            && mCurrentPSImages[index] == mCurrentPassReadOnlyDepthImage)
        {
            return mCurrentPassReadOnlyDepthLayout;
        }
        return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::bindDescriptorSet(VkCommandBuffer cmdBuf, VkPipelineLayout pipelineLayout)
    {
        VkDescriptorSetAllocateInfo allocInfo {};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = mVkDescriptorPools[mCurrentFrame];
        allocInfo.descriptorSetCount = 1;

        size_t dslHash = 0;
        VkDescriptorSetLayout dsl = getOrCreateDescriptorSetLayout(dslHash);
        allocInfo.pSetLayouts = &dsl;

        VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
        VkResult result = vkAllocateDescriptorSets(mVkDevice, &allocInfo, &descriptorSet);
        if (result != VK_SUCCESS)
            return T3D_ERR_VK_ALLOCATE_DESCRIPTOR_SET;

        std::vector<VkWriteDescriptorSet> writes;
        std::vector<VkDescriptorBufferInfo> bufferInfos;
        std::vector<VkDescriptorImageInfo> imageInfos;

        // Reserve space to avoid reallocation invalidating pointers
        size_t totalBindings = mCurrentVSBindings.size() + mCurrentPSBindings.size();
        bufferInfos.reserve(totalBindings);
        imageInfos.reserve(totalBindings);

        // --- VS bindings (reflection-driven) ---
        uint32_t vsUboIdx = 0;
        for (const auto &b : mCurrentVSBindings)
        {
            if (b.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
            {
                if (vsUboIdx < mCurrentVSConstantBuffers.size() && mCurrentVSConstantBuffers[vsUboIdx] != VK_NULL_HANDLE)
                {
                    VkDescriptorBufferInfo bufInfo {};
                    bufInfo.buffer = mCurrentVSConstantBuffers[vsUboIdx];
                    bufInfo.offset = mCurrentVSConstantBufferOffsets[vsUboIdx];
                    bufInfo.range = mCurrentVSConstantBufferSizes[vsUboIdx];
                    bufferInfos.push_back(bufInfo);

                    VkWriteDescriptorSet write {};
                    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    write.dstSet = descriptorSet;
                    write.dstBinding = b.binding;
                    write.dstArrayElement = 0;
                    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                    write.descriptorCount = 1;
                    write.pBufferInfo = &bufferInfos.back();
                    writes.push_back(write);
                }
                vsUboIdx++;
            }
        }

        // --- PS bindings (reflection-driven) ---
        // PS bindings have been remapped by +PS_BINDING_OFFSET in createPixelShader(),
        // but mCurrentPSTexStartSlot/mCurrentPSSamplerStartSlot store the original
        // (un-offset) binding numbers from shader reflection. So we subtract
        // PS_BINDING_OFFSET first to recover the original binding, then subtract startSlot.
        uint32_t psUboIdx = 0;
        for (const auto &b : mCurrentPSBindings)
        {
            switch (b.descriptorType)
            {
            case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
            {
                if (psUboIdx < mCurrentPSConstantBuffers.size() && mCurrentPSConstantBuffers[psUboIdx] != VK_NULL_HANDLE)
                {
                    VkDescriptorBufferInfo bufInfo {};
                    bufInfo.buffer = mCurrentPSConstantBuffers[psUboIdx];
                    bufInfo.offset = mCurrentPSConstantBufferOffsets[psUboIdx];
                    bufInfo.range = mCurrentPSConstantBufferSizes[psUboIdx];
                    bufferInfos.push_back(bufInfo);

                    VkWriteDescriptorSet write {};
                    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    write.dstSet = descriptorSet;
                    write.dstBinding = b.binding;
                    write.dstArrayElement = 0;
                    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                    write.descriptorCount = 1;
                    write.pBufferInfo = &bufferInfos.back();
                    writes.push_back(write);
                }
                psUboIdx++;
                break;
            }
            case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
            {
                uint32_t texIdx = (b.binding - PS_BINDING_OFFSET) - mCurrentPSTexStartSlot;
                if (texIdx < mCurrentPSImageViews.size() && mCurrentPSImageViews[texIdx] != VK_NULL_HANDLE)
                {
                    VkDescriptorImageInfo imgInfo {};
                    imgInfo.imageView = mCurrentPSImageViews[texIdx];
                    imgInfo.imageLayout = getPSImageLayout(texIdx);
                    imgInfo.sampler = VK_NULL_HANDLE;
                    imageInfos.push_back(imgInfo);

                    VkWriteDescriptorSet write {};
                    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    write.dstSet = descriptorSet;
                    write.dstBinding = b.binding;
                    write.dstArrayElement = 0;
                    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                    write.descriptorCount = 1;
                    write.pImageInfo = &imageInfos.back();
                    writes.push_back(write);
                }
                break;
            }
            case VK_DESCRIPTOR_TYPE_SAMPLER:
            {
                uint32_t sampIdx = (b.binding - PS_BINDING_OFFSET) - mCurrentPSSamplerStartSlot;
                if (sampIdx < mCurrentPSSamplers.size() && mCurrentPSSamplers[sampIdx] != VK_NULL_HANDLE)
                {
                    VkDescriptorImageInfo imgInfo {};
                    imgInfo.imageView = VK_NULL_HANDLE;
                    imgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                    imgInfo.sampler = mCurrentPSSamplers[sampIdx];
                    imageInfos.push_back(imgInfo);

                    VkWriteDescriptorSet write {};
                    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    write.dstSet = descriptorSet;
                    write.dstBinding = b.binding;
                    write.dstArrayElement = 0;
                    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
                    write.descriptorCount = 1;
                    write.pImageInfo = &imageInfos.back();
                    writes.push_back(write);
                }
                break;
            }
            case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
            {
                uint32_t texIdx = (b.binding - PS_BINDING_OFFSET) - mCurrentPSTexStartSlot;
                uint32_t sampIdx = (b.binding - PS_BINDING_OFFSET) - mCurrentPSSamplerStartSlot;
                if (texIdx < mCurrentPSImageViews.size() && mCurrentPSImageViews[texIdx] != VK_NULL_HANDLE)
                {
                    VkDescriptorImageInfo imgInfo {};
                    imgInfo.imageView = mCurrentPSImageViews[texIdx];
                    imgInfo.imageLayout = getPSImageLayout(texIdx);
                    imgInfo.sampler = (sampIdx < mCurrentPSSamplers.size()) ? mCurrentPSSamplers[sampIdx] : VK_NULL_HANDLE;
                    imageInfos.push_back(imgInfo);

                    VkWriteDescriptorSet write {};
                    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    write.dstSet = descriptorSet;
                    write.dstBinding = b.binding;
                    write.dstArrayElement = 0;
                    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                    write.descriptorCount = 1;
                    write.pImageInfo = &imageInfos.back();
                    writes.push_back(write);
                }
                break;
            }
            default:
                break;
            }
        }

        if (!writes.empty())
        {
            vkUpdateDescriptorSets(mVkDevice, (uint32_t)writes.size(), writes.data(), 0, nullptr);
        }

        vkCmdBindDescriptorSets(cmdBuf, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
            0, 1, &descriptorSet, 0, nullptr);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::prepareDrawCall(VkCommandBuffer &outCmdBuf)
    {
        if (!mRenderPassActive)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "render() called outside an active render pass !");
            return T3D_ERR_INVALID_PARAM;
        }

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];

        // Bind pipeline
        VkPipeline pipeline = getOrCreatePipeline();
        if (pipeline == VK_NULL_HANDLE)
            return T3D_ERR_VK_CREATE_PIPELINE;

        if (pipeline != mVkCurrentPipeline)
        {
            vkCmdBindPipeline(cmdBuf, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            mVkCurrentPipeline = pipeline;
        }

        // Set dynamic depth bias
        vkCmdSetDepthBias(cmdBuf,
            mCurrentRasterizerDesc.DepthBias,
            mCurrentRasterizerDesc.DepthBiasClamp,
            mCurrentRasterizerDesc.SlopeScaledDepthBias);

        // 每次绘制都下发：blit 等内部管线不带这个动态状态，绑定它们之后命令缓冲里的值会失效
        vkCmdSetBlendConstants(cmdBuf, mBlendConstant);

        if (mPendingScissorValid)
        {
            vkCmdSetScissor(cmdBuf, 0, 1, &mPendingScissor);
        }

        // Allocate and bind descriptor set (reflection-driven)
        size_t dslHash = 0;
        VkDescriptorSetLayout dsl = getOrCreateDescriptorSetLayout(dslHash);
        if (dsl != VK_NULL_HANDLE)
        {
            VkPipelineLayout pipelineLayout = getOrCreatePipelineLayout(dsl, dslHash);
            bindDescriptorSet(cmdBuf, pipelineLayout);
        }

        outCmdBuf = cmdBuf;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
    {
        return renderIndexedInstanced(indexCount, 1, startIndex, (int32_t)baseVertex, 0);
    }

    //--------------------------------------------------------------------------

    TResult VKContext::render(uint32_t vertexCount, uint32_t startVertex)
    {
        return renderInstanced(vertexCount, 1, startVertex, 0);
    }

    //--------------------------------------------------------------------------

    TResult VKContext::renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
        uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_VKRENDERER, "renderIndexedInstanced",
            mCurrentBlendDesc, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
        TResult ret = prepareDrawCall(cmdBuf);
        if (T3D_FAILED(ret))
            return ret;

        vkCmdDrawIndexed(cmdBuf, indexCount, instanceCount, startIndex, baseVertex, startInstance);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::renderInstanced(uint32_t vertexCount, uint32_t instanceCount,
        uint32_t startVertex, uint32_t startInstance)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_VKRENDERER, "renderInstanced",
            mCurrentBlendDesc, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
        TResult ret = prepareDrawCall(cmdBuf);
        if (T3D_FAILED(ret))
            return ret;

        vkCmdDraw(cmdBuf, vertexCount, instanceCount, startVertex, startInstance);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIStructuredBufferPtr VKContext::createStructuredBuffer(StructuredBuffer *buffer) { T3D_RHI_UNSUPPORTED_PTR(supportsStructuredBuffer); }
    TResult VKContext::setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) { T3D_RHI_UNSUPPORTED(supportsStructuredBuffer); }
    TResult VKContext::setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) { T3D_RHI_UNSUPPORTED(supportsStructuredBuffer); }
    TResult VKContext::setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) { T3D_RHI_UNSUPPORTED(supportsStructuredBuffer); }
    TResult VKContext::setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts, const TextureSubresources &subresources) { T3D_RHI_UNSUPPORTED(supportsUnorderedAccess); }
    TResult VKContext::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) { T3D_RHI_UNSUPPORTED(supportsCompute); }
    TResult VKContext::dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset) { T3D_RHI_UNSUPPORTED(supportsIndirectDispatch); }
    TResult VKContext::uavBarrier(const UnorderedAccessBuffers &buffers) { T3D_RHI_UNSUPPORTED(supportsUnorderedAccess); }

    //--------------------------------------------------------------------------

    TResult VKContext::clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4])
    {
        return clearUnorderedAccessImpl(buffer, false, value, nullptr);
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearUnorderedAccess(RenderBuffer *buffer, const float value[4])
    {
        return clearUnorderedAccessImpl(buffer, true, nullptr, value);
    }

    //--------------------------------------------------------------------------

    TResult VKContext::clearUnorderedAccessImpl(RenderBuffer *buffer, bool asFloat, const uint32_t uintValue[4], const float floatValue[4])
    {
        if ((asFloat && floatValue == nullptr) || (!asFloat && uintValue == nullptr))
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "clearUnorderedAccess : value is null !");
            return T3D_ERR_INVALID_PARAM;
        }
        if (mRenderPassActive)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "clearUnorderedAccess : cannot clear inside an active render pass !");
            return T3D_ERR_INVALID_PARAM;
        }

        UAVClearTarget target;
        if (!mCapabilities.checkClearUnorderedAccess(LOG_TAG_VKRENDERER, "clearUnorderedAccess", buffer, asFloat, target))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        const bool inFrame = (mCurrentRenderWindow != nullptr);
        VkCommandBuffer cmdBuf = inFrame ? mVkCommandBuffers[mCurrentFrame] : beginSingleTimeCommands();
        TResult ret = T3D_OK;

        if (target.texture)
        {
            VkImage image = VK_NULL_HANDLE;
            VkImageLayout *layout = nullptr;
            switch (buffer->getRHIResource()->getResourceType())
            {
            case RHIResource::ResourceType::kPixelBuffer2D:
                {
                    VKPixelBuffer2D *pb = static_cast<VKPixelBuffer2D *>(buffer->getRHIResource().get());
                    image = pb->VkTex;
                    layout = &pb->VkCurrentLayout;
                }
                break;
            case RHIResource::ResourceType::kPixelBufferCubemap:
                {
                    VKPixelBufferCubemap *pb = static_cast<VKPixelBufferCubemap *>(buffer->getRHIResource().get());
                    image = pb->VkTex;
                    layout = &pb->VkCurrentLayout;
                }
                break;
            default:
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "clearUnorderedAccess : 1D and 3D images do not track a layout, so they cannot be cleared !");
                ret = T3D_ERR_NOT_IMPLEMENT;
                break;
            }

            if (ret == T3D_OK && (image == VK_NULL_HANDLE || layout == nullptr))
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "clearUnorderedAccess : image is null !");
                ret = T3D_ERR_INVALID_PARAM;
            }

            if (ret == T3D_OK)
            {
                const VkImageLayout previous = *layout;
                insertImageBarrier(cmdBuf, image, previous, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

                VkClearColorValue clear {};
                if (PixelFormatUtil::isIntegerFormat(target.format))
                {
                    clear.uint32[0] = uintValue[0];
                    clear.uint32[1] = uintValue[1];
                    clear.uint32[2] = uintValue[2];
                    clear.uint32[3] = uintValue[3];
                }
                else
                {
                    clear.float32[0] = floatValue[0];
                    clear.float32[1] = floatValue[1];
                    clear.float32[2] = floatValue[2];
                    clear.float32[3] = floatValue[3];
                }

                // 布局按整张图跟踪，清除只写 mip 0，和 D3D11 的默认 UAV 一致
                VkImageSubresourceRange range {};
                range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                range.baseMipLevel = 0;
                range.levelCount = 1;
                range.baseArrayLayer = 0;
                range.layerCount = VK_REMAINING_ARRAY_LAYERS;
                vkCmdClearColorImage(cmdBuf, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);

                const VkImageLayout restored = (previous == VK_IMAGE_LAYOUT_UNDEFINED
                    || previous == VK_IMAGE_LAYOUT_PREINITIALIZED)
                    ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : previous;
                insertImageBarrier(cmdBuf, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, restored,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
                *layout = restored;
            }
        }
        else if (asFloat || uintValue == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "clearUnorderedAccess : Vulkan can only fill a buffer with one 32-bit integer value !");
            ret = T3D_ERR_INVALID_PARAM;
        }
        else
        {
            // vkCmdFillBuffer 只能重复一个 32 位值。四个分量不同时表达不了 D3D11 的 16 字节模式
            if (uintValue[0] != uintValue[1] || uintValue[1] != uintValue[2] || uintValue[2] != uintValue[3])
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "clearUnorderedAccess : Vulkan buffer clear repeats one 32-bit value, "
                    "the four components must be equal !");
                ret = T3D_ERR_INVALID_PARAM;
            }
            else
            {
                VkBuffer vkBuf = VK_NULL_HANDLE;
                switch (buffer->getRHIResource()->getResourceType())
                {
                case RHIResource::ResourceType::kVertexBuffer:
                    vkBuf = static_cast<VKVertexBuffer *>(buffer->getRHIResource().get())->VkBuf;
                    break;
                case RHIResource::ResourceType::kIndexBuffer:
                    vkBuf = static_cast<VKIndexBuffer *>(buffer->getRHIResource().get())->VkBuf;
                    break;
                default:
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "clearUnorderedAccess : this buffer type has no Vulkan buffer !");
                    ret = T3D_ERR_NOT_IMPLEMENT;
                    break;
                }

                if (ret == T3D_OK && vkBuf == VK_NULL_HANDLE)
                {
                    T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "clearUnorderedAccess : buffer is null !");
                    ret = T3D_ERR_INVALID_PARAM;
                }

                if (ret == T3D_OK)
                {
                    vkCmdFillBuffer(cmdBuf, vkBuf, 0, target.byteSize, uintValue[0]);

                    VkBufferMemoryBarrier barrier {};
                    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
                    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT
                        | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
                    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    barrier.buffer = vkBuf;
                    barrier.offset = 0;
                    barrier.size = VK_WHOLE_SIZE;
                    vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                        0, 0, nullptr, 1, &barrier, 0, nullptr);
                }
            }
        }

        if (!inFrame)
        {
            endSingleTimeCommands(cmdBuf);
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer) { T3D_RHI_UNSUPPORTED(supportsAppendConsumeBuffer); }
    TResult VKContext::renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset) { T3D_RHI_UNSUPPORTED(supportsIndirectDraw); }
    TResult VKContext::renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset) { T3D_RHI_UNSUPPORTED(supportsIndirectDraw); }

    //--------------------------------------------------------------------------

    TResult VKContext::reset()
    {
        mCurrentRenderTarget = nullptr;
        mVkCurrentPipeline = VK_NULL_HANDLE;

        // Reset render state caches to defaults
        mCurrentRasterizerDesc = RasterizerDesc{};
        mCurrentBlendDesc = BlendDesc{};
        mCurrentDepthStencilDesc = DepthStencilDesc{};

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (src->getType() == RenderTarget::Type::E_RT_TEXTURE && src->getNumOfRenderTextures() > 0)
        {
            TextureSubresource effSrcSub = srcSubresource.isDefault() ? src->getColorSubresource(0) : srcSubresource;
            return blit(static_cast<Texture *>(src->getRenderTexture().get()), dst, srcOffset, size, dstOffset, effSrcSub, dstSubresource);
        }

        return T3D_ERR_INVALID_PARAM;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (dst->getType() == RenderTarget::Type::E_RT_TEXTURE && dst->getNumOfRenderTextures() > 0)
        {
            TextureSubresource effDstSub = dstSubresource.isDefault() ? dst->getColorSubresource(0) : dstSubresource;
            return blit(src, static_cast<Texture *>(dst->getRenderTexture().get()), srcOffset, size, dstOffset, srcSubresource, effDstSub);
        }

        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_VKRENDERER, "blit",
            src, nullptr, nullptr, dst, srcOffset, size, dstOffset, srcSubresource, dstSubresource);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        if (dst->getType() != RenderTarget::Type::E_RT_WINDOW || dst->getRenderWindow() == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        PixelBuffer *srcPB = src->getPixelBuffer();
        VkImage srcImage = VK_NULL_HANDLE;
        VkImageLayout srcLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkImageLayout *srcLayoutPtr = nullptr;
        uint32_t srcW = 0, srcH = 0, srcMips = 1, srcLayers = 1;

        if (srcPB->getType() == RenderResource::Type::kPixelBuffer2D)
        {
            VKPixelBuffer2D *vkSrcPB = static_cast<VKPixelBuffer2D *>(srcPB->getRHIResource().get());
            const auto &desc = static_cast<PixelBuffer2D *>(srcPB)->getDescriptor();
            srcImage = vkSrcPB->VkTex;
            srcLayout = vkSrcPB->VkCurrentLayout;
            srcLayoutPtr = &vkSrcPB->VkCurrentLayout;
            srcW = desc.width;
            srcH = desc.height;
            srcMips = std::max<uint32_t>(1u, desc.mipmaps);
            srcLayers = std::max<uint32_t>(1u, desc.arraySize);
        }
        else if (srcPB->getType() == RenderResource::Type::kPixelBufferCubemap)
        {
            VKPixelBufferCubemap *vkSrcPB = static_cast<VKPixelBufferCubemap *>(srcPB->getRHIResource().get());
            const auto &desc = static_cast<PixelBufferCubemap *>(srcPB)->getDescriptor();
            srcImage = vkSrcPB->VkTex;
            srcW = desc.width;
            srcH = desc.height;
            srcMips = std::max<uint32_t>(1u, desc.mipmaps);
            srcLayers = std::max<uint32_t>(PixelBufferCubemap::FACE_COUNT, desc.arraySize);
        }
        else
        {
            return T3D_ERR_INVALID_PARAM;
        }

        VKRenderWindow *vkWin = static_cast<VKRenderWindow *>(dst->getRenderWindow()->getRHIRenderWindow());
        if (srcImage == VK_NULL_HANDLE || vkWin == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        VkImage dstImage = vkWin->VkSwapChainImages[vkWin->VkCurrentImageIndex];
        uint32_t dstW = vkWin->VkSwapChainExtent.width;
        uint32_t dstH = vkWin->VkSwapChainExtent.height;

        TextureSubresource resolvedSrc {};
        if (!srcSubresource.resolve(srcMips, srcLayers, resolvedSrc))
        {
            return T3D_ERR_OUT_OF_BOUND;
        }
        const uint32_t srcMipW = TextureSubresource::getMipSize(srcW, resolvedSrc.mipLevel);
        const uint32_t srcMipH = TextureSubresource::getMipSize(srcH, resolvedSrc.mipLevel);

        insertImageBarrier(cmdBuf, srcImage,
            srcLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        VkImageBlit blitRegion {};
        blitRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blitRegion.srcSubresource.mipLevel = resolvedSrc.mipLevel;
        blitRegion.srcSubresource.baseArrayLayer = resolvedSrc.firstSlice;
        blitRegion.srcSubresource.layerCount = 1;
        blitRegion.srcOffsets[0] = {static_cast<int32_t>(srcOffset.x()), static_cast<int32_t>(srcOffset.y()), 0};
        blitRegion.srcOffsets[1] = (size.x() > 0 && size.y() > 0)
            ? VkOffset3D{static_cast<int32_t>(srcOffset.x() + size.x()), static_cast<int32_t>(srcOffset.y() + size.y()), 1}
            : VkOffset3D{static_cast<int32_t>(srcMipW), static_cast<int32_t>(srcMipH), 1};

        blitRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blitRegion.dstSubresource.mipLevel = 0;
        blitRegion.dstSubresource.baseArrayLayer = 0;
        blitRegion.dstSubresource.layerCount = 1;
        blitRegion.dstOffsets[0] = {static_cast<int32_t>(dstOffset.x()), static_cast<int32_t>(dstOffset.y()), 0};
        blitRegion.dstOffsets[1] = (size.x() > 0 && size.y() > 0)
            ? VkOffset3D{static_cast<int32_t>(dstOffset.x() + size.x()), static_cast<int32_t>(dstOffset.y() + size.y()), 1}
            : VkOffset3D{static_cast<int32_t>(dstW), static_cast<int32_t>(dstH), 1};

        vkCmdBlitImage(cmdBuf, srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            dstImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1, &blitRegion, VK_FILTER_LINEAR);

        insertImageBarrier(cmdBuf, srcImage,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        if (srcLayoutPtr != nullptr)
        {
            *srcLayoutPtr = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (src->getType() == RenderTarget::Type::E_RT_TEXTURE && src->getNumOfRenderTextures() > 0)
        {
            TextureSubresource effSrcSub = srcSubresource.isDefault() ? src->getColorSubresource(0) : srcSubresource;
            return blit(static_cast<Texture *>(src->getRenderTexture().get()), dst, srcOffset, size, dstOffset, effSrcSub, dstSubresource);
        }

        return T3D_ERR_INVALID_PARAM;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::blit(Texture *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_VKRENDERER, "blit",
            src, nullptr, dst, nullptr, srcOffset, size, dstOffset, srcSubresource, dstSubresource);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        if (mRenderPassActive)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "blit : vkCmdBlitImage cannot be called inside an active render pass !");
            return T3D_ERR_INVALID_PARAM;
        }

        struct VKTexBlitInfo
        {
            VkImage image {VK_NULL_HANDLE};
            VkImageLayout layout {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkImageLayout *layoutPtr {nullptr};
            uint32_t width {0};
            uint32_t height {0};
            uint32_t mipLevels {1};
            uint32_t arraySize {1};
            PixelFormat format {PixelFormat::E_PF_UNKNOWN};
        };

        auto extractInfo = [](Texture *tex, VKTexBlitInfo &out) -> bool
        {
            PixelBuffer *pb = tex->getPixelBuffer();
            if (pb == nullptr || pb->getRHIResource() == nullptr)
            {
                return false;
            }
            if (pb->getType() == RenderResource::Type::kPixelBuffer2D)
            {
                VKPixelBuffer2D *vkPB = static_cast<VKPixelBuffer2D *>(pb->getRHIResource().get());
                const auto &desc = static_cast<PixelBuffer2D *>(pb)->getDescriptor();
                out.image = vkPB->VkTex;
                out.layout = vkPB->VkCurrentLayout;
                out.layoutPtr = &vkPB->VkCurrentLayout;
                out.width = desc.width;
                out.height = desc.height;
                out.mipLevels = std::max<uint32_t>(1u, desc.mipmaps);
                out.arraySize = std::max<uint32_t>(1u, desc.arraySize);
                out.format = desc.format;
                return out.image != VK_NULL_HANDLE;
            }
            if (pb->getType() == RenderResource::Type::kPixelBufferCubemap)
            {
                VKPixelBufferCubemap *vkPB = static_cast<VKPixelBufferCubemap *>(pb->getRHIResource().get());
                const auto &desc = static_cast<PixelBufferCubemap *>(pb)->getDescriptor();
                out.image = vkPB->VkTex;
                out.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                out.layoutPtr = nullptr;
                out.width = desc.width;
                out.height = desc.height;
                out.mipLevels = std::max<uint32_t>(1u, desc.mipmaps);
                out.arraySize = std::max<uint32_t>(PixelBufferCubemap::FACE_COUNT, desc.arraySize);
                out.format = desc.format;
                return out.image != VK_NULL_HANDLE;
            }
            return false;
        };

        VKTexBlitInfo srcInfo {}, dstInfo {};
        if (!extractInfo(src, srcInfo) || !extractInfo(dst, dstInfo))
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "blit : unsupported source or destination texture type !");
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource resolvedSrc {}, resolvedDst {};
        if (!srcSubresource.resolve(srcInfo.mipLevels, srcInfo.arraySize, resolvedSrc)
            || !dstSubresource.resolve(dstInfo.mipLevels, dstInfo.arraySize, resolvedDst))
        {
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (resolvedSrc.mipCount != resolvedDst.mipCount)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "blit : mip count mismatch (src mips=%u, dst mips=%u) !",
                resolvedSrc.mipCount, resolvedDst.mipCount);
            return T3D_ERR_INVALID_PARAM;
        }

        const bool isFullCopy = (size == Vector3::ZERO);
        const bool integerBlit = PixelFormatUtil::isIntegerFormat(srcInfo.format)
            || PixelFormatUtil::isIntegerFormat(dstInfo.format);
        const VkFilter blitFilter = integerBlit ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        insertImageBarrier(cmdBuf, srcInfo.image,
            srcInfo.layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        insertImageBarrier(cmdBuf, dstInfo.image,
            dstInfo.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        for (uint32_t m = 0; m < resolvedSrc.mipCount; ++m)
        {
            const uint32_t srcMip = resolvedSrc.mipLevel + m;
            const uint32_t dstMip = resolvedDst.mipLevel + m;
            const uint32_t srcMipW = TextureSubresource::getMipSize(srcInfo.width, srcMip);
            const uint32_t srcMipH = TextureSubresource::getMipSize(srcInfo.height, srcMip);
            const uint32_t dstMipW = TextureSubresource::getMipSize(dstInfo.width, dstMip);
            const uint32_t dstMipH = TextureSubresource::getMipSize(dstInfo.height, dstMip);
            const bool mipFullCopy = isFullCopy || resolvedSrc.mipCount > 1;

            VkImageBlit blitRegion {};
            blitRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blitRegion.srcSubresource.mipLevel = srcMip;
            blitRegion.srcSubresource.baseArrayLayer = resolvedSrc.firstSlice;
            blitRegion.srcSubresource.layerCount = resolvedSrc.sliceCount;
            blitRegion.srcOffsets[0] = mipFullCopy
                ? VkOffset3D{0, 0, 0}
                : VkOffset3D{static_cast<int32_t>(srcOffset.x()), static_cast<int32_t>(srcOffset.y()), 0};
            blitRegion.srcOffsets[1] = mipFullCopy
                ? VkOffset3D{static_cast<int32_t>(srcMipW), static_cast<int32_t>(srcMipH), 1}
                : VkOffset3D{static_cast<int32_t>(srcOffset.x() + size.x()), static_cast<int32_t>(srcOffset.y() + size.y()), 1};

            blitRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blitRegion.dstSubresource.mipLevel = dstMip;
            blitRegion.dstSubresource.baseArrayLayer = resolvedDst.firstSlice;
            blitRegion.dstSubresource.layerCount = resolvedDst.sliceCount;
            blitRegion.dstOffsets[0] = mipFullCopy
                ? VkOffset3D{0, 0, 0}
                : VkOffset3D{static_cast<int32_t>(dstOffset.x()), static_cast<int32_t>(dstOffset.y()), 0};
            blitRegion.dstOffsets[1] = mipFullCopy
                ? VkOffset3D{static_cast<int32_t>(dstMipW), static_cast<int32_t>(dstMipH), 1}
                : VkOffset3D{static_cast<int32_t>(dstOffset.x() + size.x()), static_cast<int32_t>(dstOffset.y() + size.y()), 1};

            vkCmdBlitImage(cmdBuf, srcInfo.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                dstInfo.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                1, &blitRegion, blitFilter);
        }

        insertImageBarrier(cmdBuf, srcInfo.image,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        insertImageBarrier(cmdBuf, dstInfo.image,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

        if (srcInfo.layoutPtr != nullptr)
        {
            *srcInfo.layoutPtr = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        if (dstInfo.layoutPtr != nullptr)
        {
            *dstInfo.layoutPtr = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::generateMips(PixelBuffer *buffer)
    {
        if (!mCapabilities.checkGenerateMips(LOG_TAG_VKRENDERER, "generateMips", buffer))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (mRenderPassActive)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "generateMips : can not blit inside an active render pass !");
            return T3D_ERR_INVALID_PARAM;
        }

        VKPixelBuffer2D *pb = static_cast<VKPixelBuffer2D *>(buffer->getRHIResource().get());
        const PixelBuffer2DDesc &desc = static_cast<PixelBuffer2D *>(buffer)->getDescriptor();

        // 帧内录制到当前命令缓冲，保证排在之前的渲染之后；没有窗口时退回一次性命令
        const bool inFrame = (mCurrentRenderWindow != nullptr);
        VkCommandBuffer cmdBuf = inFrame ? mVkCommandBuffers[mCurrentFrame] : beginSingleTimeCommands();

        auto levelBarrier = [cmdBuf, pb](uint32_t level, VkImageLayout oldLayout, VkImageLayout newLayout,
            VkAccessFlags srcAccess, VkAccessFlags dstAccess, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage)
        {
            VkImageMemoryBarrier barrier {};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.oldLayout = oldLayout;
            barrier.newLayout = newLayout;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = pb->VkTex;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = level;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = pb->VkLayers;
            barrier.srcAccessMask = srcAccess;
            barrier.dstAccessMask = dstAccess;
            vkCmdPipelineBarrier(cmdBuf, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        };

        // 整张图先转成 TRANSFER_DST，然后逐级：上一级转 TRANSFER_SRC，blit 到下一级
        insertImageBarrier(cmdBuf, pb->VkTex, pb->VkCurrentLayout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        for (uint32_t level = 1; level < pb->VkMipLevels; ++level)
        {
            levelBarrier(level - 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

            VkImageBlit blit {};
            blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.srcSubresource.mipLevel = level - 1;
            blit.srcSubresource.baseArrayLayer = 0;
            blit.srcSubresource.layerCount = pb->VkLayers;
            blit.srcOffsets[1] = { (int32_t)TextureSubresource::getMipSize(desc.width, level - 1),
                (int32_t)TextureSubresource::getMipSize(desc.height, level - 1), 1 };
            blit.dstSubresource = blit.srcSubresource;
            blit.dstSubresource.mipLevel = level;
            blit.dstOffsets[1] = { (int32_t)TextureSubresource::getMipSize(desc.width, level),
                (int32_t)TextureSubresource::getMipSize(desc.height, level), 1 };
            vkCmdBlitImage(cmdBuf, pb->VkTex, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                pb->VkTex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

            levelBarrier(level - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }

        levelBarrier(pb->VkMipLevels - 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        pb->VkCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        if (!inFrame)
        {
            endSingleTimeCommands(cmdBuf);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::copyTexture(PixelBuffer *src, PixelBuffer *dst,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
        const TextureBox &srcBox, uint32_t dstX, uint32_t dstY, uint32_t dstZ)
    {
        TextureCopyInfo info {};
        TResult checkRet = RHICapabilities::checkCopyTexture(LOG_TAG_VKRENDERER, "copyTexture",
            src, dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ, info);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        if (mRenderPassActive)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "copyTexture : cannot be called inside an active render pass !");
            return T3D_ERR_INVALID_PARAM;
        }

        struct VKImgInfo
        {
            VkImage         image {VK_NULL_HANDLE};
            VkImageLayout   layout {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkImageLayout  *layoutPtr {nullptr};
            uint32_t        width {1};
            uint32_t        height {1};
        };

        auto extractImg = [](PixelBuffer *pb, VKImgInfo &out) -> bool
        {
            if (pb->getType() == RenderResource::Type::kPixelBuffer2D)
            {
                auto *vkPB = static_cast<VKPixelBuffer2D *>(pb->getRHIResource().get());
                const auto &d = static_cast<PixelBuffer2D *>(pb)->getDescriptor();
                out.image = vkPB->VkTex;
                out.layout = vkPB->VkCurrentLayout;
                out.layoutPtr = &vkPB->VkCurrentLayout;
                out.width = d.width;
                out.height = d.height;
                return out.image != VK_NULL_HANDLE;
            }
            if (pb->getType() == RenderResource::Type::kPixelBufferCubemap)
            {
                auto *vkPB = static_cast<VKPixelBufferCubemap *>(pb->getRHIResource().get());
                const auto &d = static_cast<PixelBufferCubemap *>(pb)->getDescriptor();
                out.image = vkPB->VkTex;
                out.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                out.layoutPtr = nullptr;
                out.width = d.width;
                out.height = d.height;
                return out.image != VK_NULL_HANDLE;
            }
            return false;
        };

        VKImgInfo srcImg {}, dstImg {};
        if (!extractImg(src, srcImg) || !extractImg(dst, dstImg))
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "copyTexture : Vulkan backend currently supports 2D / 2DArray / Cubemap textures only !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        const VkFormat vkFmt = VKMapping::get(info.format);
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        if (info.isDepth)
        {
            aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
            if (hasStencilComponent(vkFmt))
            {
                aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
            }
        }

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        insertImageBarrier(cmdBuf, srcImg.image,
            srcImg.layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, aspect);
        insertImageBarrier(cmdBuf, dstImg.image,
            dstImg.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, aspect);

        std::vector<VkImageCopy> regions;
        regions.reserve(info.resolvedSrc.mipCount);
        const bool singleMip = (info.resolvedSrc.mipCount == 1);
        for (uint32_t m = 0; m < info.resolvedSrc.mipCount; ++m)
        {
            const uint32_t srcMip = info.resolvedSrc.mipLevel + m;
            const uint32_t dstMip = info.resolvedDst.mipLevel + m;
            VkImageCopy region {};
            region.srcSubresource.aspectMask = aspect;
            region.srcSubresource.mipLevel = srcMip;
            region.srcSubresource.baseArrayLayer = info.resolvedSrc.firstSlice;
            region.srcSubresource.layerCount = info.resolvedSrc.sliceCount;
            region.srcOffset = { singleMip ? static_cast<int32_t>(info.srcX) : 0,
                                 singleMip ? static_cast<int32_t>(info.srcY) : 0, 0 };
            region.dstSubresource.aspectMask = aspect;
            region.dstSubresource.mipLevel = dstMip;
            region.dstSubresource.baseArrayLayer = info.resolvedDst.firstSlice;
            region.dstSubresource.layerCount = info.resolvedDst.sliceCount;
            region.dstOffset = { singleMip ? static_cast<int32_t>(info.dstX) : 0,
                                 singleMip ? static_cast<int32_t>(info.dstY) : 0, 0 };
            region.extent.width = singleMip ? info.copyWidth : TextureSubresource::getMipSize(srcImg.width, srcMip);
            region.extent.height = singleMip ? info.copyHeight : TextureSubresource::getMipSize(srcImg.height, srcMip);
            region.extent.depth = 1u;
            regions.push_back(region);
        }

        vkCmdCopyImage(cmdBuf,
            srcImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            dstImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            static_cast<uint32_t>(regions.size()), regions.data());

        const VkImageLayout srcFinal = (srcImg.layout == VK_IMAGE_LAYOUT_UNDEFINED)
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : srcImg.layout;
        const VkImageLayout dstFinal = (dstImg.layout == VK_IMAGE_LAYOUT_UNDEFINED)
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : dstImg.layout;

        insertImageBarrier(cmdBuf, srcImg.image,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, srcFinal,
            VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, aspect);
        insertImageBarrier(cmdBuf, dstImg.image,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, dstFinal,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, aspect);

        if (srcImg.layoutPtr != nullptr) { *srcImg.layoutPtr = srcFinal; }
        if (dstImg.layoutPtr != nullptr) { *dstImg.layoutPtr = dstFinal; }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset, size_t size, size_t dstOffset)
    {
        VkBuffer srcBuf = (VkBuffer)src->getRHIResource()->getNativeObject();
        VkBuffer dstBuf = (VkBuffer)dst->getRHIResource()->getNativeObject();

        VkCommandBuffer cmdBuf = beginSingleTimeCommands();
        VkBufferCopy copyRegion {};
        copyRegion.srcOffset = srcOffset;
        copyRegion.dstOffset = dstOffset;
        copyRegion.size = (size == 0) ? src->getBufferSize() : size;
        vkCmdCopyBuffer(cmdBuf, srcBuf, dstBuf, 1, &copyRegion);
        endSingleTimeCommands(cmdBuf);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle VKContext::map(RenderBuffer *src, size_t offset, size_t size)
    {
        T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
    }

    //--------------------------------------------------------------------------

    ReadbackHandle VKContext::map(RenderBuffer *src, const ReadbackRegion &region)
    {
        T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
    }

    //--------------------------------------------------------------------------

    TResult VKContext::unmap(ReadbackHandle handle, Buffer &dst)
    {
        T3D_RHI_UNSUPPORTED(supportsReadback);
    }

    //--------------------------------------------------------------------------

    TResult VKContext::writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer, size_t dstOffset)
    {
        TResult ret = mCapabilities.checkWriteBuffer(LOG_TAG_VKRENDERER, "writeBuffer",
            renderBuffer, buffer, discardWholeBuffer, dstOffset, /*requireDynamicUsage=*/false);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        do
        {
            VkBuffer vkBuf = (VkBuffer)renderBuffer->getRHIResource()->getNativeObject();
            (void)vkBuf;
            // Find the device memory associated with this buffer
            VkDeviceMemory memory = VK_NULL_HANDLE;

            auto rhiRes = renderBuffer->getRHIResource();
            if (auto *vb = dynamic_cast<VKVertexBuffer *>(rhiRes.get()))
                memory = vb->VkBufMemory;
            else if (auto *ib = dynamic_cast<VKIndexBuffer *>(rhiRes.get()))
                memory = ib->VkBufMemory;
            else if (auto *cb = dynamic_cast<VKConstantBuffer *>(rhiRes.get()))
                memory = cb->VkBufMemory;

            if (memory == VK_NULL_HANDLE)
            {
                ret = T3D_ERR_VK_MAP_MEMORY;
                break;
            }

            void *data = nullptr;
            VkResult vkResult = vkMapMemory(mVkDevice, memory, (VkDeviceSize)dstOffset, (VkDeviceSize)buffer.DataSize, 0, &data);
            if (vkResult != VK_SUCCESS)
            {
                ret = T3D_ERR_VK_MAP_MEMORY;
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Failed to map buffer memory ! VK ERROR [%d]", vkResult);
                break;
            }

            memcpy(data, buffer.Data, buffer.DataSize);
            vkUnmapMemory(mVkDevice, memory);
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
        const TextureBox &box, const void *data, uint32_t rowPitch, uint32_t depthPitch)
    {
        TextureUpdateInfo info;
        TResult ret = mCapabilities.checkUpdateTexture(LOG_TAG_VKRENDERER, "updateTexture",
            buffer, mipLevel, arraySlice, box, data, rowPitch, depthPitch, info);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        if (mRenderPassActive)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "updateTexture : cannot copy buffer to image inside an active render pass !");
            return T3D_ERR_INVALID_PARAM;
        }

        VkImage image = VK_NULL_HANDLE;
        VkImageLayout *layout = nullptr;
        uint32_t actualLayers = 1;

        const RHIResourcePtr &rhiRes = buffer->getRHIResource();
        switch (rhiRes->getResourceType())
        {
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                VKPixelBuffer2D *pb = static_cast<VKPixelBuffer2D *>(rhiRes.get());
                image = pb->VkTex;
                layout = &pb->VkCurrentLayout;
                actualLayers = pb->VkLayers;
            }
            break;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            {
                VKPixelBufferCubemap *pb = static_cast<VKPixelBufferCubemap *>(rhiRes.get());
                image = pb->VkTex;
                layout = &pb->VkCurrentLayout;
                actualLayers = PixelBufferCubemap::FACE_COUNT;
            }
            break;
        default:
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "updateTexture : 1D and 3D textures are not implemented on Vulkan !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        if (image == VK_NULL_HANDLE || layout == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "updateTexture : underlying VkImage is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (arraySlice >= actualLayers)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "updateTexture : arraySlice [%u] exceeds VkLayers [%u] !",
                arraySlice, actualLayers);
            return T3D_ERR_OUT_OF_BOUND;
        }

        Buffer packed;
        RHICapabilities::packTextureUpdateData(info, data, packed);
        if (PixelFormatUtil::isPacked24Bit(info.format))
        {
            Buffer expanded;
            const uint32_t dstRowPitch = info.copyWidth * 4u;
            const uint32_t dstSlicePitch = dstRowPitch * info.copyHeight;
            expanded.DataSize = static_cast<size_t>(dstSlicePitch) * info.copyDepth;
            expanded.Data = T3D_POD_NEW_ARRAY(uint8_t, expanded.DataSize);
            PixelFormatUtil::expandPacked24Bit(packed.Data, info.tightRowPitch,
                info.copyWidth, info.copyHeight, info.copyDepth,
                expanded.Data, dstRowPitch, dstSlicePitch);
            packed.release();
            packed = expanded;
        }

        VkBuffer stagingBuffer = VK_NULL_HANDLE;
        VkDeviceMemory stagingBufferMemory = VK_NULL_HANDLE;
        ret = createVkBuffer(static_cast<VkDeviceSize>(packed.DataSize),
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            stagingBuffer, stagingBufferMemory);
        if (T3D_FAILED(ret))
        {
            packed.release();
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "updateTexture : failed to create staging buffer !");
            return ret;
        }

        void *mapped = nullptr;
        VkResult vkResult = vkMapMemory(mVkDevice, stagingBufferMemory, 0,
            static_cast<VkDeviceSize>(packed.DataSize), 0, &mapped);
        if (vkResult != VK_SUCCESS)
        {
            packed.release();
            vkDestroyBuffer(mVkDevice, stagingBuffer, nullptr);
            vkFreeMemory(mVkDevice, stagingBufferMemory, nullptr);
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "updateTexture : vkMapMemory failed [%d] !", vkResult);
            return T3D_ERR_VK_MAP_MEMORY;
        }
        memcpy(mapped, packed.Data, packed.DataSize);
        vkUnmapMemory(mVkDevice, stagingBufferMemory);
        packed.release();

        VkCommandBuffer cmdBuf = beginSingleTimeCommands();
        const VkImageLayout previous = *layout;

        insertImageBarrier(cmdBuf, image, previous, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        VkBufferImageCopy region {};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = mipLevel;
        region.imageSubresource.baseArrayLayer = arraySlice;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = {
            static_cast<int32_t>(info.offsetX),
            static_cast<int32_t>(info.offsetY),
            static_cast<int32_t>(info.offsetZ)
        };
        region.imageExtent = { info.copyWidth, info.copyHeight, info.copyDepth };

        vkCmdCopyBufferToImage(cmdBuf, stagingBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        const VkImageLayout restored = (previous == VK_IMAGE_LAYOUT_UNDEFINED
            || previous == VK_IMAGE_LAYOUT_PREINITIALIZED)
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : previous;
        insertImageBarrier(cmdBuf, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, restored,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);

        endSingleTimeCommands(cmdBuf);
        *layout = restored;

        vkDestroyBuffer(mVkDevice, stagingBuffer, nullptr);
        vkFreeMemory(mVkDevice, stagingBufferMemory, nullptr);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    // Helper functions
    //--------------------------------------------------------------------------

    uint32_t VKContext::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const
    {
        VkPhysicalDeviceMemoryProperties memProperties;
        vkGetPhysicalDeviceMemoryProperties(mVkPhysicalDevice, &memProperties);

        for (uint32_t i = 0; i < memProperties.memoryTypeCount; ++i)
        {
            if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties)
            {
                return i;
            }
        }

        return UINT32_MAX;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::createVkBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer &buffer, VkDeviceMemory &bufferMemory)
    {
        VkBufferCreateInfo bufferInfo {};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = size;
        bufferInfo.usage = usage;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VkResult vkResult = vkCreateBuffer(mVkDevice, &bufferInfo, nullptr, &buffer);
        if (vkResult != VK_SUCCESS)
        {
            return T3D_ERR_VK_CREATE_BUFFER;
        }

        VkMemoryRequirements memRequirements;
        vkGetBufferMemoryRequirements(mVkDevice, buffer, &memRequirements);

        VkMemoryAllocateInfo allocInfo {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        allocInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, properties);

        vkResult = vkAllocateMemory(mVkDevice, &allocInfo, nullptr, &bufferMemory);
        if (vkResult != VK_SUCCESS)
        {
            vkDestroyBuffer(mVkDevice, buffer, nullptr);
            buffer = VK_NULL_HANDLE;
            return T3D_ERR_VK_ALLOCATE_MEMORY;
        }

        vkBindBufferMemory(mVkDevice, buffer, bufferMemory, 0);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::createVkImage(uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage &image, VkDeviceMemory &imageMemory,
        uint32_t mipLevels, uint32_t arrayLayers, VkImageCreateFlags flags)
    {
        VkImageCreateInfo imageInfo {};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.flags = flags;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent.width = width;
        imageInfo.extent.height = height;
        imageInfo.extent.depth = 1;
        imageInfo.mipLevels = mipLevels;
        imageInfo.arrayLayers = arrayLayers;
        imageInfo.format = format;
        imageInfo.tiling = tiling;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = usage;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VkResult vkResult = vkCreateImage(mVkDevice, &imageInfo, nullptr, &image);
        if (vkResult != VK_SUCCESS)
        {
            return T3D_ERR_VK_CREATE_IMAGE;
        }

        VkMemoryRequirements memRequirements;
        vkGetImageMemoryRequirements(mVkDevice, image, &memRequirements);

        VkMemoryAllocateInfo allocInfo {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        allocInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, properties);

        vkResult = vkAllocateMemory(mVkDevice, &allocInfo, nullptr, &imageMemory);
        if (vkResult != VK_SUCCESS)
        {
            vkDestroyImage(mVkDevice, image, nullptr);
            image = VK_NULL_HANDLE;
            return T3D_ERR_VK_ALLOCATE_MEMORY;
        }

        vkBindImageMemory(mVkDevice, image, imageMemory, 0);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    VkImageView VKContext::createVkImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags,
        VkImageViewType viewType, uint32_t baseMip, uint32_t mipCount, uint32_t baseLayer, uint32_t layerCount)
    {
        VkImageViewCreateInfo viewInfo {};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image;
        viewInfo.viewType = viewType;
        viewInfo.format = format;
        viewInfo.subresourceRange.aspectMask = aspectFlags;
        viewInfo.subresourceRange.baseMipLevel = baseMip;
        viewInfo.subresourceRange.levelCount = mipCount;
        viewInfo.subresourceRange.baseArrayLayer = baseLayer;
        viewInfo.subresourceRange.layerCount = layerCount;

        VkImageView imageView = VK_NULL_HANDLE;
        vkCreateImageView(mVkDevice, &viewInfo, nullptr, &imageView);
        return imageView;
    }

    //--------------------------------------------------------------------------

    VkCommandBuffer VKContext::beginSingleTimeCommands()
    {
        VkCommandBufferAllocateInfo allocInfo {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandPool = mVkCommandPool;
        allocInfo.commandBufferCount = 1;

        VkCommandBuffer commandBuffer;
        vkAllocateCommandBuffers(mVkDevice, &allocInfo, &commandBuffer);

        VkCommandBufferBeginInfo beginInfo {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        vkBeginCommandBuffer(commandBuffer, &beginInfo);
        return commandBuffer;
    }

    //--------------------------------------------------------------------------

    void VKContext::endSingleTimeCommands(VkCommandBuffer commandBuffer)
    {
        vkEndCommandBuffer(commandBuffer);

        VkSubmitInfo submitInfo {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;

        const VkResult submitRes = vkQueueSubmit(mVkGraphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
        if (!handleVkResult(submitRes, "vkQueueSubmit(SingleTime)"))
        {
            const VkResult waitRes = vkQueueWaitIdle(mVkGraphicsQueue);
            handleVkResult(waitRes, "vkQueueWaitIdle(SingleTime)");
        }

        vkFreeCommandBuffers(mVkDevice, mVkCommandPool, 1, &commandBuffer);
    }

    //--------------------------------------------------------------------------

    void VKContext::transitionImageLayout(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout)
    {
        VkCommandBuffer commandBuffer = beginSingleTimeCommands();

        VkImageMemoryBarrier barrier {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;

        VkPipelineStageFlags sourceStage;
        VkPipelineStageFlags destinationStage;

        if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
        {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        }
        else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        {
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        }
        else
        {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = 0;
            sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        }

        vkCmdPipelineBarrier(commandBuffer, sourceStage, destinationStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        endSingleTimeCommands(commandBuffer);
    }

    //--------------------------------------------------------------------------

    bool VKContext::isDepthFormat(VkFormat format) const
    {
        return format == VK_FORMAT_D16_UNORM
            || format == VK_FORMAT_D32_SFLOAT
            || format == VK_FORMAT_D16_UNORM_S8_UINT
            || format == VK_FORMAT_D24_UNORM_S8_UINT
            || format == VK_FORMAT_D32_SFLOAT_S8_UINT;
    }

    //--------------------------------------------------------------------------

    bool VKContext::hasStencilComponent(VkFormat format) const
    {
        return format == VK_FORMAT_D16_UNORM_S8_UINT
            || format == VK_FORMAT_D24_UNORM_S8_UINT
            || format == VK_FORMAT_D32_SFLOAT_S8_UINT;
    }

    //--------------------------------------------------------------------------

    void VKContext::loadDebugUtils()
    {
        if (!mDebugUtilsEnabled || mVkInstance == VK_NULL_HANDLE)
        {
            return;
        }

        mVkCmdBeginDebugUtilsLabel = reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(
            vkGetInstanceProcAddr(mVkInstance, "vkCmdBeginDebugUtilsLabelEXT"));
        mVkCmdEndDebugUtilsLabel = reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(
            vkGetInstanceProcAddr(mVkInstance, "vkCmdEndDebugUtilsLabelEXT"));
        mVkCmdInsertDebugUtilsLabel = reinterpret_cast<PFN_vkCmdInsertDebugUtilsLabelEXT>(
            vkGetInstanceProcAddr(mVkInstance, "vkCmdInsertDebugUtilsLabelEXT"));
        mVkSetDebugUtilsObjectName = reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(
            vkGetInstanceProcAddr(mVkInstance, "vkSetDebugUtilsObjectNameEXT"));

        if (mVkCmdBeginDebugUtilsLabel == nullptr || mVkCmdEndDebugUtilsLabel == nullptr
            || mVkCmdInsertDebugUtilsLabel == nullptr)
        {
            mVkCmdBeginDebugUtilsLabel = nullptr;
            mVkCmdEndDebugUtilsLabel = nullptr;
            mVkCmdInsertDebugUtilsLabel = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    TResult VKContext::beginDebugGroup(const String &name)
    {
        if (mVkCmdBeginDebugUtilsLabel == nullptr || !mFrameRecording)
        {
            return T3D_OK;
        }

        VkDebugUtilsLabelEXT label {};
        label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
        label.pLabelName = name.c_str();
        mVkCmdBeginDebugUtilsLabel(mVkCommandBuffers[mCurrentFrame], &label);
        mDebugGroupDepth++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::endDebugGroup()
    {
        if (mVkCmdEndDebugUtilsLabel == nullptr || !mFrameRecording)
        {
            return T3D_OK;
        }

        if (mDebugGroupDepth == 0)
        {
            T3D_LOG_WARNING(LOG_TAG_VKRENDERER, "endDebugGroup without matching beginDebugGroup !");
            return T3D_OK;
        }

        mVkCmdEndDebugUtilsLabel(mVkCommandBuffers[mCurrentFrame]);
        mDebugGroupDepth--;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setDebugMarker(const String &name)
    {
        if (mVkCmdInsertDebugUtilsLabel == nullptr || !mFrameRecording)
        {
            return T3D_OK;
        }

        VkDebugUtilsLabelEXT label {};
        label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
        label.pLabelName = name.c_str();
        mVkCmdInsertDebugUtilsLabel(mVkCommandBuffers[mCurrentFrame], &label);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void VKContext::setVkObjectName(VkObjectType type, uint64_t handle, const String &name)
    {
        if (mVkSetDebugUtilsObjectName == nullptr || handle == 0)
        {
            return;
        }

        VkDebugUtilsObjectNameInfoEXT info {};
        info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
        info.objectType = type;
        info.objectHandle = handle;
        info.pObjectName = name.c_str();
        mVkSetDebugUtilsObjectName(mVkDevice, &info);
    }

    //--------------------------------------------------------------------------

    TResult VKContext::setDebugName(RenderResource *resource)
    {
        if (resource == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RHIResourcePtr rhiResource = resource->getRHIResource();
        const String &name = resource->getDebugName();
        if (mVkSetDebugUtilsObjectName == nullptr || rhiResource == nullptr || name.empty())
        {
            return T3D_OK;
        }

        auto toHandle = [](auto vkHandle) { return (uint64_t)(vkHandle); };

        switch (rhiResource->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
            {
                VKVertexBuffer *buffer = static_cast<VKVertexBuffer *>(rhiResource.get());
                setVkObjectName(VK_OBJECT_TYPE_BUFFER, toHandle(buffer->VkBuf), name);
                setVkObjectName(VK_OBJECT_TYPE_DEVICE_MEMORY, toHandle(buffer->VkBufMemory), name + " Memory");
            }
            break;
        case RHIResource::ResourceType::kIndexBuffer:
            {
                VKIndexBuffer *buffer = static_cast<VKIndexBuffer *>(rhiResource.get());
                setVkObjectName(VK_OBJECT_TYPE_BUFFER, toHandle(buffer->VkBuf), name);
                setVkObjectName(VK_OBJECT_TYPE_DEVICE_MEMORY, toHandle(buffer->VkBufMemory), name + " Memory");
            }
            break;
        case RHIResource::ResourceType::kConstantBuffer:
            {
                VKConstantBuffer *buffer = static_cast<VKConstantBuffer *>(rhiResource.get());
                setVkObjectName(VK_OBJECT_TYPE_BUFFER, toHandle(buffer->VkBuf), name);
                setVkObjectName(VK_OBJECT_TYPE_DEVICE_MEMORY, toHandle(buffer->VkBufMemory), name + " Memory");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer1D:
            {
                VKPixelBuffer1D *buffer = static_cast<VKPixelBuffer1D *>(rhiResource.get());
                setVkObjectName(VK_OBJECT_TYPE_IMAGE, toHandle(buffer->VkTex), name);
                setVkObjectName(VK_OBJECT_TYPE_IMAGE_VIEW, toHandle(buffer->VkTexView), name + " SRV");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                VKPixelBuffer2D *buffer = static_cast<VKPixelBuffer2D *>(rhiResource.get());
                setVkObjectName(VK_OBJECT_TYPE_IMAGE, toHandle(buffer->VkTex), name);
                setVkObjectName(VK_OBJECT_TYPE_IMAGE_VIEW, toHandle(buffer->VkTexView), name + " SRV");
                setVkObjectName(VK_OBJECT_TYPE_IMAGE_VIEW, toHandle(buffer->VkRTView), name + " RTV");
                setVkObjectName(VK_OBJECT_TYPE_IMAGE_VIEW, toHandle(buffer->VkDSView), name + " DSV");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer3D:
            {
                VKPixelBuffer3D *buffer = static_cast<VKPixelBuffer3D *>(rhiResource.get());
                setVkObjectName(VK_OBJECT_TYPE_IMAGE, toHandle(buffer->VkTex), name);
                setVkObjectName(VK_OBJECT_TYPE_IMAGE_VIEW, toHandle(buffer->VkTexView), name + " SRV");
            }
            break;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            {
                VKPixelBufferCubemap *buffer = static_cast<VKPixelBufferCubemap *>(rhiResource.get());
                setVkObjectName(VK_OBJECT_TYPE_IMAGE, toHandle(buffer->VkTex), name);
                setVkObjectName(VK_OBJECT_TYPE_IMAGE_VIEW, toHandle(buffer->VkTexView), name + " SRV");
            }
            break;
        case RHIResource::ResourceType::kQuery:
            setVkObjectName(VK_OBJECT_TYPE_QUERY_POOL,
                toHandle(static_cast<VKQuery *>(rhiResource.get())->VkPool), name);
            break;
        default:
            break;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIQueryPtr VKContext::createQuery(QueryType type)
    {
        if (!mCapabilities.checkQueryType(LOG_TAG_VKRENDERER, type))
        {
            return nullptr;
        }

        VKQueryPtr query = VKQuery::create(type);

        VkQueryPoolCreateInfo poolInfo {};
        poolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        poolInfo.queryCount = MAX_FRAMES_IN_FLIGHT;

        switch (type)
        {
        case QueryType::kOcclusion:
        case QueryType::kBinaryOcclusion:
            poolInfo.queryType = VK_QUERY_TYPE_OCCLUSION;
            query->ValueCount = 1;
            break;
        case QueryType::kTimestamp:
            poolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
            query->ValueCount = 1;
            break;
        case QueryType::kPipelineStatistics:
            // 几何 / 细分着色器特性没开，对应计数器不能打开；结果按位从低到高排列
            poolInfo.queryType = VK_QUERY_TYPE_PIPELINE_STATISTICS;
            poolInfo.pipelineStatistics = VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_VERTICES_BIT
                | VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_PRIMITIVES_BIT
                | VK_QUERY_PIPELINE_STATISTIC_VERTEX_SHADER_INVOCATIONS_BIT
                | VK_QUERY_PIPELINE_STATISTIC_CLIPPING_INVOCATIONS_BIT
                | VK_QUERY_PIPELINE_STATISTIC_CLIPPING_PRIMITIVES_BIT
                | VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT
                | VK_QUERY_PIPELINE_STATISTIC_COMPUTE_SHADER_INVOCATIONS_BIT;
            query->ValueCount = 7;
            break;
        }

        VkResult vkResult = vkCreateQueryPool(mVkDevice, &poolInfo, nullptr, &query->VkPool);
        if (vkResult != VK_SUCCESS)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Create query pool failed ! VK ERROR [%d]", vkResult);
            return nullptr;
        }

        // 查询槽在第一次使用前必须 reset，而且只能在 render pass 之外录制。帧内 pass 外直接录进
        // 当前命令缓冲（它先于本帧任何使用执行），否则单独提交一次并等待完成
        if (mFrameRecording && !mRenderPassActive)
        {
            vkCmdResetQueryPool(mVkCommandBuffers[mCurrentFrame], query->VkPool, 0, MAX_FRAMES_IN_FLIGHT);
        }
        else
        {
            VkCommandBuffer cmdBuf = beginSingleTimeCommands();
            vkCmdResetQueryPool(cmdBuf, query->VkPool, 0, MAX_FRAMES_IN_FLIGHT);
            endSingleTimeCommands(cmdBuf);
        }

        return query;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::beginQuery(RHIQuery *query)
    {
        if (query == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "beginQuery with null query !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mFrameRecording)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "beginQuery must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        VKQuery *vkQuery = static_cast<VKQuery *>(query);
        if (vkQuery->LastBeginFrame == mFrameCounter || vkQuery->LastEndFrame == mFrameCounter)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "%s query can only be issued once per frame on Vulkan !",
                getQueryTypeName(query->getQueryType()));
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = query->getQueryType();
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mActiveOcclusionQuery != nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER,
                    "beginQuery : nested occlusion query is not allowed while another %s query is active !",
                    getQueryTypeName(mActiveOcclusionQuery->getQueryType()));
                return T3D_ERR_INVALID_PARAM;
            }
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            if (mActivePipelineStatsQuery != nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER,
                    "beginQuery : nested PipelineStatistics query is not allowed !");
                return T3D_ERR_INVALID_PARAM;
            }
        }

        if (!query->markBegin(LOG_TAG_VKRENDERER))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        VkQueryControlFlags flags = 0;
        if (type == QueryType::kOcclusion && mOcclusionPreciseEnabled)
        {
            flags |= VK_QUERY_CONTROL_PRECISE_BIT;
        }

        vkCmdBeginQuery(mVkCommandBuffers[mCurrentFrame], vkQuery->VkPool, mCurrentFrame, flags);
        vkQuery->LastBeginFrame = mFrameCounter;
        vkQuery->BeganInRenderPass = mRenderPassActive;
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            mActiveOcclusionQuery = vkQuery;
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            mActivePipelineStatsQuery = vkQuery;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult VKContext::endQuery(RHIQuery *query)
    {
        if (query == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "endQuery with null query !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mFrameRecording)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "endQuery must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        VKQuery *vkQuery = static_cast<VKQuery *>(query);
        const QueryType type = query->getQueryType();
        const bool isTimestamp = (type == QueryType::kTimestamp);

        if (isTimestamp && vkQuery->LastEndFrame == mFrameCounter)
        {
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "Timestamp query can only be issued once per frame on Vulkan !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mActiveOcclusionQuery.get() != query)
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER,
                    "endQuery : %s query does not match currently active occlusion query !",
                    getQueryTypeName(type));
                return T3D_ERR_INVALID_PARAM;
            }
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            if (mActivePipelineStatsQuery.get() != query)
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER,
                    "endQuery : PipelineStatistics query does not match currently active query !");
                return T3D_ERR_INVALID_PARAM;
            }
        }

        if (!isTimestamp && query->isActive() && vkQuery->LastBeginFrame != mFrameCounter)
        {
            // begin 录在上一帧的命令缓冲里，那一帧已经提交，这里没法再 end，只能作废
            T3D_LOG_ERROR(LOG_TAG_VKRENDERER, "%s query must begin and end in the same frame on Vulkan !",
                getQueryTypeName(type));
            uint32_t discarded = 0;
            query->markEnd(LOG_TAG_VKRENDERER, discarded);
            query->publish(discarded, QueryStatus::kInvalid, QueryResult());
            if (mActiveOcclusionQuery.get() == query)
            {
                mActiveOcclusionQuery = nullptr;
            }
            if (mActivePipelineStatsQuery.get() == query)
            {
                mActivePipelineStatsQuery = nullptr;
            }
            return T3D_ERR_INVALID_PARAM;
        }

        uint32_t serial = 0;
        if (!query->markEnd(LOG_TAG_VKRENDERER, serial))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            mActiveOcclusionQuery = nullptr;
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            mActivePipelineStatsQuery = nullptr;
        }

        VkCommandBuffer cmdBuf = mVkCommandBuffers[mCurrentFrame];
        if (isTimestamp)
        {
            vkCmdWriteTimestamp(cmdBuf, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vkQuery->VkPool, mCurrentFrame);
        }
        else
        {
            if (vkQuery->BeganInRenderPass != mRenderPassActive)
            {
                T3D_LOG_ERROR(LOG_TAG_VKRENDERER,
                    "%s query must begin and end inside the same render pass (or both outside) on Vulkan !",
                    getQueryTypeName(query->getQueryType()));
            }
            vkCmdEndQuery(cmdBuf, vkQuery->VkPool, mCurrentFrame);
        }
        vkQuery->LastEndFrame = mFrameCounter;

        PendingQuery pending;
        pending.Query = vkQuery;
        pending.Serial = serial;
        mFrameQueries[mCurrentFrame].push_back(pending);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void VKContext::resolveFrameQueries(uint32_t frameSlot, VkCommandBuffer cmdBuf)
    {
        std::vector<PendingQuery> &pendings = mFrameQueries[frameSlot];

        for (PendingQuery &pending : pendings)
        {
            VKQuery *query = pending.Query.get();
            if (query == nullptr || query->VkPool == VK_NULL_HANDLE)
            {
                continue;
            }

            if (pending.Discard)
            {
                // 跨帧未闭合而被作废的查询已在 endRender 发布 kInvalid，此处仅复位槽位
                vkCmdResetQueryPool(cmdBuf, query->VkPool, frameSlot, 1);
                continue;
            }

            uint64_t values[8] = {0};
            VkResult vkResult = vkGetQueryPoolResults(mVkDevice, query->VkPool, frameSlot, 1,
                sizeof(values), values, sizeof(values), VK_QUERY_RESULT_64_BIT);

            QueryResult result;
            result.type = query->getQueryType();
            QueryStatus status = QueryStatus::kReady;

            if (vkResult != VK_SUCCESS)
            {
                // fence 已经等过，理论上不会还没好；设备丢失之类的情况按无效处理
                status = QueryStatus::kInvalid;
            }
            else
            {
                switch (result.type)
                {
                case QueryType::kOcclusion:
                    result.samplesPassed = values[0];
                    break;
                case QueryType::kBinaryOcclusion:
                    result.samplesPassed = (values[0] != 0) ? 1 : 0;
                    break;
                case QueryType::kTimestamp:
                    result.timestamp = static_cast<uint64_t>(
                        static_cast<double>(values[0] & mTimestampMask) * mTimestampPeriod);
                    break;
                case QueryType::kPipelineStatistics:
                    result.pipelineStatistics.inputVertices = values[0];
                    result.pipelineStatistics.inputPrimitives = values[1];
                    result.pipelineStatistics.vertexShaderInvocations = values[2];
                    result.pipelineStatistics.clippingInvocations = values[3];
                    result.pipelineStatistics.clippingPrimitives = values[4];
                    result.pipelineStatistics.pixelShaderInvocations = values[5];
                    result.pipelineStatistics.computeShaderInvocations = values[6];
                    break;
                }
            }

            query->publish(pending.Serial, status, result);

            // 本帧会在这个槽上重新发起，reset 必须录在 render pass 之外、使用之前
            vkCmdResetQueryPool(cmdBuf, query->VkPool, frameSlot, 1);
        }

        pendings.clear();
    }
}
