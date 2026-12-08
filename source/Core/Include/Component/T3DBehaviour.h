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

#ifndef __T3D_BEHAVIOUR_H__
#define __T3D_BEHAVIOUR_H__


#include "Component/T3DComponent.h"


namespace Tiny3D
{
    /**
     * \brief 脚本组件基类：在 Component 上增加 enabled 运行态和一组空回调
     * \remarks setEnabled 在值变化后调用 refreshActiveState。Awake、Enable、Start、Disable
     *          由 invoke* 触发，GameObject 与 Scene 负责调用这些入口。clone() 用 RTTR 按最派生类型创建实例。
     *          帧内时序约定：相机位姿（Transform3D）与投影参数应在 onUpdate() / onLateUpdate() 中修改；
     *          CameraBehaviour::onPreRender() 在剔除（cull）之后执行，仅用于视口、清屏等渲染参数调整，
     *          在 onPreRender() 中移动相机将导致本帧视锥剔除结果滞后一帧。
     */
    TCLASS()
    class T3D_ENGINE_API Behaviour : public Component
    {
        friend class GameObject;
        friend class Scene;

        TRTTI_ENABLE(Component)
        TRTTI_FRIEND

    public:
        /// 析构；函数体为空
        ~Behaviour() override;

        /**
         * \brief 返回自身，表明本组件是 Behaviour
         * \return 恒为 this
         */
        Behaviour *asBehaviour() override { return this; }

        /**
         * \brief 若本组件是相机后处理效果则返回对应指针
         * \return 基类返回 nullptr；CameraEffectBehaviour 覆写为返回 this
         */
        virtual CameraEffectBehaviour *asCameraEffectBehaviour() { return nullptr; }

        /**
         * \brief 修改 enabled；值变化后调用 refreshActiveState
         * \param [in] enabled : 新开关；与 mEnabled 相同时立即返回
         * \remarks 先调用 Component::setEnabled。未 Awake 时 refreshActiveState 直接返回，不调用 onEnable / onDisable
         */
        void setEnabled(bool enabled) override;

        /**
         * \brief 本组件使用 enabled 开关
         * \return 返回 true
         */
        bool supportsEnabled() const override { return true; }

        /**
         * \brief 宿主存在、在层级中激活且本组件 enabled
         * \return getGameObject() 非空、其 isActiveInHierarchy() 为真且 mEnabled 为真时返回 true
         * \note 不查看 mAwaked 或 mActiveState
         */
        bool isActiveAndEnabled() const;

        /**
         * \brief 是否允许在非播放态执行脚本生命周期与更新
         * \return 基类返回 false
         * \remarks GameObject 在非播放态仍用该返回值决定是否 Awake，以及本帧是否调用 onUpdate、onLateUpdate、onFixedUpdate
         */
        virtual bool executeInEditMode() const { return false; }

        /**
         * \brief 按运行时最派生类型创建新 Behaviour，并拷贝属性
         * \return RTTR 以新生成的 UUID 创建成功，且 cloneProperties 成功时返回新实例；转换失败、指针为空或 cloneProperties 失败时返回 nullptr
         */
        ComponentPtr clone() const override;

    protected:
        /// 默认构造：UUID 保持无效，mAwaked、mStarted、mActiveState 均为 false
        Behaviour() = default;

        /**
         * \brief 以指定 UUID 构造并登记到 msComponents
         * \param [in] uuid : 传给 Component 的构造函数
         * \remarks 函数体为空；三个生命周期标志保持 false
         */
        explicit Behaviour(const UUID &uuid);

        /**
         * \brief Awake 回调
         * \remarks 基类函数体为空。invokeAwake 在首次调用时先把 mAwaked 置真再进入本函数
         */
        virtual void onAwake();

        /**
         * \brief 进入可执行态时的回调
         * \remarks 基类函数体为空。invokeEnable 在 mActiveState 仍为 false 时先置真再进入本函数
         */
        virtual void onEnable();

        // onStart() 继承自 Component，本类不覆写。invokeStart 首次调用时转调它。
        // 有当前 Scene 时 GameObject 将其放入 pending-start，由 Agent::update 在场景更新前 flush；无 Scene 时 Awake 路径里立即 invokeStart。
        // onUpdate() 继承自 Component，本类不覆写，签名没有时间参数。

        /**
         * \brief Update 之后的回调
         * \remarks 基类函数体为空。GameObject::onLateUpdate 只对 behaviourExecutable 为真的 Behaviour 调用
         */
        virtual void onLateUpdate();

        /**
         * \brief 固定步长回调
         * \remarks 基类函数体为空。Agent::update 在 flushPendingStart 之后按 Time::stepFixed 调用 Scene::fixedUpdate；GameObject 只对 behaviourExecutable 为真的 Behaviour 调用本函数
         */
        virtual void onFixedUpdate();

        /**
         * \brief 离开可执行态时的回调
         * \remarks 基类函数体为空。invokeDisable 在 mActiveState 为 true 时先将其清为 false 再进入本函数
         */
        virtual void onDisable();

        // onDestroy() 继承自 Component。GameObject::destroyComponents 在 Agent::endFrame 与关闭流程中调用；未 Awake 的 Behaviour 会跳过 onDestroy。

        /**
         * \brief 拷贝 enabled，再用 RTTR 把源对象的可写属性写入本对象
         * \param [in] src : 源组件
         * \return 调用成功返回 T3D_OK；Component::cloneProperties 失败时返回其结果；src 为 nullptr 时返回 T3D_ERR_INVALID_POINTER
         * \remarks 跳过名为 UUID 的属性与只读属性。仅当 get_value 的结果有效时才 set_value
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 若尚未 Awake，则先把 mAwaked 置真，再调用 onAwake
         */
        void invokeAwake();

        /**
         * \brief 若 mActiveState 为 false，则先将其置真，再调用 onEnable
         */
        void invokeEnable();

        /**
         * \brief 若尚未 Start，则先把 mStarted 置真，再调用 onStart
         */
        void invokeStart();

        /**
         * \brief 若 mActiveState 为 true，则先将其清为 false，再调用 onDisable
         */
        void invokeDisable();

        /**
         * \brief 按 isActiveAndEnabled 与 mActiveState 的差异补发 Enable 或 Disable
         * \remarks mAwaked 为 false 时直接返回。应进入运行态且尚未标记时调用 invokeEnable；应退出且当前已标记时调用 invokeDisable
         */
        void refreshActiveState();

        /// mAwaked 是否已为 true
        bool wasAwaked() const { return mAwaked; }

        /// mStarted 是否已为 true
        bool wasStarted() const { return mStarted; }

    protected:
        /// onAwake 是否已调用（不序列化）
        bool mAwaked {false};
        /// onStart 是否已调用（不序列化）
        bool mStarted {false};
        /// 当前是否处于 enabled+active 的运行态（不序列化）
        bool mActiveState {false};
    };
}


#endif  /*__T3D_BEHAVIOUR_H__*/
