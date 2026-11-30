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

#ifndef __T3D_IMAGE_MANAGER_H__
#define __T3D_IMAGE_MANAGER_H__


#include "Kernel/T3DConstant.h"
#include "Resource/T3DResourceManager.h"


namespace Tiny3D
{
    /**
     * \brief Image 的单例资源管理器
     * \remarks 创建走指定尺寸的 Image::create 并登记缓存。按文件名或 UUID 加载时解码数据流。saveResource 固定返回未实现。
     */
    class T3D_ENGINE_API ImageManager
        : public Singleton<ImageManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 分配一个 ImageManager
         * \return T3D_NEW ImageManager() 的智能指针
         */
        static ImageManagerPtr create();

        /**
         * \brief 按名称创建指定尺寸的 Image，并走资源缓存
         * \param [in] name : 传给 createResource 的资源名称。同名已在缓存中时直接返回缓存对象
         * \param [in] width : 变参中的宽度，交给 Image::create
         * \param [in] height : 变参中的高度，交给 Image::create
         * \param [in] format : 变参中的像素格式，交给 Image::create
         * \return createResource(name, 3, width, height, format) 的结果，静态转换成 ImagePtr。newResource 得到空指针、插入缓存失败或 onCreate 失败时为 nullptr
         */
        ImagePtr createImage(const String &name, uint32_t width, uint32_t height, PixelFormat format);

        /**
         * \brief 按文件名从档案加载 Image
         * \param [in] archive : 传给 ResourceManager::load。读取失败时该调用得到 nullptr
         * \param [in] filename : 缓存键和档案中的文件名
         * \return ResourceManager::load 的结果，静态转换成 ImagePtr。文件名已在缓存中时返回缓存对象。档案读取失败、解码失败、插入缓存失败或 onLoad 失败时为 nullptr
         */
        ImagePtr loadImage(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 从档案加载 Image
         * \param [in] archive : 传给 ResourceManager::load
         * \param [in] uuid : 缓存键，并交给档案按 UUID 读取
         * \return ResourceManager::load 的结果，静态转换成 ImagePtr。该 UUID 已在缓存中时返回缓存对象。读取、解码、插入缓存或 onLoad 失败时为 nullptr
         */
        ImagePtr loadImage(Archive *archive, const UUID &uuid);

        /**
         * \brief 按文件名保存 Image
         * \param [in] archive : 传给 ResourceManager::save。为 nullptr 时该调用返回 T3D_ERR_INVALID_PARAM
         * \param [in] filename : 写入用的文件名。空字符串时 ResourceManager::save 返回 T3D_ERR_INVALID_PARAM
         * \param [in] image : 要保存的对象。为 nullptr 时 ResourceManager::save 返回 T3D_ERR_INVALID_PARAM
         * \return ResourceManager::save 的返回值。参数合法时会调用 saveResource，当前实现返回 T3D_ERR_NOT_IMPLEMENT
         */
        TResult saveImage(Archive *archive, const String &filename, Image *image);

        /**
         * \brief 按 Image 自身的 UUID 保存
         * \param [in] archive : 传给 ResourceManager::save。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] image : 要保存的对象，同时提供 UUID。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return ResourceManager::save 的返回值。参数合法时会调用 saveResource，当前实现返回 T3D_ERR_NOT_IMPLEMENT
         */
        TResult saveImage(Archive *archive, Image *image);

    protected:
        /**
         * \brief 从变参取出宽、高、格式并创建 Image
         * \param [in] name : 传给 Image::create 的资源名称
         * \param [in] argc : 断言必须为 3。断言关闭时仍按 3 个变参继续读取
         * \param [in] args : 依次为 uint32_t 宽度、uint32_t 高度、PixelFormat 格式
         * \return Image::create(name, width, height, format)
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 创建 Image 并用 ImageCodec 从数据流解码
         * \param [in] name : 传给 Image::create 的资源名称
         * \param [in,out] stream : 交给 ImageCodec::decode。读出长度为 0 时解码失败
         * \return 创建或解码失败时返回 nullptr，否则返回该 Image
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 保存 Image 的未实现入口
         * \param [in,out] stream : 未使用
         * \param [in] res : 未使用
         * \return 打警告日志后返回 T3D_ERR_NOT_IMPLEMENT
         */
        TResult saveResource(DataStream &stream, Resource *res) override;
    };

    #define T3D_IMAGE_MGR    (ImageManager::getInstance()) 

    T3D_EXTERN_SINGLETON(ImageManager)
}


#endif    /*__T3D_IMAGE_MANAGER_H__*/
