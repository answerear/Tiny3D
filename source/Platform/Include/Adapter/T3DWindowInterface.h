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

#ifndef __T3D_WINDOW_INTERFACE_H__
#define __T3D_WINDOW_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Window/T3DSysWMInfo.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 系统鼠标光标。窗口实现把它映射到对应的 SDL 系统光标
     */
    enum class SystemCursor : uint8_t
    {
        /// 箭头
        Arrow = 0,
        /// 文本光标
        IBeam,
        /// 手型
        Hand,
        /// 四向移动
        SizeAll,
        /// 西北-东南方向缩放
        SizeNWSE,
        /// 十字
        Crosshair,
        /// 禁止
        No,
        /// 枚举项个数，不是可设置的光标
        Count
    };

    /**
     * \brief 平台窗口：创建、帧缓冲、光标、文本输入与剪贴板
     */
    class IWindow : public Allocator
    {
        T3D_DECLARE_INTERFACE(IWindow);

    public:
        /**
         * \brief 按标题、位置、大小和标志创建窗口
         * \param [in] title : 窗口标题
         * \param [in] x : 窗口位置的横坐标
         * \param [in] y : 窗口位置的纵坐标
         * \param [in] w : 窗口宽度
         * \param [in] h : 窗口高度
         * \param [in] flags : 原样传给底层窗口创建的标志
         * \return 调用成功返回 T3D_OK。视频子系统未初始化或窗口创建失败时返回错误码
         */
        virtual TResult create(const char *title, int32_t x, int32_t y,
            int32_t w, int32_t h, uint32_t flags) = 0;

        /**
         * \brief 用已有原生窗口数据创建窗口
         * \param [in] data : 传给 SDL_CreateWindowFrom 的原生窗口数据
         * \return 调用成功返回 T3D_OK。视频子系统未初始化时返回 T3D_ERR_SYS_NOT_INIT；创建失败时返回 T3D_ERR_INVALID_POINTER
         */
        virtual TResult createFrom(const void *data) = 0;

        /**
         * \brief 销毁窗口，并释放图标表面与锁定表面时分配的帧缓冲副本
         */
        virtual void destroy() = 0;

        /**
         * \brief 填写窗口的系统信息
         * \param [out] info : 成功时写入的 SysWMInfo
         * \return 取得系统信息返回 true，否则返回 false
         */
        virtual bool getSystemInfo(SysWMInfo &info) const = 0;

        /**
         * \brief 底层窗口对象
         * \return 现有实现返回 SDL_Window*。尚未创建时为 nullptr
         */
        virtual void *getNativeObject() const = 0;

        /**
         * \brief 用像素缓冲设置窗口图标。窗口尚未创建时不设置
         * \param [in] pixels : 像素数据
         * \param [in] width : 图标宽度
         * \param [in] height : 图标高度
         * \param [in] depth : 色深
         * \param [in] pitch : 每行字节数
         * \param [in] format : 像素格式
         */
        virtual void setWindowIcon(void *pixels, int32_t width, int32_t height,
            int32_t depth, int32_t pitch, uint32_t format) = 0;

        /**
         * \brief 读取窗口客户区宽高。窗口不存在时把两个输出写为 0
         * \param [out] width : 宽度
         * \param [out] height : 高度
         */
        virtual void getWindowSize(int32_t &width, int32_t &height) const = 0;

        /**
         * \brief 窗口像素格式的色深（每像素位数）
         * \return 色深。窗口不存在时返回 0
         */
        virtual uint32_t getColorDepth() const = 0;

        /**
         * \brief 取得可写的帧缓冲
         * \return 像素指针。窗口不存在时返回 nullptr。表面必须锁定时返回自行分配的副本，否则指向窗口表面的像素
         */
        virtual uint8_t *getFramebuffer() = 0;

        /**
         * \brief 最近一次 getFramebuffer 记下的缓冲字节数
         * \return 字节数。尚未调用 getFramebuffer 时为 0
         */
        virtual size_t getFramebufferSize() const = 0;

        /**
         * \brief 把帧缓冲刷到窗口表面
         * \return 现有实现返回 T3D_OK
         */
        virtual TResult updateWindow() = 0;

        /**
         * \brief 显示或隐藏系统鼠标光标
         * \param [in] visible : 为 true 时显示，为 false 时隐藏
         */
        virtual void setCursorVisible(bool visible) = 0;

        /**
         * \brief 开关相对鼠标模式
         * \param [in] enable : 为 true 时开启，为 false 时关闭
         */
        virtual void setRelativeMouseMode(bool enable) = 0;

        /**
         * \brief 把鼠标光标移到窗口客户区坐标。窗口不存在时不做事
         * \param [in] x : 客户区横坐标
         * \param [in] y : 客户区纵坐标
         */
        virtual void warpMouse(int32_t x, int32_t y) = 0;

        /**
         * \brief 开始文本输入
         */
        virtual void startTextInput() = 0;

        /**
         * \brief 结束文本输入
         */
        virtual void stopTextInput() = 0;

        /**
         * \brief 设置文本输入矩形（窗口客户区像素）
         * \param [in] x : 矩形左上角横坐标
         * \param [in] y : 矩形左上角纵坐标
         * \param [in] width : 矩形宽度
         * \param [in] height : 矩形高度
         */
        virtual void setTextInputRect(int32_t x, int32_t y, int32_t width, int32_t height) = 0;

        /**
         * \brief 把文本写入系统剪贴板
         * \param [in] text : 要写入的文本。为 nullptr 时写入空串
         */
        virtual void setClipboardText(const char *text) = 0;

        /**
         * \brief 读取系统剪贴板并拷贝到内部缓冲
         * \return 内部缓冲的指针，下次调用本函数前有效。剪贴板为空时返回空串，不返回 nullptr
         */
        virtual const char *getClipboardText() = 0;

        /**
         * \brief 切换系统光标。首次使用某个光标时创建，之后复用
         * \param [in] cursor : 目标光标。值不小于 SystemCursor::Count 时不做事
         */
        virtual void setSystemCursor(SystemCursor cursor) = 0;

        /**
         * \brief 设置窗口标题。窗口尚未创建时不设置
         * \param [in] title : 窗口标题，为 nullptr 时设为空串
         */
        virtual void setWindowTitle(const char *title) = 0;

        /**
         * \brief 获取窗口标题
         * \return 窗口标题字符串。窗口不存在时返回空串
         */
        virtual const char *getWindowTitle() const = 0;
    };
}


#endif  /*__T3D_WINDOW_INTERFACE_H__*/