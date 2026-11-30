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

#ifndef __T3D_FIX32_H__
#define __T3D_FIX32_H__


#include "T3DMathPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief 32 位定点数结构体（20.12 有符号定点格式）
     * \remarks 内部以单个 int32_t 成员 m 存储定点数，高 20 位（INTEGER_BITS = 20，含符号位）为整数部分，
     *          低 12 位（DECIMAL_BITS = 12，缩放因子 4096）为小数部分。
     *          可表示整数范围为 [MIN_INT_VALUE, MAX_INT_VALUE]（即 [-524288, 524287]）；
     *          算术与转换不做饱和钳位，边界与溢出检查仅在调试期通过 T3D_ASSERT 执行。
     */
    TSTRUCT()
    struct T3D_MATH_API fix32
    {
        TRTTI_FRIEND

    public:
        static const int32_t INTEGER_BITS;      ///< 整数部分位数，定义值为 20
        static const int32_t DECIMAL_BITS;      ///< 小数部分位数，定义值为 12

        static const int32_t MAX_INT_VALUE;     ///< 可表示的最大整数值，定义值为 524287
        static const int32_t MIN_INT_VALUE;     ///< 可表示的最小整数值，定义值为 -524288

        static const float32_t MAX_FLOAT_VALUE; ///< 转换允许的最大单精度浮点数值，定义值为 MAX_INT_VALUE * 1.0f（524287.0f）
        static const float32_t MIN_FLOAT_VALUE; ///< 转换允许的最小单精度浮点数值，定义值为 MIN_INT_VALUE * 1.0f（-524288.0f）

        static const fix32 ZERO;        ///< 零值常量，在 T3DFix32.cpp 中由 fix32(0) 初始化（m = 0）
        static const fix32 HALF;        ///< 0.5 常量，在 T3DFix32.cpp 中由 fix32(0.5f) 初始化
        static const fix32 ONE;         ///< 1.0 常量，在 T3DFix32.cpp 中由 fix32(1) 初始化
        static const fix32 MINUS_ONE;   ///< -1.0 常量，在 T3DFix32.cpp 中由 fix32(-1) 初始化
        static const fix32 INF;         ///< 正无穷大哨兵常量，在 T3DFix32.cpp 中由 fix32(0x7FFFFFFF, 0) 初始化
        static const fix32 MINUSINF;    ///< 负无穷大哨兵常量，在 T3DFix32.cpp 中由 fix32(0x80000000, 0) 初始化
        static const fix32 EPSILON;     // fix32(1, 0)

        /// 默认构造函数，将内部定点数原始值 m 初始化为 0
        fix32();
        /**
         * \brief 单精度浮点数构造函数，按 20.12 定点格式缩放并向零截断
         * \param [in] value : 单精度浮点数输入，调试期通过 T3D_ASSERT 校验在 [MIN_FLOAT_VALUE, MAX_FLOAT_VALUE] 范围内；
         *                     实际存入 m 为 (int32_t)(value * (1 << DECIMAL_BITS))
         */
        fix32(float32_t value);
        /**
         * \brief 双精度浮点数构造函数，按 20.12 定点格式缩放并向零截断
         * \param [in] value : 双精度浮点数输入，调试期通过 T3D_ASSERT 校验在 [MIN_FLOAT_VALUE, MAX_FLOAT_VALUE] 范围内；
         *                     实际存入 m 为 (int32_t)(value * (1 << DECIMAL_BITS))
         */
        fix32(float64_t value);
        /**
         * \brief 32 位有符号整数构造函数，将整数左移 DECIMAL_BITS（12 位）转换为 20.12 定点数
         * \param [in] value : 32 位整数输入，调试期通过 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 范围内
         */
        fix32(int32_t value);
        /**
         * \brief 64 位缩放整数构造函数，将 40.24 缩放格式整数舍入右移回 20.12 格式
         * \param [in] value : 40.24 缩放格式的 64 位整数（常为两个 fix32 原始值相乘的中间积），
         *                     调试期通过 T3D_ASSERT 校验在 [-8796093022208, 8796093022207] 范围内；
         *                     实际存入 m 为 (int32_t)((value + 2048) >> DECIMAL_BITS)
         */
        fix32(int64_t value);

        /**
         * \brief 原始定点值构造函数，直接写入底层定点数存储 m（不做移位与范围断言）
         * \param [in] value : 直接写入成员 m 的 32 位原始定点整数
         * \param [in] r : 占位区分参数，实现中未使用
         */
        fix32(int32_t value, int32_t r);

        /**
         * \brief 拷贝构造函数，直接复制另一个 fix32 的原始值 m
         * \param [in] value : 源 fix32 对象
         */
        fix32(const fix32 &value);
        
        /**
         * \brief 获取内部存储的 32 位定点数原始整型值（20.12 格式）
         * \return 返回只读副本 m
         */
        TPROPERTY(RTTRFuncName="value", RTTRFuncType="getter", "Description"="The value in fix32")
        int32_t mantissa() const;

        /**
         * \brief 获取内部存储的 32 位定点数原始整型值的可变引用（20.12 格式）
         * \return 返回 m 的非常量引用
         */
        int32_t &mantissa();

        /**
         * \brief 一元正号运算符，以当前原始值 m 直接构造新 fix32 对象
         * \return 返回与当前值相同的 fix32(m, 0) 副本
         */
        fix32 operator +() const;
        /**
         * \brief 一元负号运算符，以取反后的原始值 -m 直接构造新 fix32 对象（未处理最小值取反溢出）
         * \return 返回 fix32(-m, 0) 对象
         */
        fix32 operator -() const;

        /**
         * \brief 拷贝赋值运算符，直接复制另一个 fix32 的原始值 m
         * \param [in] value : 源 fix32 对象
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator =(const fix32 &value);

        /**
         * \brief 定点数加法赋值运算符，委托给二元 operator + 后再赋值
         * \param [in] value : 右侧加数 fix32 对象
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator +=(const fix32 &value);
        /**
         * \brief 定点数减法赋值运算符，委托给二元 operator - 后再赋值
         * \param [in] value : 右侧减数 fix32 对象
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator -=(const fix32 &value);
        /**
         * \brief 定点数乘法赋值运算符，委托给二元 operator * 后再赋值
         * \param [in] value : 右侧乘数 fix32 对象
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator *=(const fix32 &value);
        /**
         * \brief 定点数除法赋值运算符，委托给二元 operator / 后再赋值
         * \param [in] value : 右侧除数 fix32 对象
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator /=(const fix32 &value);

        /**
         * \brief 定点数加法运算符，直接对原始值 m 相加构造结果（无饱和钳位）
         * \param [in] fx : 左侧加数
         * \param [in] gx : 右侧加数
         * \return 调试期经 T3D_ASSERT 符号位溢出校验后，返回 fix32(fx.m + gx.m, 0)
         */
        friend fix32 operator +(const fix32 &fx, const fix32 &gx);
        /**
         * \brief 定点数减法运算符，直接对原始值 m 相减构造结果（无饱和钳位）
         * \param [in] fx : 被减数
         * \param [in] gx : 减数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix32(fx.m - gx.m, 0)
         */
        friend fix32 operator -(const fix32 &fx, const fix32 &gx);
        /**
         * \brief 定点数乘法运算符，先处理 0 与 1 快速路径，再用 64 位中间乘积舍入右移回 20.12 格式
         * \param [in] fx : 左侧乘数
         * \param [in] gx : 右侧乘数
         * \return 任一操作数 eq_0() 时返回 fix32::ZERO；fx.eq_1() 返回 gx，gx.eq_1() 返回 fx；
         *         否则计算 int64_t 乘积 fx.m * gx.m（调试期 T3D_ASSERT 校验在 [-8796093022208LL, 8796093022207LL] 内），
         *         经 fix32(int64_t) 执行 (value + 2048) >> DECIMAL_BITS 返回
         */
        friend fix32 operator *(const fix32 &fx, const fix32 &gx);
        /**
         * \brief 定点数除法运算符，含 0/1 快速路径及除零哨兵返回
         * \param [in] fx : 被除数
         * \param [in] gx : 除数
         * \return fx.eq_0() 返回 fix32::ZERO；gx.eq_1() 返回 fx；gx.eq_0() 固定返回 fix32::INF；
         *         否则将 (int64_t)fx.m 左移 DECIMAL_BITS（12 位）后除以 gx.m（整数截断），
         *         调试期经 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内，返回 fix32((int32_t)value, 0)
         */
        friend fix32 operator /(const fix32 &fx, const fix32 &gx);

        /**
         * \brief 相等比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m == gx.m 时返回 true，否则返回 false
         */
        friend bool operator ==(const fix32 &fx, const fix32 &gx);
        /**
         * \brief 不等比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m != gx.m 时返回 true，否则返回 false
         */
        friend bool operator !=(const fix32 &fx, const fix32 &gx);
        /**
         * \brief 大于等于比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m >= gx.m 时返回 true，否则返回 false
         */
        friend bool operator >=(const fix32 &fx, const fix32 &gx);
        /**
         * \brief 小于等于比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m <= gx.m 时返回 true，否则返回 false
         */
        friend bool operator <=(const fix32 &fx, const fix32 &gx);
        /**
         * \brief 大于比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m > gx.m 时返回 true，否则返回 false
         */
        friend bool operator >(const fix32 &fx, const fix32 &gx);
        /**
         * \brief 小于比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m < gx.m 时返回 true，否则返回 false
         */
        friend bool operator <(const fix32 &fx, const fix32 &gx);

        /**
         * \brief 整数赋值运算符，将 32 位整数左移 DECIMAL_BITS（12 位）后写入 m
         * \param [in] value : 32 位整数值，调试期通过 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator =(int32_t value);

        /**
         * \brief 定点数与整数加法赋值运算符，委托给 operator +(const fix32 &, int32_t) 后赋值
         * \param [in] value : 32 位整数加数
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator +=(int32_t value);
        /**
         * \brief 定点数与整数减法赋值运算符，委托给 operator -(const fix32 &, int32_t) 后赋值
         * \param [in] value : 32 位整数减数
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator -=(int32_t value);
        /**
         * \brief 定点数与整数乘法赋值运算符，委托给 operator *(const fix32 &, int32_t) 后赋值
         * \param [in] value : 32 位整数乘数
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator *=(int32_t value);
        /**
         * \brief 定点数与整数除法赋值运算符，委托给 operator /(const fix32 &, int32_t) 后赋值
         * \param [in] value : 32 位整数除数
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator /=(int32_t value);

        /**
         * \brief 定点数与整数加法运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 相加
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix32(fx.m + (value << DECIMAL_BITS), 0)
         */
        friend fix32 operator +(const fix32 &fx, int32_t value);
        /**
         * \brief 整数与定点数加法运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 相加
         * \param [in] value : 左侧 32 位整数
         * \param [in] fx : 右侧定点数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix32(fx.m + (value << DECIMAL_BITS), 0)
         */
        friend fix32 operator +(int32_t value, const fix32 &fx);
        /**
         * \brief 定点数减整数运算符，将整数左移 DECIMAL_BITS（12 位）后从 fx.m 中减去
         * \param [in] fx : 左侧定点数被减数
         * \param [in] value : 右侧 32 位整数减数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix32(fx.m - (value << DECIMAL_BITS), 0)
         */
        friend fix32 operator -(const fix32 &fx, int32_t value);
        /**
         * \brief 整数减定点数运算符，将整数左移 DECIMAL_BITS（12 位）后减去 fx.m
         * \param [in] value : 左侧 32 位整数被减数
         * \param [in] fx : 右侧定点数减数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix32((value << DECIMAL_BITS) - fx.m, 0)
         */
        friend fix32 operator -(int32_t value, const fix32 &fx);
        /**
         * \brief 定点数乘整数运算符，直接将原始值 fx.m 与整数 value 相乘
         * \param [in] fx : 左侧定点数乘数
         * \param [in] value : 右侧 32 位整数乘数
         * \return T3D_DEBUG 下通过 ((int64_t)fx.m * value) >> 44 断言高位全 0 或全 1（无溢出），返回 fix32(fx.m * value, 0)
         */
        friend fix32 operator *(const fix32 &fx, int32_t value);
        /**
         * \brief 整数乘定点数运算符，直接将整数 value 与原始值 fx.m 相乘
         * \param [in] value : 左侧 32 位整数乘数
         * \param [in] fx : 右侧定点数乘数
         * \return T3D_DEBUG 下通过 ((int64_t)fx.m * value) >> 44 断言高位全 0 或全 1（无溢出），返回 fix32(fx.m * value, 0)
         */
        friend fix32 operator *(int32_t value, const fix32 &fx);
        /**
         * \brief 定点数除以整数运算符，含范围断言与除零分支处理
         * \param [in] fx : 左侧定点数被除数
         * \param [in] value : 右侧 32 位整数除数，调试期通过 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return value == 0 时按 fx.lt_0() 返回 fix32::MINUSINF 或 fix32::INF；否则返回截断除法结果 fix32(fx.m / value, 0)
         */
        friend fix32 operator /(const fix32 &fx, int32_t value);
        /**
         * \brief 整数除以定点数运算符，将整数转为 20.12 后按原始值做截断除法
         * \param [in] value : 左侧 32 位整数被除数
         * \param [in] fx : 右侧定点数除数，调试期首先 T3D_ASSERT(fx.ne_0())
         * \return 若 fx.eq_0()（此时另 T3D_ASSERT(value == 0)），按 value < 0 返回 fix32::MINUSINF 或 fix32::INF；
         *         否则返回 fix32((int32_t)(((int64_t)value << DECIMAL_BITS) / fx.m), 0)
         */
        friend fix32 operator /(int32_t value, const fix32 &fx);

        /**
         * \brief 定点数与整数相等比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return fx.m == (value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator ==(const fix32 &fx, int32_t value);
        /**
         * \brief 整数与定点数相等比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \param [in] fx : 右侧定点数
         * \return fx.m == (value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator ==(int32_t value, const fix32 &fx);
        /**
         * \brief 定点数与整数不等比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return fx.m != (value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator !=(const fix32 &fx, int32_t value);
        /**
         * \brief 整数与定点数不等比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \param [in] fx : 右侧定点数
         * \return fx.m != (value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator !=(int32_t value, const fix32 &fx);
        /**
         * \brief 定点数与整数大于等于比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return fx.m >= (value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator >=(const fix32 &fx, int32_t value);
        /**
         * \brief 整数与定点数大于等于比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \param [in] fx : 右侧定点数
         * \return (value << DECIMAL_BITS) >= fx.m 时返回 true，否则返回 false
         */
        friend bool operator >=(int32_t value, const fix32 &fx);
        /**
         * \brief 定点数与整数小于等于比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return fx.m <= (value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator <=(const fix32 &fx, int32_t value);
        /**
         * \brief 整数与定点数小于等于比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \param [in] fx : 右侧定点数
         * \return (value << DECIMAL_BITS) <= fx.m 时返回 true，否则返回 false
         */
        friend bool operator <=(int32_t value, const fix32 &fx);
        /**
         * \brief 定点数与整数大于比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return fx.m > (value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator >(const fix32 &fx, int32_t value);
        /**
         * \brief 整数与定点数大于比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \param [in] fx : 右侧定点数
         * \return (value << DECIMAL_BITS) > fx.m 时返回 true，否则返回 false
         */
        friend bool operator >(int32_t value, const fix32 &fx);
        /**
         * \brief 定点数与整数小于比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return fx.m < (value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator <(const fix32 &fx, int32_t value);
        /**
         * \brief 整数与定点数小于比较运算符，将整数左移 DECIMAL_BITS（12 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数，调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \param [in] fx : 右侧定点数
         * \return (value << DECIMAL_BITS) < fx.m 时返回 true，否则返回 false
         */
        friend bool operator <(int32_t value, const fix32 &fx);

        /**
         * \brief 类型转换运算符，将原始值 m 算术右移 12 位取出整数部分
         * \return 返回 (m >> 12) 得到的 32 位有符号整数（等价于向下取整截断小数位）
         */
        operator int32_t() const;

        /**
         * \brief 单精度浮点数赋值运算符，缩放后截断写入 m
         * \param [in] value : 单精度浮点数输入，调试期 T3D_ASSERT 校验在 [MIN_FLOAT_VALUE, MAX_FLOAT_VALUE] 内；
         *                     写入 m 为 (int32_t)(value * (1 << DECIMAL_BITS))
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator =(float32_t value);

        /**
         * \brief 定点数与单精度浮点数加法赋值运算符，委托给 operator +(const fix32 &, float32_t) 后赋值
         * \param [in] value : 右侧单精度浮点数加数
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator +=(float32_t value);
        /**
         * \brief 定点数与单精度浮点数减法赋值运算符，委托给 operator -(const fix32 &, float32_t) 后赋值
         * \param [in] value : 右侧单精度浮点数减数
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator -=(float32_t value);
        /**
         * \brief 定点数与单精度浮点数乘法赋值运算符，委托给 operator *(const fix32 &, float32_t) 后赋值
         * \param [in] value : 右侧单精度浮点数乘数
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator *=(float32_t value);
        /**
         * \brief 定点数与单精度浮点数除法赋值运算符，委托给 operator /(const fix32 &, float32_t) 后赋值
         * \param [in] value : 右侧单精度浮点数除数
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator /=(float32_t value);

        /**
         * \brief 定点数与单精度浮点数加法运算符，将 value 转为 fix32(value) 后执行 fix32 加法
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数（经 fix32(value) 缩放截断）
         * \return 返回 fx + fix32(value) 的结果
         */
        friend fix32 operator +(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数加法运算符，将 value 转为 fix32(value) 后执行 fix32 加法
         * \param [in] value : 左侧单精度浮点数（经 fix32(value) 缩放截断）
         * \param [in] fx : 右侧定点数
         * \return 返回 fx + fix32(value) 的结果
         */
        friend fix32 operator +(float32_t value, const fix32 &fx);
        /**
         * \brief 定点数减单精度浮点数运算符，将 value 转为 fix32(value) 后执行 fix32 减法
         * \param [in] fx : 左侧定点数被减数
         * \param [in] value : 右侧单精度浮点数减数（经 fix32(value) 缩放截断）
         * \return 返回 fx - fix32(value) 的结果
         */
        friend fix32 operator -(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数减定点数运算符，将 value 转为 fix32(value) 后执行 fix32 减法
         * \param [in] value : 左侧单精度浮点数被减数（经 fix32(value) 缩放截断）
         * \param [in] fx : 右侧定点数减数
         * \return 返回 fix32(value) - fx 的结果
         */
        friend fix32 operator -(float32_t value, const fix32 &fx);
        /**
         * \brief 定点数乘单精度浮点数运算符，将 value 转为 fix32(value) 后执行 fix32 乘法
         * \param [in] fx : 左侧定点数乘数
         * \param [in] value : 右侧单精度浮点数乘数（经 fix32(value) 缩放截断）
         * \return 返回 fx * fix32(value) 的结果
         */
        friend fix32 operator *(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数乘定点数运算符，将 value 转为 fix32(value) 后执行 fix32 乘法
         * \param [in] value : 左侧单精度浮点数乘数（经 fix32(value) 缩放截断）
         * \param [in] fx : 右侧定点数乘数
         * \return 返回 fx * fix32(value) 的结果
         */
        friend fix32 operator *(float32_t value, const fix32 &fx);
        /**
         * \brief 定点数除以单精度浮点数运算符，将 value 转为 fix32(value) 后执行 fix32 除法
         * \param [in] fx : 左侧定点数被除数
         * \param [in] value : 右侧单精度浮点数除数（经 fix32(value) 缩放截断；转成 0 时触发 fix32 除零规则）
         * \return 返回 fx / fix32(value) 的结果
         */
        friend fix32 operator /(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数除以定点数运算符，将 value 转为 fix32(value) 后执行 fix32 除法
         * \param [in] value : 左侧单精度浮点数被除数（经 fix32(value) 缩放截断）
         * \param [in] fx : 右侧定点数除数（fx 为 0 时返回 fix32::INF）
         * \return 返回 fix32(value) / fx 的结果
         */
        friend fix32 operator /(float32_t value, const fix32 &fx);

        /**
         * \brief 定点数与单精度浮点数相等比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx == fix32(value) 时返回 true，否则返回 false
         */
        friend bool operator ==(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数相等比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fx == fix32(value) 时返回 true，否则返回 false
         */
        friend bool operator ==(float32_t value, const fix32 &fx);
        /**
         * \brief 定点数与单精度浮点数不等比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx != fix32(value) 时返回 true，否则返回 false
         */
        friend bool operator !=(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数不等比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fx != fix32(value) 时返回 true，否则返回 false
         */
        friend bool operator !=(float32_t value, const fix32 &fx);
        /**
         * \brief 定点数与单精度浮点数大于等于比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx >= fix32(value) 时返回 true，否则返回 false
         */
        friend bool operator >=(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数大于等于比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fix32(value) >= fx 时返回 true，否则返回 false
         */
        friend bool operator >=(float32_t value, const fix32 &fx);
        /**
         * \brief 定点数与单精度浮点数小于等于比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx <= fix32(value) 时返回 true，否则返回 false
         */
        friend bool operator <=(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数小于等于比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fix32(value) <= fx 时返回 true，否则返回 false
         */
        friend bool operator <=(float32_t value, const fix32 &fx);
        /**
         * \brief 定点数与单精度浮点数大于比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx > fix32(value) 时返回 true，否则返回 false
         */
        friend bool operator >(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数大于比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fix32(value) > fx 时返回 true，否则返回 false
         */
        friend bool operator >(float32_t value, const fix32 &fx);
        /**
         * \brief 定点数与单精度浮点数小于比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx < fix32(value) 时返回 true，否则返回 false
         */
        friend bool operator <(const fix32 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数小于比较运算符，将 value 转为 fix32(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fix32(value) < fx 时返回 true，否则返回 false
         */
        friend bool operator <(float32_t value, const fix32 &fx);
        
        /**
         * \brief 左移运算符，直接对内部原始值 a.m 左移 b 位（不做溢出检查）
         * \param [in] a : 待移位的定点数对象
         * \param [in] b : 左移位数，调试期通过 T3D_ASSERT(b >= 0) 校验非负
         * \return 返回以 (a.m << b) 为原始值构造的 fix32(a.m << b, 0)
         */
        friend fix32 operator <<(const fix32 &a, int32_t b);
        /**
         * \brief 右移运算符，直接对内部原始值 a.m 算术右移 b 位
         * \param [in] a : 待移位的定点数对象
         * \param [in] b : 右移位数，调试期通过 T3D_ASSERT(b >= 0) 校验非负
         * \return 返回以 (a.m >> b) 为原始值构造的 fix32(a.m >> b, 0)
         */
        friend fix32 operator >>(const fix32 &a, int32_t b);
        
        /**
         * \brief 左移赋值运算符，委托给 operator << 后再赋值给当前对象
         * \param [in] b : 左移位数（须非负）
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator <<=(int32_t b);
        /**
         * \brief 右移赋值运算符，委托给 operator >> 后再赋值给当前对象
         * \param [in] b : 右移位数（须非负）
         * \return 返回当前对象的引用（*this）
         */
        fix32 &operator >>=(int32_t b);

        /**
         * \brief 输出流插入运算符，将定点数转为 float32_t(val) 后写入输出流
         * \param [in,out] os : 目标输出流
         * \param [in] val : 待输出的 fix32 对象
         * \return 返回输出流引用 os
         */
        friend std::ostream &operator <<(std::ostream &os, const fix32 &val);
        /**
         * \brief 输入流提取运算符，从输入流读取 float32_t 并赋值转换为 fix32
         * \param [in,out] is : 源输入流
         * \param [out] val : 接收读取结果的 fix32 对象（内部经 operator =(float32_t) 转换）
         * \return 返回输入流引用 is
         */
        friend std::istream &operator >>(std::istream &is, fix32 &val);
        
        /**
         * \brief 类型转换运算符，将内部原始值 m 除以 2^DECIMAL_BITS（4096.0f）转为单精度浮点数
         * \return 返回 (float32_t)m / float32_t(1 << DECIMAL_BITS)
         */
        operator float32_t() const;

        /**
         * \brief 判断定点数是否等于 0
         * \return 原始值 m == 0 时返回 true，否则返回 false
         */
        bool eq_0() const;
        /**
         * \brief 判断定点数是否不等于 0
         * \return 原始值 m != 0 时返回 true，否则返回 false
         */
        bool ne_0() const;
        /**
         * \brief 判断定点数是否大于 0
         * \return 原始值 m > 0 时返回 true，否则返回 false
         */
        bool gt_0() const;
        /**
         * \brief 判断定点数是否大于等于 0
         * \return 原始值 m >= 0 时返回 true，否则返回 false
         */
        bool ge_0() const;
        /**
         * \brief 判断定点数是否小于 0
         * \return 原始值 m < 0 时返回 true，否则返回 false
         */
        bool lt_0() const;
        /**
         * \brief 判断定点数是否小于等于 0
         * \return 原始值 m <= 0 时返回 true，否则返回 false
         */
        bool le_0() const;
        /**
         * \brief 判断定点数是否等于 1
         * \return 原始值 m == (1 << DECIMAL_BITS)（即 4096）时返回 true，否则返回 false
         */
        bool eq_1() const;
        /**
         * \brief 判断定点数是否为正无穷大哨兵值
         * \return 原始值 m == 0x7FFFFFFF 时返回 true，否则返回 false
         */
        bool is_INF() const;
        /**
         * \brief 判断定点数是否为负无穷大哨兵值
         * \return 原始值 m 为 0x80000000 或 0x80000001 时返回 true，否则返回 false
         */
        bool is_MINUSINF() const;
        /**
         * \brief 判断定点数是否为纯整数（无小数部分）
         * \return 低 12 位小数位掩码 (m & ((1 << DECIMAL_BITS) - 1)) == 0 时返回 true，否则返回 false
         */
        bool is_integer() const;

        /**
         * \brief 类型转换运算符，将 20.12 原始值 m 转为 int64_t 并左移 DECIMAL_BITS（12 位）
         * \return 返回 ((int64_t)m << DECIMAL_BITS)，即 40.24 缩放格式整数（与 fix32(int64_t) 对应，非截断取整）
         */
        operator int64_t() const;

    private:
        /**
         * \brief 设置内部定点数原始值 m（通过 TPROPERTY 注册为属性 setter）
         * \param [in] _m : 新的 32 位定点数原始整型值，直接写入 m
         */
        TPROPERTY(RTTRFuncName="value", RTTRFuncType="setter", "Description"="The value in fix32")
        void setValue(int32_t _m) { m = _m; }
        
        /// 内部存储的 32 位有符号定点数原始值（20.12 格式，实际数值为 m / 2^12）
        int32_t m;
    };

    typedef fix32 fix32_t;
}

#include "T3DFix32.inl"


#endif  /*__T3D_FIX32_H__*/