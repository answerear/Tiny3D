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

#ifndef __T3D_SHADER_KEYWORD_H__
#define __T3D_SHADER_KEYWORD_H__


#include "T3DPrerequisites.h"


namespace Tiny3D
{
    /// ShaderKeyword 的宏名集合，元素为 String
    using Keys = TSet<String>;

    /**
     * \brief 一组着色器宏名，以及 generate() 据此写出的名称与 hash
     * \remarks 比较运算符只看 hash。addKeyword / removeKeyword 不更新 hash 与名称
     */
    TSTRUCT()
    struct T3D_ENGINE_API ShaderKeyword
    {
        TRTTI_FRIEND

    public:
        /// 默认构造的静态空关键字，hash 为 0，宏集合与名称为空
        static ShaderKeyword INVALID;

        /// 构造空关键字，hash 为 0，宏集合与名称为空
        ShaderKeyword();

        /**
         * \brief 拷贝构造
         * \param [in] other : 源对象
         * \remarks 只复制宏集合与 hash，不复制名称
         */
        ShaderKeyword(const ShaderKeyword &other);

        /**
         * \brief 移动构造
         * \param [in] other : 源对象
         * \remarks 移动宏集合并复制 hash。不移动名称，源对象的 hash 与名称保持原值
         */
        ShaderKeyword(ShaderKeyword &&other) noexcept;

        /// 默认析构
        virtual ~ShaderKeyword() = default;

        /// 返回 mName。该字段只由 generate() 写入，拷贝与移动不会带上它
        const String &getName() const { return mName; }

        /**
         * \brief 宏集合中是否有该名称
         * \param [in] keyword : 宏名
         * \return 集合中存在时返回 true
         */
        bool hasKey(const String &keyword) const;

        /// 返回 hash。未调用 generate() 时为 0；比较运算符使用该值
        TPROPERTY(RTTRFuncName = "HashCode", RTTRFuncType = "getter")
        uint32_t getHashCode() const { return mHashCode; }

        /// 返回宏名集合
        TPROPERTY(RTTRFuncName = "Keys", RTTRFuncType = "getter")
        const Keys &getKeys() const { return mKeys; }

        /**
         * \brief 向宏集合插入一个名称
         * \param [in] keyword : 宏名。已存在时集合不变
         * \return 调用成功返回 T3D_OK
         * \remarks 不更新名称与 hash
         */
        TResult addKeyword(const String &keyword);

        /**
         * \brief 从宏集合移除一个名称
         * \param [in] keyword : 宏名。不存在时集合不变
         * \return 调用成功返回 T3D_OK
         * \remarks 不更新名称与 hash
         */
        TResult removeKeyword(const String &keyword);

        /**
         * \brief 按当前宏集合生成名称与 hash
         * \return 调用成功返回 T3D_OK
         * \remarks 集合按 std::set 的顺序遍历。只有一个宏且它不是 "_" 时，名称就是该宏；
         *          否则每个不是 "_" 的宏都拼成 "-" 加宏名，多个宏时名称以 "-" 开头。
         *          "_" 会被跳过。hash 为 Hash::hash(名称)。空集合或只含 "_" 时名称为空串
         */
        TResult generate();

        /// hash 不同则返回 true
        bool operator !=(const ShaderKeyword &other) const;

        /// hash 相同则返回 true
        bool operator ==(const ShaderKeyword &other) const;

        /// 只比较 hash 是否更小
        bool operator <(const ShaderKeyword &other) const;

        /// 只比较 hash 是否更大
        bool operator >(const ShaderKeyword &other) const;

        /**
         * \brief 拷贝赋值宏集合与 hash
         * \param [in] other : 源对象
         * \return 自身引用
         * \remarks 不复制名称
         */
        ShaderKeyword &operator =(const ShaderKeyword &other);

        /**
         * \brief 移动赋值宏集合并复制 hash
         * \param [in] other : 源对象
         * \return 自身引用
         * \remarks 不移动名称，也不清除源对象的 hash 与名称
         */
        ShaderKeyword &operator =(ShaderKeyword &&other) noexcept;

    private:
        /// 直接写入 hash（RTTR setter），不重算名称
        TPROPERTY(RTTRFuncName="HashCode", RTTRFuncType="setter")
        void setHashCode(uint32_t hash)
        {
            mHashCode = hash;
        }

        /// 整体替换宏集合（RTTR setter），不重算名称与 hash
        TPROPERTY(RTTRFuncName="Keys", RTTRFuncType="setter")
        void setKeys(const Keys &keys)
        {
            mKeys = keys;
        }

    protected:
        /**
         * \brief 复制宏集合与 hash
         * \param [in] other : 源对象
         * \remarks 不复制 mName
         */
        void copy(const ShaderKeyword &other);

        /**
         * \brief 移动宏集合并复制 hash
         * \param [in] other : 源对象
         * \remarks 不移动 mName。源对象的 mHashCode 与 mName 保持原值
         */
        void move(ShaderKeyword &&other);

        /// generate() 或 setHashCode() 写入的 hash，默认 0。比较运算符只看它
        uint32_t    mHashCode {0};
        /// 宏名集合。addKeyword / removeKeyword 只改这里，不更新 hash 与名称
        Keys        mKeys {};
        /// generate() 写入的名称。拷贝与移动不复制该字段
        String      mName {};
    };
}


#endif    /*__T3D_SHADER_KEYWORD_H__*/
