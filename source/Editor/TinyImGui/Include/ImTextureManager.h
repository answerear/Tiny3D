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


#pragma once


#include "ImPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief ImGui 纹理缓存。按图像路径复用 Texture2D，并用引用计数决定何时卸载
     */
    class TINYIMGUI_API ImTextureManager : public Singleton<ImTextureManager>
    {
    public:
        /**
         * \brief 析构。函数体为空，不卸载缓存
         */
        ~ImTextureManager() override;

        /**
         * \brief 按路径取得 ImTextureID。已缓存则引用计数加一，否则从应用目录加载并写入缓存
         * \param [in] name : 相对应用目录的图像路径，同时作为缓存键与 Texture2D 名称
         * \return 命中或新建成功时返回 ImTextureID。函数不返回错误码；archive 或 image 为空时触发 T3D_ASSERT，此前 texID 仍为 nullptr
         * \remarks DX 后端取 RHI 原生对象，其它后端把 PixelBuffer 转成 ImTextureID。
         *          新建项的引用计数从 1 开始，并同时写入路径缓存与 texID 反查表
         */
        ImTextureID loadTexture(const String &name);

        /**
         * \brief 按 ImTextureID 将引用计数减一，归零时卸载纹理并删掉路径缓存项
         * \param [in] texID : loadTexture 返回的 ImTextureID
         * \return 找到纹理且处理完成返回 IM_OK。反查表或路径缓存中找不到时返回 T3D_ERR_NOT_FOUND
         * \note 引用归零时不从 texID 反查表删除该项
         */
        TResult unloadTexture(ImTextureID texID);

        /**
         * \brief 查询已缓存纹理的像素宽高
         * \param [in] texID : loadTexture 返回的 ImTextureID
         * \return 找到时返回宽高。反查表或路径缓存中找不到时返回 (0, 0)
         */
        ImVec2 getTextureSize(ImTextureID texID);

        /**
         * \brief 卸载并删除全部缓存纹理，然后清空路径缓存与 texID 反查表
         * \remarks 不看引用计数
         */
        void unloadAllTextures();

    protected:
        /**
         * \brief 一条路径缓存：纹理对象及其引用计数
         */
        struct TextureData
        {
            /// 纹理指针为空，引用计数为 0
            TextureData() = default;

            /**
             * \brief 保存纹理指针。引用计数保持 0，由调用方再递增
             * \param [in] tex : 纹理对象，可以为 nullptr
             */
            TextureData(Texture2D *tex)
                : texture(tex)
            {
            }
            
            Texture2DPtr    texture {nullptr};
            uint32_t        refCount {0};
        };
        
        using TextureCache = TUnorderedMap<String, TextureData*>;
        using TextureToNames = TUnorderedMap<ImTextureID, String>;

        /// 以图像路径为键的纹理缓存。值为本类 new 出来的 TextureData
        TextureCache    mTextures {};
        /// texID 到图像路径的反查表。unloadTexture 归零时不删除对应项
        TextureToNames  mTexToNames {};
    };

    #define IM_TEXTURE_MGR      (ImTextureManager::getInstance())

    T3D_EXTERN_SINGLETON(ImTextureManager)
}
