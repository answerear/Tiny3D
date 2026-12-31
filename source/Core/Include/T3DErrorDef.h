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

#ifndef __T3D_ERROR_DEF_H__
#define __T3D_ERROR_DEF_H__


#include "T3DPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief Core 模块的 TResult 错误码
     * \remarks 显式赋值以编译定义 T3D_ERR_CORE 为基址。CMake 将其定义为 0x00004000。
     *          显式起点为 +0x0000、+0x0020、+0x0060、+0x0080、+0x00A0、+0x00E0、
     *          +0x0100、+0x0200、+0x0400，同组后续枚举值依次加 1。
     */
    enum CoreErrorCode : TResult
    {
        /// 值为 T3D_ERR_CORE + 0x0000 的 CoreErrorCode 项
        T3D_ERR_CFG_FILE_PARSING_XML    = T3D_ERR_CORE + 0x0000,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_CFG_FILE_XML_FORMAT,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_CFG_FILE_BUILDING_XML,

        /**
         * \brief 动态库插件打开失败
         * \remarks Dylib::onLoad 在 SharedLibrary::open 失败时返回。值为 T3D_ERR_CORE + 0x0020。
         */
        T3D_ERR_PLG_LOAD_FAILED         = T3D_ERR_CORE + 0x0020,
        /**
         * \brief 要卸载的插件动态库不在已加载表中
         * \remarks Agent::unloadPlugin 在 mDylibs 找不到该名称时返回。
         */
        T3D_ERR_PLG_NOT_EXISTS,
        /**
         * \brief 同名插件已经登记
         * \remarks Agent::installPlugin 在 mPlugins.emplace 因重名失败时返回。
         */
        T3D_ERR_PLG_DUPLICATED,
        /**
         * \brief 按插件加载到的资源不是动态库
         * \remarks Agent::loadPluginFromPath 在资源类型不是 Resource::Type::kDylib 时返回。
         */
        T3D_ERR_PLG_NOT_DYLIB,
        /**
         * \brief 插件动态库缺少启动或停止符号
         * \remarks Agent::loadPluginFromPath 取不到 dllStartPlugin，
         *          或 Agent::unloadPlugin 取不到 dllStopPlugin 时返回。
         */
        T3D_ERR_PLG_NO_FUNCTION,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_PLG_NO_PATH,
        /**
         * \brief 设置里指定的渲染器尚未登记
         * \remarks Agent::initRenderer 按 renderSettings.renderer 调用 getRHIRenderer，
         *          结果为空时返回。
         */
        T3D_ERR_PLG_NOT_LOADED,

        /**
         * \brief 找不到匹配的图像编解码器
         * \remarks ImageCodec::decode(数据)、flip、mirror、fill、copy 以及两个 convert
         *          在 getImageCodec 返回空时返回。值为 T3D_ERR_CORE + 0x0060。
         */
        T3D_ERR_IMG_NOT_FOUND           = T3D_ERR_CORE + 0x0060,

        /// 值为 T3D_ERR_CORE + 0x0080 的 CoreErrorCode 项
        T3D_ERR_SETTINGS_NOT_FOUND      = T3D_ERR_CORE + 0x0080,

        /**
         * \brief 加载或创建资源失败
         * \remarks 例如 ResourceManager 读入后对象为空、Mesh 找不到子网格材质、
         *          ForwardRenderPipeline 创建天空盒顶点缓冲或顶点声明得到空指针。
         *          值为 T3D_ERR_CORE + 0x00A0。
         */
        T3D_ERR_RES_LOAD_FAILED         = T3D_ERR_CORE + 0x00A0,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_INVALID_TYPE,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_INVALID_FILETYPE,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_INVALID_VERSION,
        /**
         * \brief 资源对象无效
         * \remarks ResourceManager::unload 在 res 为空时返回。
         *          SkinnedGeometry::populateAllChildren 在 SkinnedMesh、Skeleton、
         *          根骨骼模板、克隆结果或宿主 TransformNode 为空时返回。
         */
        T3D_ERR_RES_INVALID_OBJECT,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_INVALID_CONTENT,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_INVALID_PROPERTY,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_CLONE,
        /**
         * \brief 着色器变体不可用
         * \remarks Pass::compile 与 Pass::reflect 在 getActiveVariant 为空时返回。
         *          Pass::addShaderVariant 在 stage 没有对应的 ShaderVariantSets 时返回。
         *          Mesh 在材质没有 Technique，或取不到用于顶点声明的顶点着色器变体时返回。
         */
        T3D_ERR_RES_INVALID_SHADER,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_DUPLICATED,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_CREATE_TECHNIQUE,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_CREATE_SHADER,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RES_CREATE_PASS,

        /// 值为 T3D_ERR_CORE + 0x00E0 的 CoreErrorCode 项
        T3D_ERR_HW_BUFFER_WRITE         = T3D_ERR_CORE + 0x00E0,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_HW_BUFFER_READ,

        /// 值为 T3D_ERR_CORE + 0x0100 的 CoreErrorCode 项
        T3D_ERR_GPU_DUPLICATED_STAGE    = T3D_ERR_CORE + 0x0100,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_GPU_NONEXISTENT,

        /**
         * \brief 这次读取应改用同步接口
         * \remarks RenderBuffer::readData(offset, size, callback) 在 Usage 为 kStatic，
         *          或 MemoryType 为 kRAM 时返回，并提示改用把数据写入 dst 的 readData。
         *          值为 T3D_ERR_CORE + 0x0200。
         */
        T3D_ERR_RENDER_BUFFER_READ_SYNC = T3D_ERR_CORE + 0x0200,
        /// 值为前一项加 1 的 CoreErrorCode 项
        T3D_ERR_RENDER_BUFFER_CPY_READ,
        /**
         * \brief 渲染窗口的原生窗口已经创建
         * \remarks RenderWindow::init 在 mWindow 已非空时返回。
         */
        T3D_ERR_RENDER_WINDOW_ALREADY,
        /**
         * \brief 默认渲染窗口创建失败
         * \remarks Agent::createDefaultRenderWindow 在 RenderWindow::create 或
         *          NullRenderWindow::create 返回空时返回。
         */
        T3D_ERR_RENDER_CREATE_WINDOW,
        /**
         * \brief 阴影贴图创建失败
         * \remarks ForwardRenderPipeline::init 在 createRenderTexture 返回空时返回。
         */
        T3D_ERR_RENDER_CRATE_SHADOWMAP,
        /**
         * \brief GPU 设备丢失或图形上下文失效
         * \remarks D3D11（DXGI_ERROR_DEVICE_REMOVED / DEVICE_RESET / DEVICE_HUNG）、
         *          Vulkan（VK_ERROR_DEVICE_LOST）、GL4（glGetGraphicsResetStatus）、
         *          GLES3（EGL_CONTEXT_LOST）或 Metal（MTLCommandBufferStatusError）检测到设备失效时返回。
         */
        T3D_ERR_RENDER_DEVICE_LOST,

        /// 值为 T3D_ERR_CORE + 0x0400 的 CoreErrorCode 项
        T3D_ERR_SERIALIZE_OBJECT        = T3D_ERR_CORE + 0x0400,
        /**
         * \brief 反序列化读入完成但对象无效
         * \remarks JsonSerializer::deserialize 与 BinSerializer::deserialize 在
         *          RttrArchive::read 成功后，RTTRVariant::is_valid() 为 false 时返回。
         */
        T3D_ERR_DESERIALIZE_OBJECT,
        /**
         * \brief 序列化流的文件头无法解析
         * \remarks JsonArchiveReader::readHeader 在根节点不是 JSON object 时返回。
         *          BinArchiveIO::readHeader 在读不足 4 字节 magic 时返回。
         */
        T3D_ERR_PARSE_STREAM,
        /**
         * \brief 序列化文件头缺少或不符合 magic
         * \remarks JSON 顶层没有 magic 键时返回。
         *          二进制头 4 字节不是 T3DB 时返回。
         */
        T3D_ERR_MISSING_MAGIC,
        /**
         * \brief 序列化文件头缺少或不符合 version
         * \remarks JSON 顶层没有 version 键时返回。
         *          二进制 version 为 0 或大于 kVersion 时返回。
         */
        T3D_ERR_MISSING_VERSION,
        /**
         * \brief JSON 文件头缺少 object 内容
         * \remarks JsonArchiveReader::readHeader 扫描顶层键时没有遇到 object 键则返回。
         */
        T3D_ERR_MISSING_OBJECT,

        /**
         * \brief 目标 UUID 仍处于待销毁队列，暂不可复用
         * \remarks 编辑器指定身份创建或保 ID 恢复命中待销毁对象时返回。值为 T3D_ERR_CORE + 0x0500。
         */
        T3D_ERR_OBJ_WAITING_DESTROY     = T3D_ERR_CORE + 0x0500,
        /**
         * \brief 局部操作失败后的状态恢复校验未通过（严重错误）
         */
        T3D_ERR_OBJ_RECOVERY_FAILED,
    };
}


#endif    /*__T3D_ERROR_DEF_H__*/
