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

#ifndef __T3D_META_PREFAB_H__
#define __T3D_META_PREFAB_H__


#include "T3DMeta.h"


namespace Tiny3D
{
#if defined(T3D_OS_DESKTOP)

    /**
     * \brief .tprefab 预制体资源的旁路元数据
     * \remarks 保存调用方传入的 UUID。MetaFSMonitor::generateFileMeta 传入对应 Prefab 的 UUID
     */
    TCLASS()
    class T3D_ENGINE_API MetaPrefab : public Meta
    {
        TRTTI_ENABLE(Meta)
        TRTTI_FRIEND

    public:
        /**
         * \brief 以给定 UUID 构造 MetaPrefab
         * \param [in] uuid : 写入本对象的 UUID
         * \return 新建的 MetaPrefab
         */
        static MetaPrefabPtr create(const UUID &uuid)
        {
            return T3D_NEW MetaPrefab(uuid);
        }

        /**
         * \brief 返回预制体元数据类型
         * \return Meta::kPrefab
         */
        Type getType() const override { return kPrefab; }

    protected:
        /// 默认构造，UUID 为 UUID::INVALID
        MetaPrefab() = default;

        /**
         * \brief 以指定 UUID 构造，并交给基类 Meta 保存
         * \param [in] uuid : 本元数据的 UUID
         */
        MetaPrefab(const UUID &uuid)
            : Meta(uuid)
        {
        }
    };

#endif
}


#endif    /*__T3D_META_PREFAB_H__*/
