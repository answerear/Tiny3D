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
#if defined(T3D_EDITOR)
    /**
     * \brief 对象 UUID 在引擎登记表中的只读状态（仅编辑器构建）
     */
    enum class ObjectRegistrationState : uint8_t
    {
        /// 未登记且不在待销毁队列，可用于指定身份创建或恢复
        kAvailable = 0,
        /// 已被活动实例登记占用
        kRegistered,
        /// 仍处于帧末延迟销毁队列，须等当前销毁完成后再复用该 UUID
        kWaitingDestroy,
    };
#endif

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
        friend class Scene;
        
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
     
    public:
#if defined(T3D_EDITOR)
        /**
         * \brief 查询指定组件 UUID 的登记状态（可用 / 已登记 / 待销毁）
         */
        static ObjectRegistrationState getRegistrationState(const UUID &uuid);

        /**
         * \brief 返回当前全局组件登记表中的条目数（只读诊断用）
         */
        static size_t getRegisteredCount();

        /**
         * \brief 本组件是否处于延迟登记暂存态（尚未进入 msComponents）
         */
        bool isRegistrationDeferred() const { return mDeferredRegistration; }
#endif

        /**
         * \brief 本组件是否以当前 UUID 精确登记在 msComponents 中
         */
        bool isRegisteredInstance() const;

        /**
         * \brief 最近一次登记尝试是否遇到同键异实例冲突
         */
        bool hasRegistrationConflict() const { return mRegistrationConflict; }
        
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
         * \brief 将本组件按当前 mUUID 登记到 msComponents，检查同键异实例冲突
         * \return 成功或同实例幂等返回 T3D_OK；无效 UUID 返回 T3D_ERR_INVALID_ID；同键异实例返回 T3D_ERR_DUPLICATED_ITEM
         */
        TResult registerComponent();

        /**
         * \brief 断开宿主，并按 mUUID 与实例指针校验后从 msComponents 移除
         * \remarks 将 mGameObject 置为 nullptr 后，仅当表项指向 this 才 erase。
         *          GameObject::destroyComponents 在 onDestroy 之后总会再调一次；未 Awake 的 Behaviour 会跳过 onDestroy，仍靠这里注销
         */
        void unregister();

        /**
         * \brief 反序列化完成后按当前 mUUID 把 this 插入 msComponents
         * \note 键已被其它实例占用时不覆盖，并标记冲突；处于延迟登记暂存态时跳过登记
         */
        void onPostLoad() override;

#if defined(T3D_EDITOR)
        /**
         * \brief 仅限本次工厂构造调用的延迟登记守卫（按目标 UUID 匹配，退出自动恢复）
         */
        class DeferredRegistrationScope
        {
        public:
            explicit DeferredRegistrationScope(const UUID &expectedUUID);
            ~DeferredRegistrationScope();
            DeferredRegistrationScope(const DeferredRegistrationScope &) = delete;
            DeferredRegistrationScope &operator=(const DeferredRegistrationScope &) = delete;

        private:
            UUID mExpectedUUID {UUID::INVALID};
            const UUID *mPrevExpected {nullptr};
        };

        /// 将暂存未登记的组件正式登记到 msComponents
        TResult commitDeferredRegistration();

        /// 批量提交失败时回滚本次刚登记的表项并恢复暂存态
        void rollbackDeferredRegistration();
#endif

    protected:
        /// 唯一 ID
        UUID    mUUID {UUID::INVALID};
        /// 组件级开关，通过 Enabled getter/setter 暴露给 RTTR / 序列化
        bool    mEnabled {true};
        /// 最近一次登记尝试是否检测到同键异实例冲突
        bool    mRegistrationConflict {false};
#if defined(T3D_EDITOR)
        /// 是否处于延迟登记暂存态
        bool    mDeferredRegistration {false};
#endif
        /// 宿主 GameObject；unregister 时置为 nullptr
        GameObjectPtr   mGameObject {nullptr};

        /// UUID 到 ComponentPtr 的哈希表，msComponents 使用该类型
        using Components = TUnorderedMap<UUID, ComponentPtr, UUIDHash, UUIDEqual>;
        
        /// 全局组件 UUID 注册表
        static Components msComponents;
    };
}


#endif  /*__T3D_COMPONENT_H__*/
