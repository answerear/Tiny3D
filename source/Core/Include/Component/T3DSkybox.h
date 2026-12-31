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

#ifndef __T3D_SKYBOX_H__
#define __T3D_SKYBOX_H__


#include "Component/T3DComponent.h"


namespace Tiny3D
{
    /**
     * \brief 提供天空盒材质的组件
     * \remarks 已启用且材质非空的相机 Skybox 优先；否则使用场景根节点上已启用的 Skybox，其材质仍可能为空。
     */
    TCLASS()
    class T3D_ENGINE_API Skybox : public Component
    {
        TRTTI_ENABLE(Component)
        TRTTI_FRIEND

    public:
        /**
         * \brief 创建 UUID 为新生成值的 Skybox
         * \return 新建实例的智能指针
         */
        static SkyboxPtr create();

        /// 析构函数体为空
        ~Skybox() override;

        /**
         * \brief enabled 开关对本组件有效
         * \return 恒返回 true
         * \remarks 解析天空盒时会跳过未启用的 Skybox
         */
        bool supportsEnabled() const override { return true; }

        /**
         * \brief 默认构造一个 Skybox，并拷贝当前实例的属性
         * \return cloneProperties 成功返回新组件；失败返回 nullptr
         */
        ComponentPtr clone() const override;

        /// 返回天空盒材质的 UUID
        TPROPERTY(RTTRFuncName="MaterialUUID", RTTRFuncType="getter")
        const UUID &getMaterialUUID() const { return mMaterialUUID; }

        /**
         * \brief 设置材质 UUID；与当前值不同时清空已缓存的材质
         * \param [in] uuid : 新的材质 UUID
         * \note UUID 未变化时不改动已缓存的材质。本函数不加载资源。
         */
        TPROPERTY(RTTRFuncName="MaterialUUID", RTTRFuncType="setter")
        void setMaterialUUID(const UUID &uuid);

        /// 返回已缓存的天空盒材质；未加载时为 nullptr
        Material *getMaterial() const { return mMaterial; }

        /**
         * \brief 设置天空盒材质，并把它的 UUID 写入材质 UUID
         * \param [in] material : 材质对象；为 nullptr 时把材质 UUID 设为 UUID::INVALID
         */
        void setMaterial(Material *material);

#if defined(T3D_EDITOR)
        /**
         * \brief 可检查地准备并切换天空盒材质；失败返回错误码且保留原材质不变
         */
        TResult prepareMaterial(const UUID &materialUUID, Archive *archive = nullptr);
#endif

    protected:
        /// 默认构造
        Skybox() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 转交给 Component 的组件标识
         */
        Skybox(const UUID &uuid);

        /**
         * \brief 拷贝材质 UUID 与材质指针
         * \param [in] src : 源组件，按 Skybox 静态转换后读取
         * \return 先调用 Component::cloneProperties，失败则返回其错误码，否则返回 T3D_OK
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 按材质 UUID 加载天空盒材质
         * \param [in] archive : 先传给 Component::onLoadResource，再传给 MaterialManager::loadMaterial
         * \remarks 已有材质但 UUID 与 mMaterialUUID 不一致时先清空。仅当材质为空且 UUID 不是 UUID::INVALID 时加载；失败则记错误日志并保持为空。
         */
        void onLoadResource(Archive *archive) override;

        /**
         * \brief 清空材质引用后转调 Component::onDestroy
         */
        void onDestroy() override;

    protected:
        /// 天空盒材质的 UUID
        UUID        mMaterialUUID {UUID::INVALID};
        /// 天空盒材质对象
        MaterialPtr mMaterial {nullptr};
    };
}


#endif  /*__T3D_SKYBOX_H__*/
