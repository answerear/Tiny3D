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


#ifndef __T3D_COMPONENT_H__
#define __T3D_COMPONENT_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Kernel/T3DGameObject.h"


namespace Tiny3D
{
    /**
     * \brief 挂在 GameObject 上的组件基类，保存 UUID 与 enabled，并提供生命周期与克隆入口
     * \remarks 带 UUID 的构造函数把 this 插入 msComponents；默认构造不插入。
     *          onPostLoad 再按当前 mUUID 插入。onDestroy 调用 unregister，清空宿主并从该表移除。
     *          析构函数体为空，本身不注销。
     */
    TCLASS()
    class T3D_ENGINE_API Component : public Object, public Noncopyable
    {
        friend class GameObject;
        
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
     
    public:
        // static void addComponent(Component *component);
        //
        // static void removeComponent(Component *component);
        //
        // static Component *getComponentByUUID(const UUID &uuid);
        
        /**
         * \brief 克隆本组件
         * \return 纯虚函数，返回值由派生类决定
         */
        virtual ComponentPtr clone() const = 0;

        /**
         * \brief 若本组件是 Behaviour 则返回对应指针
         * \return 基类返回 nullptr；Behaviour 覆写为返回 this
         */
        virtual Behaviour *asBehaviour() { return nullptr; }

        /// 返回 mUUID
        TPROPERTY(RTTRFuncName="UUID", RTTRFuncType="getter", "Description"="UUID value")
        const UUID &getUUID() const { return mUUID; }

        /// 返回 mEnabled
        TPROPERTY(RTTRFuncName="Enabled", RTTRFuncType="getter", "HIDE_IN_INSPECTOR")
        bool isEnabled() const { return mEnabled; }

        /// 将 enabled 开关设为给定值；基类只写 mEnabled
        TPROPERTY(RTTRFuncName="Enabled", RTTRFuncType="setter")
        virtual void setEnabled(bool enabled) { mEnabled = enabled; }

        /**
         * \brief enabled 开关是否作用于本组件
         * \return 基类返回 false
         * \remarks 返回 false 时 Inspector 不绘制 Enabled 勾选框，只留等宽占位
         */
        virtual bool supportsEnabled() const { return false; }

        /// 返回宿主 GameObject；未设置时为 nullptr
        GameObject *getGameObject() const { return mGameObject; }

        /**
         * \brief 设置宿主 GameObject
         * \param [in] gameObject : 新宿主，可为 nullptr；只写入 mGameObject
         */
        void setGameObject(GameObject *gameObject) { mGameObject = gameObject; }

        /// 进入运行态前的回调；基类函数体为空
        virtual void onStart();
        
        /// 每帧更新回调；基类函数体为空
        virtual void onUpdate();

        /**
         * \brief 加载关联资源的回调
         * \param [in] archive : 资源包；基类忽略该参数
         */
        virtual void onLoadResource(Archive *archive);

    protected:
        /// 默认构造：mUUID 保持 UUID::INVALID，不写入 msComponents
        Component() = default;
        
        /**
         * \brief 以指定 UUID 构造，并尝试把 this 插入 msComponents
         * \param [in] uuid : 写入 mUUID，同时作为登记键
         * \note 键已存在时 emplace 不覆盖原条目，本对象不会进入表中
         */
        Component(const UUID &uuid);

        /**
         * \brief 析构
         * \remarks 函数体为空，不调用 unregister，也不从 msComponents 移除
         */
        ~Component() override;

        /**
         * \brief 改写 mUUID
         * \param [in] uuid : 新的标识
         * \note 只改成员，不调整 msComponents 的键
         */
        TPROPERTY(RTTRFuncName="UUID", RTTRFuncType="setter", "Description"="UUID value")
        void setUUID(const UUID &uuid) { mUUID = uuid; }

        /**
         * \brief 从源组件拷贝 enabled 开关
         * \param [in] src : 源组件；为 nullptr 时不拷贝
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult cloneProperties(const Component * const src);

        /**
         * \brief 销毁回调
         * \remarks 基类只调用 unregister()
         */
        virtual void onDestroy();

        /**
         * \brief 断开宿主，并按 mUUID 从 msComponents 移除
         * \remarks 将 mGameObject 置为 nullptr 后 erase。GameObject::destroyComponents
         *          在 onDestroy 之后总会再调一次；未 Awake 的 Behaviour 会跳过 onDestroy，仍靠这里注销
         */
        void unregister();

        /**
         * \brief 反序列化完成后按当前 mUUID 把 this 插入 msComponents
         * \note 键已存在时 emplace 不覆盖原条目
         */
        void onPostLoad() override;

    protected:
        /// 唯一 ID
        UUID    mUUID {UUID::INVALID};
        /// 组件级开关，通过 Enabled getter/setter 暴露给 RTTR / 序列化
        bool    mEnabled {true};
        /// 宿主 GameObject；unregister 时置为 nullptr
        GameObjectPtr   mGameObject {nullptr};

        /// UUID 到 ComponentPtr 的哈希表，msComponents 使用该类型
        using Components = TUnorderedMap<UUID, ComponentPtr, UUIDHash, UUIDEqual>;
        
        /// 全局组件 UUID 注册表
        static Components msComponents;
    };
}


#endif  /*__T3D_COMPONENT_H__*/
