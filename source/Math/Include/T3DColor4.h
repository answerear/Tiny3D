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

#ifndef __T3D_COLOR4_H__
#define __T3D_COLOR4_H__


#include "T3DMathPrerequisites.h"
#include "T3DColorRGB.h"
#include "T3DColorARGB.h"


namespace Tiny3D
{
    /**
     * \brief 四个 uint8_t 颜色分量，成员声明顺序为 mBlue、mGreen、mRed、mAlpha
     * \remarks 构造参数按红、绿、蓝、alpha 传入，与成员声明顺序不同
     */
    TSTRUCT("Description"="A color structure from the four 8-bit ARGB components (alpha, red, green, and blue) values.")
    struct T3D_MATH_API Color4
    {
        TRTTI_FRIEND

    public:
        /// 不透明黑：红 0、绿 0、蓝 0、alpha 0xFF
        static const Color4 BLACK;
        /// 不透明白：红 255、绿 255、蓝 255、alpha 0xFF
        static const Color4 WHITE;
        /// 不透明红：红 255、绿 0、蓝 0、alpha 0xFF
        static const Color4 RED;
        /// 不透明绿：红 0、绿 255、蓝 0、alpha 0xFF
        static const Color4 GREEN;
        /// 不透明蓝：红 0、绿 0、蓝 255、alpha 0xFF
        static const Color4 BLUE;
        /// 不透明黄：红 255、绿 255、蓝 0、alpha 0xFF
        static const Color4 YELLOW;

        /// A1R5G5B5 的红色遮罩，值为 0x7C00（bit 14-10）
        static const uint16_t RGB555_RED_MASK;
        /// A1R5G5B5 的绿色遮罩，值为 0x03E0（bit 9-5）
        static const uint16_t RGB555_GREEN_MASK;
        /// A1R5G5B5 的蓝色遮罩，值为 0x001F（bit 4-0）
        static const uint16_t RGB555_BLUE_MASK;
        /// A1R5G5B5 的 alpha 遮罩，值为 0x8000（bit 15）
        static const uint16_t RGB555_ALPHA_MASK;

        /// R5G6B5 的红色遮罩，值为 0xF800（bit 15-11）
        static const uint16_t RGB565_RED_MASK;
        /// R5G6B5 的绿色遮罩，值为 0x07E0（bit 10-5）
        static const uint16_t RGB565_GREEN_MASK;
        /// R5G6B5 的蓝色遮罩，值为 0x001F（bit 4-0）
        static const uint16_t RGB565_BLUE_MASK;

        /// A4R4G4B4 的红色遮罩，值为 0x0F00（bit 11-8）
        static const uint16_t RGB444_RED_MASK;
        /// A4R4G4B4 的绿色遮罩，值为 0x00F0（bit 7-4）
        static const uint16_t RGB444_GREEN_MASK;
        /// A4R4G4B4 的蓝色遮罩，值为 0x000F（bit 3-0）
        static const uint16_t RGB444_BLUE_MASK;
        /// A4R4G4B4 的 alpha 遮罩，值为 0xF000（bit 15-12）
        static const uint16_t RGB444_ALPHA_MASK;

        /// A8R8G8B8 的红色遮罩，值为 0x00FF0000（bit 23-16）
        static const uint32_t RGB_RED_MASK;
        /// A8R8G8B8 的绿色遮罩，值为 0x0000FF00（bit 15-8）
        static const uint32_t RGB_GREEN_MASK;
        /// A8R8G8B8 的蓝色遮罩，值为 0x000000FF（bit 7-0）
        static const uint32_t RGB_BLUE_MASK;
        /// A8R8G8B8 的 alpha 遮罩，值为 0xFF000000（bit 31-24）
        static const uint32_t RGB_ALPHA_MASK;

        /// 默认构造为不透明白色：mBlue、mGreen、mRed、mAlpha 均为 0xFF
        Color4()
            : mBlue(0xFF)
            , mGreen(0xFF)
            , mRed(0xFF)
            , mAlpha(0xFF)
        {
            
        }

        /**
         * \brief 按红、绿、蓝、alpha 写入 mRed、mGreen、mBlue、mAlpha
         * \param [in] r : 红色，原样写入 mRed
         * \param [in] g : 绿色，原样写入 mGreen
         * \param [in] b : 蓝色，原样写入 mBlue
         * \param [in] a : alpha，原样写入 mAlpha；省略时为 0xFF
         */
        Color4(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 0xFF)
            : mBlue(b)
            , mGreen(g)
            , mRed(r)
            , mAlpha(a)
        {

        }

        /**
         * \brief 把 ColorRGB 的 blue、green、red 转成 8 位写入对应分量，alpha 固定为 255
         * \param [in] color : mBlue、mGreen、mRed 分别为 blue()、green()、red() 乘 255.0f 后向零截断成 uint8_t；不钳制、不四舍五入
         */
        Color4(const ColorRGB &color)
            : mBlue((uint8_t)(color.blue() * 255.0f))
            , mGreen((uint8_t)(color.green() * 255.0f))
            , mRed((uint8_t)(color.red() * 255.0f))
            , mAlpha(255)
        {

        }

        /**
         * \brief 把 ColorARGB 的 blue、green、red、alpha 各乘 255.0f 后向零截断成 uint8_t
         * \param [in] color : 分别写入 mBlue、mGreen、mRed、mAlpha；不钳制、不四舍五入
         */
        Color4(const ColorARGB &color)
            : mBlue((uint8_t)(color.blue() * 255.0f))
            , mGreen((uint8_t)(color.green() * 255.0f))
            , mRed((uint8_t)(color.red() * 255.0f))
            , mAlpha((uint8_t)(color.alpha() * 255.0f))
        {

        }

        /**
         * \brief 拷贝另一个 Color4 的 alpha、红、绿、蓝
         * \param [in] other : 源颜色
         */
        Color4(const Color4 &other)
        {
            mAlpha = other.mAlpha; mRed = other.mRed;
            mGreen = other.mGreen; mBlue = other.mBlue;
        }

        /**
         * \brief 把 other 的 alpha、红、绿、蓝逐个赋给本对象
         * \param [in] other : 源颜色
         * \return 本对象引用
         */
        Color4 &operator =(const Color4 &other)
        {
            mAlpha = other.mAlpha; mRed = other.mRed;
            mGreen = other.mGreen; mBlue = other.mBlue;
            return *this;
        }

        /**
         * \brief 比较 alpha、红、绿、蓝是否全部相等
         * \param [in] other : 另一个颜色
         * \return 四个分量都相等时返回 true，否则返回 false
         */
        bool operator ==(const Color4 &other) const
        {
            return (mAlpha == other.mAlpha && mRed == other.mRed
                && mGreen == other.mGreen && mBlue == other.mBlue);
        }

        /**
         * \brief 用 ColorRGB 覆盖红、绿、蓝，并把 alpha 设为 0xFF
         * \param [in] color : 按值传入。mRed、mGreen、mBlue 分别为 red()、green()、blue() 乘 255.0f 后向零截断成 uint8_t；不钳制、不四舍五入
         */
        TFUNCTION("Description"="Convert from RGB with 3 float")
        void fromColor3f(ColorRGB color)
        {
            mAlpha = 0xFF;
            mRed = (uint8_t)(color.red() * 255.0f);
            mGreen = (uint8_t)(color.green() * 255.0f);
            mBlue = (uint8_t)(color.blue() * 255.0f);
        }

        /**
         * \brief 用 ColorARGB 的四个分量覆盖本对象
         * \param [in] color : 按值传入。mAlpha、mRed、mGreen、mBlue 分别为 alpha()、red()、green()、blue() 乘 255.0f 后向零截断成 uint8_t；不钳制、不四舍五入
         */
        TFUNCTION("Description"="Convert from ARGB with 4 float")
        void fromColor4f(ColorARGB color)
        {
            mAlpha = (uint8_t)(color.alpha() * 255.0f);
            mRed = (uint8_t)(color.red() * 255.0f);
            mGreen = (uint8_t)(color.green() * 255.0f);
            mBlue = (uint8_t)(color.blue() * 255.0f);
        }

        /**
         * \brief 用 mBlue、mGreen、mRed 各除以 255.0f 构造 ColorRGB
         * \return 三个实参依次是 mBlue/255.0f、mGreen/255.0f、mRed/255.0f。
         * ColorRGB 把第一个参数写入 red，因此 red() 等于本对象 blue/255.0f，
         * green() 等于 mGreen/255.0f，blue() 等于 mRed/255.0f
         */
        TFUNCTION("Description"="Convert to RGB with 3 float")
        ColorRGB toColor3f() const
        {
            return ColorRGB(
                (float32_t)mBlue / 255.0f,
                (float32_t)mGreen / 255.0f,
                (float32_t)mRed / 255.0f
            );
        }

        /**
         * \brief 用 mBlue、mGreen、mRed、mAlpha 各除以 255.0f 构造 ColorARGB
         * \return 四个实参依次是 mBlue/255.0f、mGreen/255.0f、mRed/255.0f、mAlpha/255.0f。
         * ColorARGB 把第一个参数写入 red，因此 red() 等于本对象 blue/255.0f，
         * green() 等于 mGreen/255.0f，blue() 等于 mRed/255.0f，alpha() 等于 mAlpha/255.0f
         */
        TFUNCTION("Description"="Convert to ARGB with 4 float")
        ColorARGB toColor4f() const
        {
            return ColorARGB(
                (float32_t)mBlue / 255.0f,
                (float32_t)mGreen / 255.0f,
                (float32_t)mRed / 255.0f,
                (float32_t)mAlpha / 255.0f
            );
        }

        /// 返回 mAlpha
        TPROPERTY(RTTRFuncName="alpha", RTTRFuncType="getter", "Description"="The alpha component")
        uint8_t alpha() const   { return mAlpha; }
        /// 返回 mAlpha 的可写引用
        uint8_t &alpha()        { return mAlpha; }

        /// 返回 mRed
        TPROPERTY(RTTRFuncName="red", RTTRFuncType="getter", "Description"="The red component")
        uint8_t red() const     { return mRed; }
        /// 返回 mRed 的可写引用
        uint8_t &red()          { return mRed; }

        /// 返回 mGreen
        TPROPERTY(RTTRFuncName="green", RTTRFuncType="getter", "Description"="The green component")
        uint8_t green() const   { return mGreen; }
        /// 返回 mGreen 的可写引用
        uint8_t &green()        { return mGreen; }

        /// 返回 mBlue
        TPROPERTY(RTTRFuncName="blue", RTTRFuncType="getter", "Description"="The blue component")
        uint8_t blue() const    { return mBlue; }
        /// 返回 mBlue 的可写引用
        uint8_t &blue()         { return mBlue; }

        /**
         * \brief 打包为 32 位 A8R8G8B8
         * \return bit 31-24 为 (mAlpha << 24) 与 RGB_ALPHA_MASK（0xFF000000）相与。
         * bit 23-16 为 (mRed << 16) 与 RGB_RED_MASK（0x00FF0000）相与。
         * bit 15-8 为 (mGreen << 8) 与 RGB_GREEN_MASK（0x0000FF00）相与。
         * bit 7-0 为 mBlue 与 RGB_BLUE_MASK（0x000000FF）相与。
         * 四个 8 位分量在对应字段内都不被遮罩截断
         */
        TFUNCTION("Description"="Convert to ARGB32")
        uint32_t A8R8G8B8() const
        {
            return ((mAlpha << 24) & RGB_ALPHA_MASK) 
                | ((mRed << 16) & RGB_RED_MASK)
                | ((mGreen << 8) & RGB_GREEN_MASK) 
                | (mBlue & RGB_BLUE_MASK);
        }

        /**
         * \brief 打包为 16 位 A1R5G5B5，红、绿、蓝只保留低位
         * \return bit 15 来自 mAlpha：大于 0 则为 1，否则为 0，再与 RGB555_ALPHA_MASK（0x8000）相与。
         * bit 14-10 为 (mRed << 10) 与 RGB555_RED_MASK（0x7C00）相与，即 mRed 的低 5 位。
         * bit 9-5 为 (mGreen << 5) 与 RGB555_GREEN_MASK（0x03E0）相与，即 mGreen 的低 5 位。
         * bit 4-0 为 mBlue 与 RGB555_BLUE_MASK（0x001F）相与，即 mBlue 的低 5 位
         */
        TFUNCTION("Description"="Convert to ARGB1555")
        uint16_t A1R5G5B5() const
        {
            uint8_t alpha = (mAlpha > 0 ? 1 : 0);
            return ((alpha << 15) & RGB555_ALPHA_MASK) 
                | ((mRed << 10) & RGB555_RED_MASK)
                | ((mGreen << 5) & RGB555_GREEN_MASK) 
                | (mBlue & RGB555_BLUE_MASK);
        }

        /**
         * \brief 打包为 16 位 R5G6B5，不写入 alpha
         * \return bit 15-11 为 (mRed << 11) 与 RGB565_RED_MASK（0xF800）相与，即 mRed 的低 5 位。
         * bit 10-5 为 (mGreen << 5) 与 RGB565_GREEN_MASK（0x07E0）相与，即 mGreen 的低 6 位。
         * bit 4-0 为 mBlue 与 RGB565_BLUE_MASK（0x001F）相与，即 mBlue 的低 5 位
         */
        TFUNCTION("Description"="Convert to RGB565")
        uint16_t R5G6B5() const
        {
            return ((mRed << 11) & RGB565_RED_MASK) 
                | ((mGreen << 5) & RGB565_GREEN_MASK)
                | (mBlue & RGB565_BLUE_MASK);
        }

        /**
         * \brief 打包为 16 位 A4R4G4B4
         * \return alpha 先计算 mAlpha >> 1，再左移 12 位并与 RGB444_ALPHA_MASK（0xF000）相与，写入 bit 15-12，
         * 保留的是 mAlpha 的 bit 4-1（bit 7-5 与 bit 0 被丢掉）。
         * bit 11-8 为 (mRed << 8) 与 RGB444_RED_MASK（0x0F00）相与，即 mRed 的低 4 位。
         * bit 7-4 为 (mGreen << 4) 与 RGB444_GREEN_MASK（0x00F0）相与，即 mGreen 的低 4 位。
         * bit 3-0 为 mBlue 与 RGB444_BLUE_MASK（0x000F）相与，即 mBlue 的低 4 位
         */
        TFUNCTION("Description"="Convert to ARGB4444")
        uint16_t A4R4G4B4() const
        {
            uint8_t alpha = (mAlpha >> 1);
            return ((alpha << 12) & RGB444_ALPHA_MASK) 
                | ((mRed << 8) & RGB444_RED_MASK) 
                | ((mGreen << 4) & RGB444_GREEN_MASK) 
                | (mBlue & RGB444_BLUE_MASK);
        }

        /**
         * \brief 拼调试字符串，顺序为 alpha、红、绿、蓝
         * \return 形如 "(alpha, red, green, blue)" 的字符串。分量是 uint8_t（unsigned char），
         * 插入 stringstream 时按字符输出，不是十进制整数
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
        TPROPERTY(RTTRFuncName="alpha", RTTRFuncType="setter", "Description"="alpha")
        void setAlpha(uint8_t a) { mAlpha = a; }

        /**
         * \brief 把 mRed 设为 r
         * \param [in] r : 新的红色，原样赋值，不钳制
         */
        TPROPERTY(RTTRFuncName="red", RTTRFuncType="setter", "Description"="red")
        void setRed(uint8_t r) { mRed = r; }

        /**
         * \brief 把 mGreen 设为 g
         * \param [in] g : 新的绿色，原样赋值，不钳制
         */
        TPROPERTY(RTTRFuncName="green", RTTRFuncType="setter", "Description"="green")
        void setGreen(uint8_t g) { mGreen = g; }
        
        /**
         * \brief 把 mBlue 设为 b
         * \param [in] b : 新的蓝色，原样赋值，不钳制
         */
        TPROPERTY(RTTRFuncName="blue", RTTRFuncType="setter", "Description"="blue")
        void setBlue(uint8_t b) { mBlue = b; }
        
        uint8_t     mBlue;
        uint8_t     mGreen;
        uint8_t     mRed;
        uint8_t     mAlpha;
    };
}


#endif  /*__T3D_COLOR4_H__*/
