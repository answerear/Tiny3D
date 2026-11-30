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

#ifndef __T3D_BONE_H__
#define __T3D_BONE_H__


#include "Component/T3DComponent.h"


namespace Tiny3D
{
    /**
     * \brief 保存一份偏移矩阵的组件
     */
    TCLASS()
    class T3D_ENGINE_API Bone : public Component
    {
        TRTTI_ENABLE(Component)
        TRTTI_FRIEND

    public:
        /// 无效骨骼索引常量（0xFFFF）
        static const uint16_t kInvalidIndex;
        
        /**
         * \brief 用新生成的 UUID 构造 Bone
         * \return 指向新实例的 BonePtr
         */
        static BonePtr create();

        /// 默认析构
        ~Bone() override = default;
        
        /**
         * \brief 用 create() 新建 Bone 并拷贝属性
         * \return cloneProperties 成功时返回新组件；失败时返回 nullptr
         * \note 新实例在构造时已插入 msComponents。失败路径只清空局部 BonePtr，不从该表移除，对象仍被表持有
         */
        ComponentPtr clone() const override;
        
        /// 返回 mOffsetMatrix
        TPROPERTY(RTTRFuncName="OffsetMatrix", RTTRFuncType="getter")
        const Matrix4 &getOffsetMatrix() const
        {
            return mOffsetMatrix;
        }
        
        /// 将 mOffsetMatrix 设为 offsetMatrix
        TPROPERTY(RTTRFuncName="OffsetMatrix", RTTRFuncType="setter")
        void setOffsetMatrix(const Matrix4 &offsetMatrix)
        {
            mOffsetMatrix = offsetMatrix;
        }
        
    protected:
        /// 默认构造：不登记 msComponents，偏移矩阵按 Matrix4(false) 初始化为单位矩阵
        Bone() = default;
        
        /**
         * \brief 以指定 UUID 构造并登记到 msComponents
         * \param [in] uuid : 传给 Component 的构造函数
         * \remarks 函数体为空
         */
        Bone(const UUID &uuid);

        /**
         * \brief 拷贝 enabled，再把源对象的偏移矩阵写入 mOffsetMatrix
         * \param [in] src : 源组件；基类返回成功后 static_cast 为 Bone。为 nullptr 时会在转型后解引用
         * \return Component::cloneProperties 的结果；失败时不再拷贝矩阵
         */
        TResult cloneProperties(const Component * const src) override;
        
    protected:
        /// 骨骼偏移矩阵
        Matrix4 mOffsetMatrix {false};
    };
}


#endif    /*__T3D_BONE_H__*/
