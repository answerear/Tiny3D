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

#ifndef __T3D_FIX64_H__
#define __T3D_FIX64_H__

#include "T3DMathPrerequisites.h"
#include "T3DFix32.h"

namespace Tiny3D
{
    /**
     * \brief 64 位定点数结构体（40.24 有符号定点格式）
     * \remarks 内部以单个 int64_t 成员 m 存储定点数，高 40 位（INTEGER_BITS = 40，含符号位）为整数部分，
     *          低 24 位（DECIMAL_BITS = 24，缩放因子 2^24 = 16777216）为小数部分。
     *          可表示整数范围为 [MIN_INT_VALUE, MAX_INT_VALUE]（即 [-549755813888, 549755813887]）；
     *          算术与转换不做饱和钳位，边界与溢出检查仅在调试期通过 T3D_ASSERT 执行。
     */
    TSTRUCT()
    struct T3D_MATH_API fix64
    {
        TRTTI_FRIEND

    public:
        static const int32_t INTEGER_BITS;      ///< 整数部分位数，定义值为 40
        static const int32_t DECIMAL_BITS;      ///< 小数部分位数，定义值为 24

        static const int64_t MAX_INT_VALUE;     ///< 可表示的最大整数值，定义值为 549755813887LL
        static const int64_t MIN_INT_VALUE;     ///< 可表示的最小整数值，定义值为 -549755813888LL

        static const float32_t MAX_FLOAT_VALUE; ///< 转换允许的最大单精度浮点数值，定义值为 MAX_INT_VALUE * 1.0f（549755813887.0f）
        static const float32_t MIN_FLOAT_VALUE; ///< 转换允许的最小单精度浮点数值，定义值为 MIN_INT_VALUE * 1.0f（-549755813888.0f）

        static const fix64 ZERO;        ///< 零值常量，在 T3DFix64.cpp 中由 fix64(0) 初始化（m = 0）
        static const fix64 HALF;        ///< 0.5 常量，在 T3DFix64.cpp 中由 fix64(0.5f) 初始化
        static const fix64 ONE;         ///< 1.0 常量，在 T3DFix64.cpp 中由 fix64(1) 初始化
        static const fix64 MINUS_ONE;   ///< -1.0 常量，在 T3DFix64.cpp 中由 fix64(-1) 初始化
        static const fix64 INF;         ///< 正无穷大哨兵常量，在 T3DFix64.cpp 中由 fix64(0x7FFFFFFFFFFFFFFFLL, 0) 初始化
        static const fix64 MINUSINF;    ///< 负无穷大哨兵常量，在 T3DFix64.cpp 中由 fix64(0x8000000000000000LL, 0) 初始化
        static const fix64 EPSILON;     // fix64(16, 0);

        /// 默认构造函数，将内部定点数原始值 m 初始化为 0
        fix64();
        /**
         * \brief 由 32 位定点数构造 64 位定点数，经 float32_t 中转后按 40.24 格式缩放并截断
         * \param [in] fx : 源 fix32 对象；实现中先执行 (float32_t)fx，再将结果乘以 (1 << DECIMAL_BITS) 截断强转为 int64_t 存入 m
         */
        fix64(const fix32 &fx);
        /**
         * \brief 单精度浮点数构造函数，按 40.24 定点格式缩放并向零截断
         * \param [in] value : 单精度浮点数输入，调试期通过 T3D_ASSERT 校验在 [MIN_FLOAT_VALUE, MAX_FLOAT_VALUE] 范围内；
         *                     实际存入 m 为 (int64_t)(value * (1 << DECIMAL_BITS))
         */
        fix64(float32_t value);
        /**
         * \brief 双精度浮点数构造函数，按 40.24 定点格式缩放并向零截断
         * \param [in] value : 双精度浮点数输入，调试期通过 T3D_ASSERT 校验在 [MIN_FLOAT_VALUE, MAX_FLOAT_VALUE] 范围内；
         *                     实际存入 m 为 (int64_t)(value * (1 << DECIMAL_BITS))
         */
        fix64(float64_t value);
        /**
         * \brief 32 位有符号整数构造函数，转为 int64_t 后左移 DECIMAL_BITS（24 位）得到 40.24 定点数
         * \param [in] value : 32 位整数输入（实现中未做 T3D_ASSERT 范围校验）
         */
        fix64(int32_t value);
        /**
         * \brief 64 位有符号整数构造函数，将整数左移 DECIMAL_BITS（24 位）转换为 40.24 定点数
         * \param [in] value : 64 位整数输入，调试期通过 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 范围内
         */
        fix64(int64_t value);
        /**
         * \brief 原始定点值构造函数，直接写入底层定点数存储 m（不做移位与范围断言）
         * \param [in] value : 直接写入成员 m 的 64 位原始定点整数
         * \param [in] r : 占位区分参数，实现中未使用
         */
        fix64(int64_t value, int32_t r);
        /**
         * \brief 拷贝构造函数，直接复制另一个 fix64 的原始值 m
         * \param [in] value : 源 fix64 对象
         */
        fix64(const fix64 &value);
        
        /**
         * \brief 获取内部存储的 64 位定点数原始整型值（40.24 格式）
         * \return 返回只读副本 m
         */
        TPROPERTY(RTTRFuncName="value", RTTRFuncType="getter", "Description"="The value in fix64")
        int64_t mantissa() const;
        /**
         * \brief 获取内部存储的 64 位定点数原始整型值的可变引用（40.24 格式）
         * \return 返回 m 的非常量引用
         */
        int64_t &mantissa();

        /**
         * \brief 一元正号运算符，以当前原始值 m 直接构造新 fix64 对象
         * \return 返回与当前值相同的 fix64(m, 0) 副本
         */
        fix64 operator +() const;
        /**
         * \brief 一元负号运算符，以取反后的原始值 -m 直接构造新 fix64 对象（未处理最小值取反溢出）
         * \return 返回 fix64(-m, 0) 对象
         */
        fix64 operator -() const;

        /**
         * \brief 拷贝赋值运算符，直接复制另一个 fix64 的原始值 m
         * \param [in] value : 源 fix64 对象
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator =(const fix64 &value);

        /**
         * \brief 定点数加法赋值运算符，委托给二元 operator + 后再赋值
         * \param [in] value : 右侧加数 fix64 对象
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator +=(const fix64 &value);
        /**
         * \brief 定点数减法赋值运算符，委托给二元 operator - 后再赋值
         * \param [in] value : 右侧减数 fix64 对象
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator -=(const fix64 &value);
        /**
         * \brief 定点数乘法赋值运算符，委托给二元 operator * 后再赋值
         * \param [in] value : 右侧乘数 fix64 对象
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator *=(const fix64 &value);
        /**
         * \brief 定点数除法赋值运算符，委托给二元 operator / 后再赋值
         * \param [in] value : 右侧除数 fix64 对象
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator /=(const fix64 &value);

        /**
         * \brief 定点数加法运算符，直接对原始值 m 相加构造结果（无饱和钳位）
         * \param [in] fx : 左侧加数
         * \param [in] gx : 右侧加数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix64(fx.m + gx.m, 0)
         */
        friend fix64 operator +(const fix64 &fx, const fix64 &gx);
        /**
         * \brief 定点数减法运算符，直接对原始值 m 相减构造结果（无饱和钳位）
         * \param [in] fx : 被减数
         * \param [in] gx : 减数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix64(fx.m - gx.m, 0)
         */
        friend fix64 operator -(const fix64 &fx, const fix64 &gx);
        /**
         * \brief 定点数乘法运算符，先处理 0 与 1 快速路径，否则直接计算原始值 64 位乘积
         * \param [in] fx : 左侧乘数
         * \param [in] gx : 右侧乘数
         * \return 任一操作数 eq_0() 时返回 fix64::ZERO；fx.eq_1() 返回 gx，gx.eq_1() 返回 fx；
         *         否则计算 int64_t 乘积 fx.m * gx.m（未做右移 DECIMAL_BITS 缩放），
         *         调试期经 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内，返回 fix64(value, 0)
         */
        friend fix64 operator *(const fix64 &fx, const fix64 &gx);
        /**
         * \brief 定点数除法运算符，含 0/1 快速路径及除零哨兵返回
         * \param [in] fx : 被除数
         * \param [in] gx : 除数
         * \return fx.eq_0() 返回 fix64::ZERO；gx.eq_1() 返回 fx；gx.eq_0() 固定返回 fix64::INF；
         *         否则将 fx.m 左移 DECIMAL_BITS（24 位）后除以 gx.m（整数截断），
         *         调试期经 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内，返回 fix64(value, 0)
         */
        friend fix64 operator /(const fix64 &fx, const fix64 &gx);

        /**
         * \brief 相等比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m == gx.m 时返回 true，否则返回 false
         */
        friend bool operator ==(const fix64 &fx, const fix64 &gx);
        /**
         * \brief 不等比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m != gx.m 时返回 true，否则返回 false
         */
        friend bool operator !=(const fix64 &fx, const fix64 &gx);
        /**
         * \brief 大于等于比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m >= gx.m 时返回 true，否则返回 false
         */
        friend bool operator >=(const fix64 &fx, const fix64 &gx);
        /**
         * \brief 小于等于比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m <= gx.m 时返回 true，否则返回 false
         */
        friend bool operator <=(const fix64 &fx, const fix64 &gx);
        /**
         * \brief 大于比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m > gx.m 时返回 true，否则返回 false
         */
        friend bool operator >(const fix64 &fx, const fix64 &gx);
        /**
         * \brief 小于比较运算符，直接比较两者的原始定点值 m
         * \param [in] fx : 左侧比较对象
         * \param [in] gx : 右侧比较对象
         * \return fx.m < gx.m 时返回 true，否则返回 false
         */
        friend bool operator <(const fix64 &fx, const fix64 &gx);

        /**
         * \brief 整数赋值运算符，将 32 位整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后写入 m
         * \param [in] value : 32 位整数值，转为 int64_t 后调试期通过 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator =(int32_t value);

        /**
         * \brief 定点数与整数加法赋值运算符，委托给 operator +(const fix64 &, int32_t) 后赋值
         * \param [in] value : 32 位整数加数
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator +=(int32_t value);
        /**
         * \brief 定点数与整数减法赋值运算符，委托给 operator -(const fix64 &, int32_t) 后赋值
         * \param [in] value : 32 位整数减数
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator -=(int32_t value);
        /**
         * \brief 定点数与整数乘法赋值运算符，委托给 operator *(const fix64 &, int32_t) 后赋值
         * \param [in] value : 32 位整数乘数
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator *=(int32_t value);
        /**
         * \brief 定点数与整数除法赋值运算符，委托给 operator /(const fix64 &, int32_t) 后赋值
         * \param [in] value : 32 位整数除数
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator /=(int32_t value);

        /**
         * \brief 定点数与整数加法运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 相加
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix64(fx.m + ((int64_t)value << DECIMAL_BITS), 0)
         */
        friend fix64 operator +(const fix64 &fx, int32_t value);
        /**
         * \brief 整数与定点数加法运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 相加
         * \param [in] value : 左侧 32 位整数
         * \param [in] fx : 右侧定点数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix64(fx.m + ((int64_t)value << DECIMAL_BITS), 0)
         */
        friend fix64 operator +(int32_t value, const fix64 &fx);
        /**
         * \brief 定点数减整数运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后从 fx.m 中减去
         * \param [in] fx : 左侧定点数被减数
         * \param [in] value : 右侧 32 位整数减数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix64(fx.m - ((int64_t)value << DECIMAL_BITS), 0)
         */
        friend fix64 operator -(const fix64 &fx, int32_t value);
        /**
         * \brief 整数减定点数运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后减去 fx.m
         * \param [in] value : 左侧 32 位整数被减数
         * \param [in] fx : 右侧定点数减数
         * \return 调试期经 T3D_ASSERT 符号位校验后，返回 fix64(((int64_t)value << DECIMAL_BITS) - fx.m, 0)
         */
        friend fix64 operator -(int32_t value, const fix64 &fx);
        /**
         * \brief 定点数乘整数运算符，直接将原始值 fx.m 与整数 value 相乘（无溢出校验）
         * \param [in] fx : 左侧定点数乘数
         * \param [in] value : 右侧 32 位整数乘数
         * \return 返回 fix64(fx.m * value, 0)
         */
        friend fix64 operator *(const fix64 &fx, int32_t value);
        /**
         * \brief 整数乘定点数运算符，直接将原始值 fx.m 与整数 value 相乘（无溢出校验）
         * \param [in] value : 左侧 32 位整数乘数
         * \param [in] fx : 右侧定点数乘数
         * \return 返回 fix64(fx.m * value, 0)
         */
        friend fix64 operator *(int32_t value, const fix64 &fx);
        /**
         * \brief 定点数除以整数运算符，含范围断言与除零分支处理
         * \param [in] fx : 左侧定点数被除数
         * \param [in] value : 右侧 32 位整数除数，调试期通过 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内
         * \return value == 0 时按 fx.lt_0() 返回 fix64::MINUSINF 或 fix64::INF；否则返回截断除法结果 fix64(fx.m / value, 0)
         */
        friend fix64 operator /(const fix64 &fx, int32_t value);
        /**
         * \brief 整数除以定点数运算符，将整数转为 40.24 后按原始值做截断除法
         * \param [in] value : 左侧 32 位整数被除数
         * \param [in] fx : 右侧定点数除数，调试期首先 T3D_ASSERT(fx.ne_0())
         * \return 若 fx.eq_0()（此时另 T3D_ASSERT(value == 0)），按 value < 0 返回 fix64::MINUSINF 或 fix64::INF；
         *         否则返回 fix64(((int64_t)value << DECIMAL_BITS) / fx.m, 0)
         */
        friend fix64 operator /(int32_t value, const fix64 &fx);

        /**
         * \brief 定点数与整数相等比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \return fx.m == ((int64_t)value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator ==(const fix64 &fx, int32_t value);
        /**
         * \brief 整数与定点数相等比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \param [in] fx : 右侧定点数
         * \return fx.m == ((int64_t)value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator ==(int32_t value, const fix64 &fx);
        /**
         * \brief 定点数与整数不等比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \return fx.m != ((int64_t)value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator !=(const fix64 &fx, int32_t value);
        /**
         * \brief 整数与定点数不等比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \param [in] fx : 右侧定点数
         * \return fx.m != ((int64_t)value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator !=(int32_t value, const fix64 &fx);
        /**
         * \brief 定点数与整数大于等于比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \return fx.m >= ((int64_t)value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator >=(const fix64 &fx, int32_t value);
        /**
         * \brief 整数与定点数大于等于比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \param [in] fx : 右侧定点数
         * \return ((int64_t)value << DECIMAL_BITS) >= fx.m 时返回 true，否则返回 false
         */
        friend bool operator >=(int32_t value, const fix64 &fx);
        /**
         * \brief 定点数与整数小于等于比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \return fx.m <= ((int64_t)value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator <=(const fix64 &fx, int32_t value);
        /**
         * \brief 整数与定点数小于等于比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \param [in] fx : 右侧定点数
         * \return ((int64_t)value << DECIMAL_BITS) <= fx.m 时返回 true，否则返回 false
         */
        friend bool operator <=(int32_t value, const fix64 &fx);
        /**
         * \brief 定点数与整数大于比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \return fx.m > ((int64_t)value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator >(const fix64 &fx, int32_t value);
        /**
         * \brief 整数与定点数大于比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \param [in] fx : 右侧定点数
         * \return ((int64_t)value << DECIMAL_BITS) > fx.m 时返回 true，否则返回 false
         */
        friend bool operator >(int32_t value, const fix64 &fx);
        /**
         * \brief 定点数与整数小于比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \return fx.m < ((int64_t)value << DECIMAL_BITS) 时返回 true，否则返回 false
         */
        friend bool operator <(const fix64 &fx, int32_t value);
        /**
         * \brief 整数与定点数小于比较运算符，将整数转为 int64_t 并左移 DECIMAL_BITS（24 位）后与 fx.m 比较
         * \param [in] value : 左侧 32 位整数（转 int64_t 后调试期 T3D_ASSERT 校验在 [MIN_INT_VALUE, MAX_INT_VALUE] 内）
         * \param [in] fx : 右侧定点数
         * \return ((int64_t)value << DECIMAL_BITS) < fx.m 时返回 true，否则返回 false
         */
        friend bool operator <(int32_t value, const fix64 &fx);

        /**
         * \brief 类型转换运算符，将原始值 m 算术右移 DECIMAL_BITS（24 位）并截断为 int32_t
         * \return 返回 (int32_t)(m >> DECIMAL_BITS)
         */
        operator int32_t() const;

        /**
         * \brief 单精度浮点数赋值运算符，缩放后截断写入 m
         * \param [in] value : 单精度浮点数输入，调试期 T3D_ASSERT 校验 value <= MAX_INT_VALUE && value >= MIN_INT_VALUE；
         *                     写入 m 为 (int64_t)(value * (1 << DECIMAL_BITS))
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator =(float32_t value);

        /**
         * \brief 定点数与单精度浮点数加法赋值运算符，委托给 operator +(const fix64 &, float32_t) 后赋值
         * \param [in] value : 右侧单精度浮点数加数
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator +=(float32_t value);
        /**
         * \brief 定点数与单精度浮点数减法赋值运算符，委托给 operator -(const fix64 &, float32_t) 后赋值
         * \param [in] value : 右侧单精度浮点数减数
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator -=(float32_t value);
        /**
         * \brief 定点数与单精度浮点数乘法赋值运算符，委托给 operator *(const fix64 &, float32_t) 后赋值
         * \param [in] value : 右侧单精度浮点数乘数
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator *=(float32_t value);
        /**
         * \brief 定点数与单精度浮点数除法赋值运算符，委托给 operator /(const fix64 &, float32_t) 后赋值
         * \param [in] value : 右侧单精度浮点数除数
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator /=(float32_t value);

        /**
         * \brief 定点数与单精度浮点数加法运算符，将 value 转为 fix64(value) 后执行 fix64 加法
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数（经 fix64(value) 缩放截断）
         * \return 返回 fx + fix64(value) 的结果
         */
        friend fix64 operator +(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数加法运算符，将 value 转为 fix64(value) 后执行 fix64 加法
         * \param [in] value : 左侧单精度浮点数（经 fix64(value) 缩放截断）
         * \param [in] fx : 右侧定点数
         * \return 返回 fx + fix64(value) 的结果
         */
        friend fix64 operator +(float32_t value, const fix64 &fx);
        /**
         * \brief 定点数减单精度浮点数运算符，将 value 转为 fix64(value) 后执行 fix64 减法
         * \param [in] fx : 左侧定点数被减数
         * \param [in] value : 右侧单精度浮点数减数（经 fix64(value) 缩放截断）
         * \return 返回 fx - fix64(value) 的结果
         */
        friend fix64 operator -(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数减定点数运算符，将 value 转为 fix64(value) 后执行 fix64 减法
         * \param [in] value : 左侧单精度浮点数被减数（经 fix64(value) 缩放截断）
         * \param [in] fx : 右侧定点数减数
         * \return 返回 fix64(value) - fx 的结果
         */
        friend fix64 operator -(float32_t value, const fix64 &fx);
        /**
         * \brief 定点数乘单精度浮点数运算符，将 value 转为 fix64(value) 后执行 fix64 乘法
         * \param [in] fx : 左侧定点数乘数
         * \param [in] value : 右侧单精度浮点数乘数（经 fix64(value) 缩放截断）
         * \return 返回 fx * fix64(value) 的结果
         */
        friend fix64 operator *(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数乘定点数运算符，将 value 转为 fix64(value) 后执行 fix64 乘法
         * \param [in] value : 左侧单精度浮点数乘数（经 fix64(value) 缩放截断）
         * \param [in] fx : 右侧定点数乘数
         * \return 返回 fx * fix64(value) 的结果
         */
        friend fix64 operator *(float32_t value, const fix64 &fx);
        /**
         * \brief 定点数除以单精度浮点数运算符，将 value 转为 fix64(value) 后执行 fix64 除法
         * \param [in] fx : 左侧定点数被除数
         * \param [in] value : 右侧单精度浮点数除数（经 fix64(value) 缩放截断；转成 0 时触发 fix64 除零规则）
         * \return 返回 fx / fix64(value) 的结果
         */
        friend fix64 operator /(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数除以定点数运算符，将 value 转为 fix64(value) 后执行 fix64 除法
         * \param [in] value : 左侧单精度浮点数被除数（经 fix64(value) 缩放截断）
         * \param [in] fx : 右侧定点数除数（fx 为 0 时返回 fix64::INF）
         * \return 返回 fix64(value) / fx 的结果
         */
        friend fix64 operator /(float32_t value, const fix64 &fx);

        /**
         * \brief 定点数与单精度浮点数相等比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx == fix64(value) 时返回 true，否则返回 false
         */
        friend bool operator ==(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数相等比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fx == fix64(value) 时返回 true，否则返回 false
         */
        friend bool operator ==(float32_t value, const fix64 &fx);
        /**
         * \brief 定点数与单精度浮点数不等比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx != fix64(value) 时返回 true，否则返回 false
         */
        friend bool operator !=(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数不等比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fx != fix64(value) 时返回 true，否则返回 false
         */
        friend bool operator !=(float32_t value, const fix64 &fx);
        /**
         * \brief 定点数与单精度浮点数大于等于比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx >= fix64(value) 时返回 true，否则返回 false
         */
        friend bool operator >=(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数大于等于比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fix64(value) >= fx 时返回 true，否则返回 false
         */
        friend bool operator >=(float32_t value, const fix64 &fx);
        /**
         * \brief 定点数与单精度浮点数小于等于比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx <= fix64(value) 时返回 true，否则返回 false
         */
        friend bool operator <=(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数小于等于比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fix64(value) <= fx 时返回 true，否则返回 false
         */
        friend bool operator <=(float32_t value, const fix64 &fx);
        /**
         * \brief 定点数与单精度浮点数大于比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx > fix64(value) 时返回 true，否则返回 false
         */
        friend bool operator >(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数大于比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fix64(value) > fx 时返回 true，否则返回 false
         */
        friend bool operator >(float32_t value, const fix64 &fx);
        /**
         * \brief 定点数与单精度浮点数小于比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] fx : 左侧定点数
         * \param [in] value : 右侧单精度浮点数
         * \return fx < fix64(value) 时返回 true，否则返回 false
         */
        friend bool operator <(const fix64 &fx, float32_t value);
        /**
         * \brief 单精度浮点数与定点数小于比较运算符，将 value 转为 fix64(value) 后比较原始值
         * \param [in] value : 左侧单精度浮点数
         * \param [in] fx : 右侧定点数
         * \return fix64(value) < fx 时返回 true，否则返回 false
         */
        friend bool operator <(float32_t value, const fix64 &fx);

        /**
         * \brief 类型转换运算符，将内部原始值 m 除以 16777216.0f（2^24）转为单精度浮点数
         * \return 返回 (float32_t)m / 16777216.0f
         */
        operator float32_t() const;

        /**
         * \brief 左移运算符，直接对内部原始值 a.m 左移 b 位（不做溢出检查）
         * \param [in] a : 待移位的定点数对象
         * \param [in] b : 左移位数，调试期通过 T3D_ASSERT(b >= 0) 校验非负
         * \return 返回以 (a.m << b) 为原始值构造的 fix64(a.m << b, 0)
         */
        friend fix64 operator <<(const fix64 &a, int32_t b);
        /**
         * \brief 右移运算符，直接对内部原始值 a.m 算术右移 b 位
         * \param [in] a : 待移位的定点数对象
         * \param [in] b : 右移位数，调试期通过 T3D_ASSERT(b >= 0) 校验非负
         * \return 返回以 (a.m >> b) 为原始值构造的 fix64(a.m >> b, 0)
         */
        friend fix64 operator >> (const fix64 &a, int32_t b);

        /**
         * \brief 左移赋值运算符，委托给 operator << 后再赋值给当前对象
         * \param [in] b : 左移位数（须非负）
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator <<=(int32_t b);
        /**
         * \brief 右移赋值运算符，委托给 operator >> 后再赋值给当前对象
         * \param [in] b : 右移位数（须非负）
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator >>=(int32_t b);

        /**
         * \brief 输出流插入运算符，将定点数转为 float32_t(val) 后写入输出流
         * \param [in,out] os : 目标输出流
         * \param [in] val : 待输出的 fix64 对象
         * \return 返回输出流引用 os
         */
        friend std::ostream &operator <<(std::ostream &os, const fix64 &val);
        /**
         * \brief 输入流提取运算符，从输入流读取 float32_t 并赋值转换为 fix64
         * \param [in,out] is : 源输入流
         * \param [out] val : 接收读取结果的 fix64 对象（内部经 operator =(float32_t) 转换）
         * \return 返回输入流引用 is
         */
        friend std::istream &operator >>(std::istream &is, fix64 &val);
        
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
         * \return 原始值 m == (1LL << DECIMAL_BITS)（即 16777216）时返回 true，否则返回 false
         */
        bool eq_1() const;
        /**
         * \brief 判断定点数是否为正无穷大哨兵值
         * \return 原始值 m == 0x7FFFFFFFFFFFFFFFLL 时返回 true，否则返回 false
         */
        bool is_INF() const;
        /**
         * \brief 判断定点数是否为负无穷大哨兵值
         * \return 原始值 m 为 0x8000000000000000LL 或 0x800000000000001LL 时返回 true，否则返回 false
         */
        bool is_MINUSINF() const;
        /**
         * \brief 判断定点数是否为纯整数（无小数部分）
         * \return 低 24 位小数位掩码 (m & ((1 << DECIMAL_BITS) - 1)) == 0 时返回 true，否则返回 false
         */
        bool is_integer() const;

        /**
         * \brief 类型转换运算符，将内部原始值 m 左移 DECIMAL_BITS（24 位）返回
         * \return 返回 (m << DECIMAL_BITS)（直接按 64 位整数左移缩放，未做溢出检查与截断取整）
         */
        operator int64_t() const;

        /**
         * \brief 由 fix32 赋值转换为 fix64，经 float32_t 中转后按 40.24 格式缩放并截断
         * \param [in] fx : 源 fix32 对象；先转为 (float32_t)fx，再乘以 (1 << DECIMAL_BITS) 截断强转为 int64_t 写入 m
         * \return 返回当前对象的引用（*this）
         */
        fix64 &operator =(const fix32 &fx);
        /**
         * \brief 类型转换运算符，将当前 fix64 经单精度浮点数转换为 fix32
         * \return 先计算 (float32_t)m / 16777216.0f，再以该浮点值调用 fix32(value) 构造返回
         */
        operator fix32() const;

    private:
        /**
         * \brief 设置内部定点数原始值 m（通过 TPROPERTY 注册为属性 setter）
         * \param [in] _m : 新的 64 位定点数原始整型值，直接写入 m
         */
        TPROPERTY(RTTRFuncName="value", RTTRFuncType="setter", "Description"="The value in fix64")
        void setValue(int64_t _m) { m = _m; }
        
        /// 内部存储的 64 位有符号定点数原始值（40.24 格式，实际数值为 m / 2^24）
        int64_t	m;
    };

    typedef fix64 fix64_t;
}

#include "T3DFix64.inl"


#endif  /*__T3D_FIX64_H__*/