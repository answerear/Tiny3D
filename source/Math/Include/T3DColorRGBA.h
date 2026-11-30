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

#ifndef __T3D_COLOR_RGBA_H__
#define __T3D_COLOR_RGBA_H__


#include "T3DMathPrerequisites.h"
#include "T3DColorRGB.h"
#include "T3DColorARGB.h"


namespace Tiny3D
{
    /**
     * \brief 四个 float32_t 颜色分量，成员声明顺序为 mRed、mGreen、mBlue、mAlpha
     */
    TSTRUCT("Description"="A color structure from the four float RGBA components (red, green, blue, and alpha) values.")
    struct T3D_MATH_API ColorRGBA
    {
        TRTTI_FRIEND

    public:
        /// 不透明黑：红 0.0f、绿 0.0f、蓝 0.0f、alpha 1.0f
        static const ColorRGBA BLACK;
        /// 不透明白：红 1.0f、绿 1.0f、蓝 1.0f、alpha 1.0f
        static const ColorRGBA WHITE;
        /// 不透明红：红 1.0f、绿 0.0f、蓝 0.0f、alpha 1.0f
        static const ColorRGBA RED;
        /// 不透明绿：红 0.0f、绿 1.0f、蓝 0.0f、alpha 1.0f
        static const ColorRGBA GREEN;
        /// 不透明蓝：红 0.0f、绿 0.0f、蓝 1.0f、alpha 1.0f
        static const ColorRGBA BLUE;
        /// 不透明黄：红 1.0f、绿 1.0f、蓝 0.0f、alpha 1.0f
        static const ColorRGBA YELLOW;

        /// 默认构造为不透明白色：mRed、mGreen、mBlue、mAlpha 均为 1.0f
        ColorRGBA()
            : mRed(1.0f)
            , mGreen(1.0f)
            , mBlue(1.0f)
            , mAlpha(1.0f)
        {
            
        }
        
        /**
         * \brief 按红、绿、蓝、alpha 写入 mRed、mGreen、mBlue、mAlpha
         * \param [in] r : 红色，原样写入 mRed
         * \param [in] g : 绿色，原样写入 mGreen
         * \param [in] b : 蓝色，原样写入 mBlue
         * \param [in] a : alpha，原样写入 mAlpha；省略时为 1.0f
         */
        ColorRGBA(float32_t r, float32_t g, float32_t b, float32_t a = 1.0f)
            : mRed(r)
            , mGreen(g)
            , mBlue(b)
            , mAlpha(a)
        {

        }

        /**
         * \brief 拷贝 ColorRGB 的红、绿、蓝，alpha 固定为 1.0f
         * \param [in] color : mRed、mGreen、mBlue 分别取 red()、green()、blue()
         */
        ColorRGBA(const ColorRGB &color)
            : mRed(color.red())
            , mGreen(color.green())
            , mBlue(color.blue())
            , mAlpha(1.0f)
        {

        }

        /**
         * \brief 拷贝 ColorARGB 的红、绿、蓝，alpha 固定为 1.0f
         * \param [in] color : mRed、mGreen、mBlue 分别取 red()、green()、blue()；color.alpha() 不写入
         */
        ColorRGBA(const ColorARGB &color)
            : mRed(color.red())
            , mGreen(color.green())
            , mBlue(color.blue())
            , mAlpha(1.0f)
        {

        }

        /**
         * \brief 拷贝另一个 ColorRGBA 的 alpha、红、绿、蓝
         * \param [in] other : 源颜色
         */
        ColorRGBA(const ColorRGBA &other)
        {
            mAlpha = other.mAlpha; 
            mRed = other.mRed;
            mGreen = other.mGreen; 
            mBlue = other.mBlue;
        }

        /**
         * \brief 用本对象的红、绿、蓝、alpha 构造 ColorARGB
         * \return ColorARGB(mRed, mGreen, mBlue, mAlpha)。四个参数分别成为结果的 red、green、blue、alpha
         */
        TFUNCTION("Description"="Convert to ARGB color format.")
        ColorARGB toARGB() const
        {
            return ColorARGB(mRed, mGreen, mBlue, mAlpha);
        }

        /**
         * \brief 把 other 的 alpha、红、绿、蓝逐个赋给本对象
         * \param [in] other : 源颜色
         * \return 本对象引用
         */
        ColorRGBA &operator =(const ColorRGBA &other)
        {
            mAlpha = other.mAlpha; 
            mRed = other.mRed;
            mGreen = other.mGreen; 
            mBlue = other.mBlue;
            return *this;
        }

        /**
         * \brief 用 float 的 == 比较 alpha、红、绿、蓝，没有误差容差
         * \param [in] other : 另一个颜色
         * \return 四个分量都相等时返回 true，否则返回 false
         */
        bool operator ==(const ColorRGBA &other) const
        {
            return (mAlpha == other.mAlpha 
                && mRed == other.mRed
                && mGreen == other.mGreen 
                && mBlue == other.mBlue);
        }

        /**
         * \brief 判断与 other 是否不相等
         * \param [in] other : 另一个颜色
         * \return operator==(other) 的否定
         */
        bool operator !=(const ColorRGBA &other) const
        {
            return !operator ==(other);
        }

        /// 返回 mAlpha
        TPROPERTY(RTTRFuncName="alpha", RTTRFuncType="getter", "Description"="The alpha component")
        float32_t alpha() const   { return mAlpha; }
        /// 返回 mAlpha 的可写引用
        float32_t &alpha()        { return mAlpha; }

        /// 返回 mRed
        TPROPERTY(RTTRFuncName="red", RTTRFuncType="getter", "Description"="The red component")
        float32_t red() const     { return mRed; }
        /// 返回 mRed 的可写引用
        float32_t &red()          { return mRed; }

        /// 返回 mGreen
        TPROPERTY(RTTRFuncName="green", RTTRFuncType="getter", "Description"="The green component")
        float32_t green() const   { return mGreen; }
        /// 返回 mGreen 的可写引用
        float32_t &green()        { return mGreen; }

        /// 返回 mBlue
        TPROPERTY(RTTRFuncName="blue", RTTRFuncType="getter", "Description"="The blue component")
        float32_t blue() const    { return mBlue; }
        /// 返回 mBlue 的可写引用
        float32_t &blue()         { return mBlue; }

        /**
         * \brief 拼调试字符串，顺序为 alpha、红、绿、蓝
         * \return 形如 "(alpha, red, green, blue)" 的字符串，浮点按 stringstream 的默认格式输出
         */
        String getDebugString() const
        {
            std::stringstream ss;
            ss << "(" << mAlpha << ", " << mRed << ", " << mGreen << ", " << mBlue << ")";
            return ss.str();
        }
        
    private:
        /**
         * \brief 把 mAlpha 设为 a
         * \param [in] a : 新的 alpha，原样赋值，不钳制
         */
        TPROPERTY(RTTRFuncName="alpha", RTTRFuncType="setter", "Description"="The alpha component")
        void setAlpha(float32_t a) { mAlpha = a; }

        /**
         * \brief 把 mRed 设为 r
         * \param [in] r : 新的红色，原样赋值，不钳制
         */
        TPROPERTY(RTTRFuncName="red", RTTRFuncType="setter", "Description"="The red component")
        void setRed(float32_t r) { mRed = r; }

        /**
         * \brief 把 mGreen 设为 g
         * \param [in] g : 新的绿色，原样赋值，不钳制
         */
        TPROPERTY(RTTRFuncName="green", RTTRFuncType="setter", "Description"="The green component")
        void setGreen(float32_t g) { mGreen = g; }
        
        /**
         * \brief 把 mBlue 设为 b
         * \param [in] b : 新的蓝色，原样赋值，不钳制
         */
        TPROPERTY(RTTRFuncName="blue", RTTRFuncType="setter", "Description"="The blue component")
        void setBlue(float32_t b) { mBlue = b; }
        
        float32_t   mRed;
        float32_t   mGreen;
        float32_t   mBlue;
        float32_t   mAlpha;
    };
}


#endif  /*__T3D_COLOR_RGBA_H__*/
