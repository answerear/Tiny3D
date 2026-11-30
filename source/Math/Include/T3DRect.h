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

#ifndef __T3D_RECT_H__
#define __T3D_RECT_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector2.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    /**
     * \brief 保存宽度与高度
     * \tparam [in] T : 宽高的数值类型，需支持与 0 比较以及加减乘除
     */
    TSTRUCT()
    template <typename T>
    struct TSize
    {
        TPROPERTY()
        T width;
        TPROPERTY()
        T height;

        /**
         * \brief 把 width 与 height 都初始化为 0
         */
        TSize()
            : width(0)
            , height(0)
        {

        }

        /**
         * \brief 用给定宽高构造
         * \param [in] w : 写入 width
         * \param [in] h : 写入 height
         */
        TSize(const T &w, const T &h)
            : width(w)
            , height(h)
        {

        }

        /**
         * \brief 从二维向量构造，x 写入 width，y 写入 height
         * \param [in] other : 源向量，分量经 (T) 转换后写入
         */
        TSize(const TVector2<T> &other)
        {
            width = (T)other.x();
            height = (T)other.y();
        }

        /**
         * \brief 宽与高是否同时为 0
         * \return width == 0 且 height == 0 时返回 true
         */
        bool isEmpty() const
        {
            return (width == 0 && height == 0);
        }

        /**
         * \brief 用二维向量覆盖宽高
         * \param [in] other : 源向量，x、y 经 (T) 转换后分别写入 width、height
         * \return *this
         */
        TSize &operator =(const TVector2<T> &other)
        {
            width = (T)other.x();
            height = (T)other.y();
            return *this;
        }

        /**
         * \brief 从另一数值类型的尺寸构造
         * \tparam [in] T1 : 源尺寸的数值类型
         * \param [in] other : 源尺寸，width 与 height 经 (T) 转换后写入
         */
        template <typename T1>
        explicit TSize(const TSize<T1> &other)
        {
            width = (T)other.width;
            height = (T)other.height;
        }

        /**
         * \brief 用另一数值类型的尺寸覆盖宽高
         * \tparam [in] T1 : 源尺寸的数值类型
         * \param [in] other : 源尺寸，width 与 height 经 (T) 转换后写入
         * \return *this
         */
        template <typename T1>
        TSize<T> &operator =(const TSize<T1> &other)
        {
            width = (T)other.width;
            height = (T)other.height;
            return *this;
        }

        /**
         * \brief 宽与高是否都相等
         * \param [in] other : 右侧尺寸
         * \return width == other.width 且 height == other.height
         */
        bool operator ==(const TSize &other) const
        {
            return (width == other.width && height == other.height);
        }

        /**
         * \brief 返回表达式 !(this == other)
         * \param [in] other : 右侧尺寸
         * \return !(this == other)。左操作数是 this 指针
         */
        bool operator !=(const TSize &other) const
        {
            return !(this == other);
        }

        /**
         * \brief 宽高分别相加
         * \param [in] other : 右侧尺寸
         * \return TSize(width + other.width, height + other.height)
         */
        TSize operator +(const TSize &other) const
        {
            return TSize(width + other.width, height + other.height);
        }

        /**
         * \brief 把另一尺寸的宽高累加到本对象
         * \param [in] other : 右侧尺寸
         * \return *this
         */
        TSize &operator +=(const TSize &other)
        {
            width += other.width;
            height += other.height;
            return *this;
        }

        /**
         * \brief 宽高分别相减
         * \param [in] other : 右侧尺寸
         * \return TSize(width - other.width, height - other.height)
         */
        TSize operator -(const TSize &other) const
        {
            return TSize(width - other.width, height - other.height);
        }

        /**
         * \brief 从本对象的宽高减去另一尺寸
         * \param [in] other : 右侧尺寸
         * \return *this
         */
        TSize &operator -=(const TSize &other)
        {
            width -= other.width;
            height -= other.height;
            return *this;
        }

        /**
         * \brief 宽高分别乘以标量
         * \param [in] scale : 乘数
         * \return TSize(scale * width, scale * height)
         */
        TSize operator *(const T &scale) const
        {
            return TSize(scale * width, scale * height);
        }

        /**
         * \brief 把宽高分别乘以标量
         * \param [in] scale : 乘数
         * \return *this
         */
        TSize &operator *=(const T &scale)
        {
            width *= scale;
            height *= scale;
            return *this;
        }

        /**
         * \brief 用宽高分别除以 scale 后构造返回值
         * \param [in] scale : 除数
         * \return Size(width / scale, height / scale)。声明的返回类型是 TSize<T>
         * \note 返回表达式里的类型名是 Size，本头文件没有声明这个名字
         */
        TSize operator /(const T &scale) const
        {
            return Size(width / scale, height / scale);
        }

        /**
         * \brief 把宽高分别除以标量
         * \param [in] scale : 除数，执行 width /= scale 与 height /= scale
         * \return *this
         */
        TSize &operator /=(const T &scale)
        {
            width /= scale;
            height /= scale;
            return *this;
        }

        /**
         * \brief 拼出宽高的调试字符串
         * \return 格式为 "(<width>, <height>)"
         */
        String getDebugString() const
        {
            std::stringstream ss;
            ss << "(" << width << ", " << height << ")";
            return ss.str();
        }
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 保存平面点的 x 与 y
     * \tparam [in] T : 坐标的数值类型，需支持与 0 比较、取负以及加减乘除
     */
    TSTRUCT()
    template <typename T>
    struct TPoint
    {
        TPROPERTY()
        T x;
        
        TPROPERTY()
        T y;

        /**
         * \brief 把 x 与 y 都初始化为 0
         */
        TPoint()
            : x(0)
            , y(0)
        {

        }

        /**
         * \brief 用给定坐标构造
         * \param [in] _x : 写入 x
         * \param [in] _y : 写入 y
         */
        TPoint(const T &_x, const T &_y)
            : x(_x)
            , y(_y)
        {

        }

        /**
         * \brief 从另一数值类型的点构造
         * \tparam [in] T1 : 源点的数值类型
         * \param [in] other : 源点，x 与 y 经 (T) 转换后写入
         */
        template <typename T1>
        explicit TPoint(const TPoint<T1> &other)
        {
            x = (T)other.x;
            y = (T)other.y;
        }

        /**
         * \brief 用另一数值类型的点覆盖坐标
         * \tparam [in] T1 : 源点的数值类型
         * \param [in] other : 源点，x 与 y 经 (T) 转换后写入
         * \return *this
         */
        template <typename T1>
        TPoint<T> &operator =(const TPoint<T1> &other)
        {
            x = (T)other.x;
            y = (T)other.y;
            return *this;
        }

        /**
         * \brief x 与 y 是否同时为 0
         * \return x == 0 且 y == 0 时返回 true
         */
        bool isZero() const
        {
            return (x == 0 && y == 0);
        }

        /**
         * \brief 把 x 与 y 都写成 0
         */
        void setZero()
        {
            x = 0, y = 0;
        }

        /**
         * \brief 两个坐标是否都相等
         * \param [in] other : 右侧点
         * \return x == other.x 且 y == other.y
         */
        bool operator ==(const TPoint &other) const
        {
            return (x == other.x && y == other.y);
        }

        /**
         * \brief 两个坐标是否不完全相等
         * \param [in] other : 右侧点
         * \return !(*this == other)
         */
        bool operator !=(const TPoint &other) const
        {
            return !(*this == other);
        }

        /**
         * \brief 取坐标的相反数
         * \return TPoint(-x, -y)
         */
        TPoint operator -() const
        {
            return TPoint(-x, -y);
        }

        /**
         * \brief 坐标分别相加
         * \param [in] other : 右侧点
         * \return TPoint(x + other.x, y + other.y)
         */
        TPoint operator +(const TPoint &other) const
        {
            return TPoint(x + other.x, y + other.y);
        }

        /**
         * \brief 把另一点的坐标累加到本对象
         * \param [in] other : 右侧点
         * \return *this
         */
        TPoint &operator +=(const TPoint &other)
        {
            x += other.x;
            y += other.y;
            return *this;
        }

        /**
         * \brief 坐标分别相减
         * \param [in] other : 右侧点
         * \return TPoint(x - other.x, y - other.y)
         */
        TPoint operator -(const TPoint &other) const
        {
            return TPoint(x - other.x, y - other.y);
        }

        /**
         * \brief 从本对象的坐标减去另一点
         * \param [in] other : 右侧点
         * \return *this
         */
        TPoint &operator -=(const TPoint &other)
        {
            x -= other.x;
            y -= other.y;
            return *this;
        }

        /**
         * \brief 坐标分别乘以标量
         * \param [in] scale : 乘数
         * \return TPoint(x * scale, y * scale)
         */
        TPoint operator *(const T &scale) const
        {
            return TPoint(x * scale, y * scale);
        }

        /**
         * \brief 把坐标分别乘以标量
         * \param [in] scale : 乘数
         * \return *this
         */
        TPoint &operator *=(const T &scale)
        {
            x *= scale;
            y *= scale;
            return *this;
        }

        /**
         * \brief 坐标分别除以标量
         * \param [in] scale : 除数
         * \return TPoint(x / scale, y / scale)
         */
        TPoint operator /(const T &scale) const
        {
            return TPoint(x / scale, y / scale);
        }

        /**
         * \brief 把坐标分别除以标量
         * \param [in] scale : 除数，执行 x /= scale 与 y /= scale
         * \return *this
         */
        TPoint &operator /=(const T &scale)
        {
            x /= scale;
            y /= scale;
            return *this;
        }

        /**
         * \brief 拼出坐标的调试字符串
         * \return 格式为 "(<x>, <y>)"
         */
        String getDebugString() const
        {
            std::stringstream ss;
            ss << "(" << x << ", " << y << ")";
            return ss.str();
        }
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 用 left、top、right、bottom 保存矩形的四条边
     * \tparam [in] T : 边坐标的数值类型，需支持加减与比较
     * \remarks width() 为 right - left + 1，height() 为 bottom - top + 1。由点与尺寸构造时，right、bottom 写成起点加上尺寸再减 1。
     */
    TSTRUCT()
    template <typename T>
    struct TRect
    {
        TPROPERTY()
        T left;

        TPROPERTY()
        T top;

        TPROPERTY()
        T right;

        TPROPERTY()
        T bottom;

        /**
         * \brief 四边都初始化为 0
         * \note 此时 width() 与 height() 都是 1
         */
        TRect()
            : left(0)
            , top(0)
            , right(0)
            , bottom(0)
        {

        }

        /**
         * \brief 用四条边直接构造
         * \param [in] l : 写入 left
         * \param [in] t : 写入 top
         * \param [in] r : 写入 right
         * \param [in] b : 写入 bottom
         */
        TRect(const T &l, const T &t, const T &r, const T &b)
            : left(l)
            , top(t)
            , right(r)
            , bottom(b)
        {

        }

        /**
         * \brief 用左上角与尺寸生成矩形
         * \param [in] pos : left = pos.x，top = pos.y
         * \param [in] size : right = pos.x + size.width - 1，bottom = pos.y + size.height - 1
         */
        TRect(const TPoint<T> &pos, const TSize<T> &size)
        {
            left = pos.x;
            top = pos.y;
            right = pos.x + size.width - 1;
            bottom = pos.y + size.height - 1;
        }

        /**
         * \brief 从另一数值类型的矩形构造
         * \tparam [in] T1 : 源矩形的数值类型
         * \param [in] other : 源矩形，四边经 (T) 转换后写入
         */
        template <typename T1>
        explicit TRect(const TRect<T1> &other)
        {
            left = (T)other.left;
            top = (T)other.top;
            right = (T)other.right;
            bottom = (T)other.bottom;
        }

        /**
         * \brief 用另一数值类型的矩形覆盖四边
         * \tparam [in] T1 : 源矩形的数值类型
         * \param [in] other : 源矩形，四边经 (T) 转换后写入
         * \return *this
         */
        template <typename T1>
        TRect &operator =(const TRect<T1> &other)
        {
            left = (T)other.left;
            top = (T)other.top;
            right = (T)other.right;
            bottom = (T)other.bottom;
            return *this;
        }

        /**
         * \brief 四边是否都相等
         * \param [in] other : 右侧矩形
         * \return left、top、right、bottom 分别与 other 的对应边相等时返回 true
         */
        bool operator ==(const TRect &other) const
        {
            return (left == other.left && top == other.top && right == other.right && bottom == other.bottom);
        }

        /**
         * \brief 四边是否不完全相等
         * \param [in] other : 右侧矩形
         * \return !(*this == other)
         */
        bool operator !=(const TRect &other) const
        {
            return !(*this == other);
        }

        /**
         * \brief 返回 left
         * \return left
         */
        T x() const
        {
            return left;
        }

        /**
         * \brief 返回 top
         * \return top
         */
        T y() const
        {
            return top;
        }

        /**
         * \brief 计算水平跨度
         * \return right - left + 1
         */
        T width() const
        {
            return right - left + 1;
        }

        /**
         * \brief 计算竖直跨度
         * \return bottom - top + 1
         */
        T height() const
        {
            return bottom - top + 1;
        }

        /**
         * \brief 用 width() 与 height() 组成尺寸
         * \return TSize<T>(width(), height())
         */
        TSize<T> size() const
        {
            return TSize<T>(width(), height());
        }

        /**
         * \brief 用 left 与 top 组成点
         * \return TPoint<T>(left, top)
         */
        TPoint<T> position() const
        {
            return TPoint<T>(left, top);
        }

        /**
         * \brief 宽与高是否同时为 0
         * \return width() == 0 且 height() == 0 时返回 true
         */
        bool isEmpty() const
        {
            return (width() == 0 && height() == 0);
        }

        /**
         * \brief 把 left、top、right、bottom 都写成 0
         * \note 写入后 width() 与 height() 都是 1，isEmpty() 为 false
         */
        void setEmpty()
        {
            left = top = right = bottom = 0;
        }

        /**
         * \brief 按点的坐标平移四边
         * \param [in] offset : x 同时加到 left 与 right，y 同时加到 top 与 bottom
         * \return 平移后的新矩形
         */
        TRect operator +(const TPoint<T> &offset) const
        {
            return TRect(left + offset.x, top + offset.y, right + offset.x, bottom + offset.y);
        }

        /**
         * \brief 按点的坐标平移本矩形
         * \param [in] offset : x 同时加到 left 与 right，y 同时加到 top 与 bottom
         * \return *this
         */
        TRect &operator +=(const TPoint<T> &offset)
        {
            left += offset.x;
            right += offset.x;
            top += offset.y;
            bottom += offset.y;
            return *this;
        }

        /**
         * \brief 按点的坐标反向平移四边
         * \param [in] offset : x 同时从 left 与 right 减去，y 同时从 top 与 bottom 减去
         * \return 平移后的新矩形
         */
        TRect operator -(const TPoint<T> &offset) const
        {
            return TRect(left - offset.x, top - offset.y, right - offset.x, bottom - offset.y);
        }

        /**
         * \brief 按点的坐标反向平移本矩形
         * \param [in] offset : x 同时从 left 与 right 减去，y 同时从 top 与 bottom 减去
         * \return *this
         */
        TRect &operator -=(const TPoint<T> &offset)
        {
            left -= offset.x;
            right -= offset.x;
            top -= offset.y;
            bottom -= offset.y;
            return *this;
        }

        /**
         * \brief 拼出四边的调试字符串
         * \return 格式为 "(<left>, <top>), (<right>, <bottom>)"
         */
        String getDebugString() const
        {
            std::stringstream ss;
            ss << "(" << left << ", " << top << "), (" << right << ", " << bottom << ")";
            return ss.str();
        }
    };
}


#endif  /*__T3D_RECT_H__*/
