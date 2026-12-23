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

#ifndef __T3D_RENDERABLE_H__
#define __T3D_RENDERABLE_H__


#include "Component/T3DComponent.h"
#include "Kernel/T3DConstant.h"

namespace Tiny3D
{
    class Bound;

    /**
     * \brief 可渲染组件基类，向渲染管线提供材质、图元和顶点/索引数据，并记录视锥剔除用的 Bound
     */
    TCLASS()
    class T3D_ENGINE_API Renderable : public Component
    {
        TRTTI_ENABLE(Component)
        TRTTI_FRIEND
        
    public:
        /// 默认析构
        ~Renderable() override = default;

        /**
         * \brief enabled 开关对本组件有效
         * \return 恒返回 true
         * \remarks 视锥剔除只把 isEnabled() 为 true 的 Renderable 提交给渲染管线
         */
        bool supportsEnabled() const override { return true; }

        /**
         * \brief 返回非合批绘制使用的材质
         * \return 材质指针；派生类尚未准备好时可能为 nullptr
         */
        virtual Material *getMaterial() = 0;

        /**
         * \brief 返回合批分组使用的材质
         * \return 本实现直接返回 getMaterial()，因而同样可能为 nullptr
         */
        virtual Material *getSharedMaterial() { return getMaterial(); }

        /**
         * \brief 返回提交绘制时使用的图元类型
         * \return 由派生类给出具体取值
         */
        virtual PrimitiveType getPrimitiveType() const = 0;

        /**
         * \brief 返回提交绘制时使用的顶点声明
         * \return 顶点声明指针；派生类没有可用数据时可能为 nullptr
         */
        virtual VertexDeclaration *getVertexDeclaration() const = 0;

        /**
         * \brief 返回提交绘制时使用的顶点缓冲
         * \return 顶点缓冲集合；派生类没有可用数据时可能返回空容器
         */
        virtual const VertexBuffers &getVertexBuffers() const = 0;

        /**
         * \brief 返回提交绘制时使用的索引缓冲
         * \return 索引缓冲指针；派生类没有可用数据时可能为 nullptr
         */
        virtual IndexBuffer *getIndexBuffer() const = 0;

        /**
         * \brief 返回各顶点流的 stride
         * \return stride 集合；派生类没有可用数据时可能返回空容器
         */
        virtual const VertexStrides &getVertexStrides() const = 0;

        /**
         * \brief 返回各顶点流的 offset
         * \return offset 集合；派生类没有可用数据时可能返回空容器
         */
        virtual const VertexOffsets &getVertexOffsets() const = 0;

        /// 返回非索引绘制在共享顶点缓冲中的起始顶点下标（默认 0）
        virtual uint32_t getVertexStart() const { return 0; }

        /// 返回非索引绘制的顶点数（0 表示使用整个顶点缓冲）
        virtual uint32_t getVertexCount() const { return 0; }

        /// 是否启用了动态有效顶点数覆盖
        virtual bool hasActiveVertexCount() const { return false; }

        /// 返回动态有效顶点数（仅在 hasActiveVertexCount() 为 true 时生效；为 0 时跳过绘制）
        virtual uint32_t getActiveVertexCount() const { return 0; }

        /// 是否启用了动态有效索引数覆盖
        virtual bool hasActiveIndexCount() const { return false; }

        /// 返回动态有效索引数（仅在 hasActiveIndexCount() 为 true 时生效；为 0 时跳过绘制）
        virtual uint32_t getActiveIndexCount() const { return 0; }

        /**
         * \brief 返回视锥剔除使用的 Bound
         * \return 已设置的 Bound；未设置时为 nullptr
         * \remarks 此指针为空时，视锥剔除改用宿主 GameObject 上的任一 Bound；仍为空则不剔除，直接提交渲染
         */
        Bound *getRenderBound() const { return mRenderBound; }

        /**
         * \brief 记录视锥剔除使用的 Bound
         * \param [in] bound : Bound 指针，可为 nullptr；本函数不取得所有权
         */
        void setRenderBound(Bound *bound) { mRenderBound = bound; }

        /// 返回该对象是否允许参与 GPU 遮挡剔除（默认 true）
        TPROPERTY(RTTRFuncName="OcclusionCullable", RTTRFuncType="getter")
        bool isOcclusionCullable() const { return mOcclusionCullable; }

        /// 设置该对象是否允许参与 GPU 遮挡剔除
        TPROPERTY(RTTRFuncName="OcclusionCullable", RTTRFuncType="setter")
        void setOcclusionCullable(bool cullable) { mOcclusionCullable = cullable; }
        
    protected:
        /// 默认构造，剔除包围体指针为空
        Renderable() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 转交给 Component 的组件标识
         */
        Renderable(const UUID &uuid);

    protected:
        /// 视锥剔除用包围体（不持有所有权，由 GameObject 组件表持有）
        Bound *mRenderBound {nullptr};
        /// 是否允许参与 GPU 遮挡剔除
        bool mOcclusionCullable {true};
    };
}


#endif  /*__T3D_RENDERABLE_H__*/
