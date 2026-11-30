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

#ifndef __T3D_TRANSFORM3D_H__
#define __T3D_TRANSFORM3D_H__


#include "Component/T3DTransformNode.h"
#include "Kernel/T3DTransform.h"


namespace Tiny3D
{
    /**
     * \brief 保存局部 TRS，并在脏时用父世界变换合成局部到世界的 Transform
     * \remarks 位置、朝向、缩放只有值变化才回调并调用 setDirty(true, true)。
     *          setDirty 在脏标记没有变化时直接返回，不会递归子节点。
     *          setLocalMatrix 只分解写入并 setDirty(true, true)，不走这三类回调。
     *          onAttachParent 调用 setDirty(true, true)；onDetachParent 不改脏标记。
     */
    TCLASS()
    class T3D_ENGINE_API Transform3D : public TransformNode
    {
        TRTTI_ENABLE(TransformNode)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 用新生成的 UUID 构造一个 Transform3D
         * \return 新建实例的智能指针
         */
        static Transform3DPtr create();

        /// 析构函数体为空
        ~Transform3D() override;

        /**
         * \brief 用新 UUID 构造 Transform3D，再 cloneProperties(this)
         * \return cloneProperties 成功返回新组件；失败则把新建对象置空并返回 nullptr
         */
        ComponentPtr clone() const override;

        /**
         * \brief 设置父坐标系下的局部位置；与当前值相同则直接返回
         * \param [in] pos : 新的局部位置
         * \remarks 值变化时先 onPositionChanged(旧值, 新值)，再 setDirty(true, true)
         */
        TPROPERTY(RTTRFuncName="Position", RTTRFuncType="setter")
        void setPosition(const Vector3 &pos);

        /**
         * \brief 用三个分量组装 Vector3 后调用 setPosition(const Vector3 &)
         * \param [in] x : X 分量
         * \param [in] y : Y 分量
         * \param [in] z : Z 分量
         */
        void setPosition(Real x, Real y, Real z);

        /// 返回父坐标系下的局部位置 mPosition
        TPROPERTY(RTTRFuncName="Position", RTTRFuncType="getter")
        const Vector3 &getPosition() const;

        /**
         * \brief 设置父坐标系下的局部朝向；与当前值相同则直接返回
         * \param [in] orientation : 新的四元数朝向
         * \remarks 值变化时先 onOrientationChanged(旧值, 新值)，再 setDirty(true, true)
         */
        TPROPERTY(RTTRFuncName="Orientation",  RTTRFuncType="setter")
        void setOrientation(const Quaternion &orientation);

        /**
         * \brief 用四元数分量组装后调用 setOrientation(const Quaternion &)
         * \param [in] w : 实部
         * \param [in] x : i 分量
         * \param [in] y : j 分量
         * \param [in] z : k 分量
         */
        void setOrientation(Real w, Real x, Real y, Real z);

        /**
         * \brief 用轴角构造四元数后调用 setOrientation(const Quaternion &)
         * \param [in] radian : 旋转角
         * \param [in] axis : 旋转轴
         */
        void setOrientation(const Radian &radian, const Vector3 &axis);

        /// 返回父坐标系下的局部朝向 mOrientation
        TPROPERTY(RTTRFuncName="Orientation",  RTTRFuncType="getter")
        const Quaternion &getOrientation() const;

        /**
         * \brief 设置父坐标系下的局部缩放；与当前值相同则直接返回
         * \param [in] scaling : 新的缩放
         * \remarks 值变化时先 onScalingChanged(旧值, 新值)，再 setDirty(true, true)
         */
        TPROPERTY(RTTRFuncName="Scaling",  RTTRFuncType="setter")
        void setScaling(const Vector3 &scaling);

        /**
         * \brief 用三个分量组装 Vector3 后调用 setScaling(const Vector3 &)
         * \param [in] x : X 缩放
         * \param [in] y : Y 缩放
         * \param [in] z : Z 缩放
         */
        void setScaling(Real x, Real y, Real z);

        /// 返回父坐标系下的局部缩放 mScaling
        TPROPERTY(RTTRFuncName="Scaling",  RTTRFuncType="getter")
        const Vector3 &getScaling() const;

        /**
         * \brief 把局部朝向分解成 YXZ 欧拉角（弧度）
         * \param [out] pitch : 对应 toEulerAnglesYXZ 的 X 角
         * \param [out] yaw : 对应 toEulerAnglesYXZ 的 Y 角
         * \param [out] roll : 对应 toEulerAnglesYXZ 的 Z 角
         */
        void getRotation(Radian &pitch, Radian &yaw, Radian &roll) const;

        /**
         * \brief 把局部朝向分解成 YXZ 欧拉角（角度）
         * \param [out] pitch : 俯仰角，由弧度重载的结果经 valueDegrees() 得到
         * \param [out] yaw : 偏航角，由弧度重载的结果经 valueDegrees() 得到
         * \param [out] roll : 翻滚角，由弧度重载的结果经 valueDegrees() 得到
         */
        void getRotation(Degree &pitch, Degree &yaw, Degree &roll) const;
        
        /**
         * \brief 返回 YXZ 欧拉角的角度向量
         * \return (pitch 的角度, yaw 的角度, roll 的角度)
         */
        Vector3 getRotation() const;

        /**
         * \brief 把 offset 加到局部位置上；offset 为 Vector3::ZERO 时直接返回
         * \param [in] offset : 加到 mPosition 上的位移
         * \remarks 非零时 onPositionChanged(加之前, 加之后)，再 setDirty(true, true)
         */
        void translate(const Vector3 &offset);

        /**
         * \brief 用三个分量组装偏移后调用 translate(const Vector3 &)
         * \param [in] x : X 偏移
         * \param [in] y : Y 偏移
         * \param [in] z : Z 偏移
         */
        void translate(Real x, Real y, Real z);

        /**
         * \brief 计算 dir * step 后调用 translate(const Vector3 &)，不归一化 dir
         * \param [in] dir : 方向，按分量乘 step
         * \param [in] step : 步长
         */
        void translate(const Vector3 &dir, Real step);

        /**
         * \brief 把 orientation 右乘到局部朝向；等于 Quaternion::IDENTITY 时直接返回
         * \param [in] orientation : 右乘到 mOrientation 的四元数
         * \remarks 非单位四元数时 onOrientationChanged(乘之前, 乘之后)，再 setDirty(true, true)
         */
        void rotate(const Quaternion &orientation);

        /**
         * \brief 用轴角构造四元数后调用 rotate(const Quaternion &)
         * \param [in] axis : 旋转轴，交给 fromAngleAxis
         * \param [in] radians : 旋转角
         */
        void rotate(const Vector3 &axis, const Radian &radians);

        /**
         * \brief 把角度换成弧度后调用 rotate(const Vector3 &, const Radian &)
         * \param [in] axis : 旋转轴
         * \param [in] degrees : 旋转角
         */
        void rotate(const Vector3 &axis, const Degree &degrees);

        /**
         * \brief 用 YXZ 欧拉角构造四元数并 setOrientation，不是右乘
         * \param [in] pitch : 传给 fromEulerAnglesYXZ 的 X 角
         * \param [in] yaw : 传给 fromEulerAnglesYXZ 的 Y 角
         * \param [in] roll : 传给 fromEulerAnglesYXZ 的 Z 角
         * \note 构造顺序是 fromEulerAnglesYXZ(yaw, pitch, roll)。与当前朝向相同则 setOrientation 不回调、不标脏
         */
        void rotate(const Radian &pitch, const Radian &yaw, const Radian &roll);

        /**
         * \brief 把三个角度换成弧度后调用 rotate(const Radian &, const Radian &, const Radian &)
         * \param [in] pitch : 俯仰角
         * \param [in] yaw : 偏航角
         * \param [in] roll : 翻滚角
         */
        void rotate(const Degree &pitch, const Degree &yaw, const Degree &roll);

        /**
         * \brief 绕 Vector3::UNIT_X 调用 rotate(const Vector3 &, const Degree &)
         * \param [in] degrees : 旋转角。得到的四元数为单位元时不修改朝向
         */
        void pitch(const Degree &degrees);

        /**
         * \brief 绕 Vector3::UNIT_X 调用 rotate(const Vector3 &, const Radian &)
         * \param [in] radians : 旋转角。得到的四元数为单位元时不修改朝向
         */
        void pitch(const Radian &radians);

        /**
         * \brief 绕 Vector3::UNIT_Y 调用 rotate(const Vector3 &, const Degree &)
         * \param [in] degrees : 旋转角。得到的四元数为单位元时不修改朝向
         */
        void yaw(const Degree &degrees);

        /**
         * \brief 绕 Vector3::UNIT_Y 调用 rotate(const Vector3 &, const Radian &)
         * \param [in] radians : 旋转角。得到的四元数为单位元时不修改朝向
         */
        void yaw(const Radian &radians);

        /**
         * \brief 绕 Vector3::UNIT_Z 调用 rotate(const Vector3 &, const Degree &)
         * \param [in] degrees : 旋转角。得到的四元数为单位元时不修改朝向
         */
        void roll(const Degree &degrees);

        /**
         * \brief 绕 Vector3::UNIT_Z 调用 rotate(const Vector3 &, const Radian &)
         * \param [in] radians : 旋转角。得到的四元数为单位元时不修改朝向
         */
        void roll(const Radian &radians);

        // Matrix3 fromEulerAnglesXYZ(const Radian &xAngle, const Radian &yAngle, const Radian &zAngle);
        //
        // Matrix3 fromEulerAnglesXZY(const Radian &xAngle, const Radian &zAngle, const Radian &yAngle);
        //
        // Matrix3 fromEulerAnglesYXZ(const Radian &yAngle, const Radian &xAngle, const Radian &zAngle);
        //
        // Matrix3 fromEulerAnglesYZX(const Radian &yAngle, const Radian &zAngle, const Radian &xAngle);
        //
        // Matrix3 fromEulerAnglesZXY(const Radian &zAngle, const Radian &xAngle, const Radian &yAngle);
        //
        // Matrix3 fromEulerAnglesZYX(const Radian &zAngle, const Radian &yAngle, const Radian &xAngle);
        //
        // void toEulerAnglesXYZ(Radian &xAngle, Radian &yAngle, Radian &zAngle);
        //
        // void toEulerAnglesXZY(Radian &xAngle, Radian &zAngle, Radian &yAngle);
        //
        // void toEulerAnglesYXZ(Radian &yAngle, Radian &xAngle, Radian &zAngle);
        //
        // void toEulerAnglesYZX(Radian &yAngle, Radian &zAngle, Radian &xAngle);
        //
        // void toEulerAnglesZXY(Radian &zAngle, Radian &xAngle, Radian &yAngle);
        //
        // void toEulerAnglesZYX(Radian &zAngle, Radian &yAngle, Radian &xAngle);

        /**
         * \brief scaling 与当前 mScaling 不等时，把 scaling 加到 mScaling 上并标脏
         * \param [in] scaling : 增量。与 mScaling 相等时直接返回
         * \remarks onScalingChanged 的旧值和新值参数都是 scaling，不是累加前后的 mScaling。
         *          之后 setDirty(true, true)。
         */
        void scale(const Vector3 &scaling);

        /**
         * \brief 用三个分量组装增量后调用 scale(const Vector3 &)
         * \param [in] x : X 增量
         * \param [in] y : Y 增量
         * \param [in] z : Z 增量
         */
        void scale(Real x, Real y, Real z);

        /**
         * \brief 把矩阵分解进局部 TRS 后 setDirty(true, true)，不触发 TRS 变更回调
         * \param [in] m : 交给 Matrix4::decomposition 的矩阵；非仿射时由该函数断言
         */
        void setLocalMatrix(const Matrix4 &m);

        /**
         * \brief 返回局部到世界的 Transform；mIsDirty 为真时重算并清脏
         * \return 缓存 mWorldTransform 的引用
         * \remarks 无父节点时用本地 TRS 调用 setTranslation、setOrientation、setScaling 再 update。
         *          有父节点时把父节点 static_cast 为 Transform3D，取其世界变换后 applyTransform。
         *          const 方法会改写 mutable 缓存。
         */
        virtual const Transform &getLocalToWorldTransform() const;

        /**
         * \brief 用当前局部 TRS 现造一个 Transform，不读世界缓存，也不改脏标记
         * \return Transform(mPosition, mScaling, mOrientation)
         */
        Transform getLocalTransform() const;

        /**
         * \brief 调用 getLocalToWorldTransform，在脏时刷新世界变换缓存
         */
        void onUpdate() override;

        /**
         * \brief 在脏标记与 isDirty 不同时写入新值，并可继续通知直接子节点
         * \param [in] isDirty : 写入 mIsDirty 的新值
         * \param [in] recursive : 为 true 且本次确实改了 mIsDirty 时，对每个直接子节点 static_cast 成 Transform3D 再 setDirty，默认 false
         * \note 新值与当前值相同时直接返回。子节点若已经是目标值，它自己的 setDirty 也不会再往下递归。
         */
        virtual void setDirty(bool isDirty, bool recursive = false);

        /// 返回 mIsDirty，表示世界 Transform 缓存是否需要重算
        bool isDirty() const;

        /// 位置变更回调，两个参数依次为变更前、变更后的位置
        using PositionChangedCallback = TFunction<void(const Vector3&, const Vector3&)>;
        
        /**
         * \brief 以组件指针为键 emplace 一个位置变更回调
         * \param [in] component : 映射键。本函数不检查空指针
         * \param [in] callback : 位置变化时调用的函数
         * \note 键已存在时 emplace 不覆盖原回调
         */
        void addPositionChangedCallback(Component *component, const PositionChangedCallback &callback);

        /**
         * \brief 按组件指针从位置回调表 erase
         * \param [in] component : 登记时使用的键。表中没有该键时无操作
         */
        void removePositionChangedCallback(Component *component);

        /// 朝向变更回调，两个参数依次为变更前、变更后的四元数
        using OrientationChangedCallback = TFunction<void(const Quaternion&, const Quaternion&)>;
        
        /**
         * \brief 以组件指针为键 emplace 一个朝向变更回调
         * \param [in] component : 映射键。本函数不检查空指针
         * \param [in] callback : 朝向变化时调用的函数
         * \note 键已存在时 emplace 不覆盖原回调
         */
        void addOrientationChangedCallback(Component *component, const OrientationChangedCallback &callback);

        /**
         * \brief 按组件指针从朝向回调表 erase
         * \param [in] component : 登记时使用的键。表中没有该键时无操作
         */
        void removeOrientationChangedCallback(Component *component);

        /// 缩放变更回调，两个参数依次为变更前、变更后的缩放
        using ScalingChangedCallback = TFunction<void(const Vector3&, const Vector3&)>;

        /**
         * \brief 以组件指针为键 emplace 一个缩放变更回调
         * \param [in] component : 映射键。本函数不检查空指针
         * \param [in] callback : 缩放变化时调用的函数
         * \note 键已存在时 emplace 不覆盖原回调
         */
        void addScalingChangedCallback(Component *component, const ScalingChangedCallback &callback);

        /**
         * \brief 按组件指针从缩放回调表 erase
         * \param [in] component : 登记时使用的键。表中没有该键时无操作
         */
        void removeScalingChangedCallback(Component *component);
        
        /**
         * \brief 前序遍历子树，拼出按深度缩进的层次文本
         * \param [in] outputLog : 为 true 时用 T3D_LOG_DEBUG 输出整段文本
         * \param [in] verbose : 为 true 时追加组件类型名，含 "Bone" 时再追加 [BONE]，并另起一行写局部 T、欧拉角 E、S
         * \return 层次字符串。GameObject 为空的节点写成 [NULL_GAMEOBJECT]
         * \note 欧拉角来自 getRotation()，单位是角度。本重载的 outputLog 没有默认参数
         */
        String printHierarchy(bool outputLog, bool verbose = false) override;

        // void debugInfo(int32_t tab = 0);
        
    protected:
        /// 默认构造。不执行 UUID 构造函数，mWorldTransform 保持默认值，mIsDirty 为 true
        Transform3D() = default;
        
        /**
         * \brief 以 UUID 构造，并把当前局部 TRS 写入 mWorldTransform 的平移、朝向和缩放
         * \param [in] uuid : 组件唯一标识
         * \note 不调用 Transform::update。mIsDirty 仍为类内初值 true
         */
        Transform3D(const UUID &uuid);

        /**
         * \brief 先调用 TransformNode::cloneProperties，再复制 TRS、世界缓存和脏标记
         * \param [in] src : 源组件。为空时记录日志并返回错误；非空则 static_cast 为 Transform3D
         * \return 调用成功返回 T3D_OK。src 为空返回 T3D_ERR_INVALID_POINTER；父类失败时原样返回且不再复制本类字段
         * \note 不复制位置、朝向、缩放的回调表
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 调用 TransformNode::onAttachParent 后 setDirty(true, true)
         * \param [in] parent : 新父节点，转交给基类；基类函数体为空
         */
        void onAttachParent(TransformNode *parent) override;

        /**
         * \brief 只调用 TransformNode::onDetachParent，不修改脏标记
         * \param [in] parent : 原父节点，转交给基类；基类函数体为空
         */
        void onDetachParent(TransformNode *parent) override;
        
        /**
         * \brief 只转调 TransformNode::onDestroy
         */
        void onDestroy() override;

        /**
         * \brief 遍历位置回调表并调用其中每个回调
         * \param [in] oldPos : 传给回调的第一个参数
         * \param [in] newPos : 传给回调的第二个参数
         */
        void onPositionChanged(const Vector3 &oldPos, const Vector3 &newPos);

        /**
         * \brief 遍历朝向回调表并调用其中每个回调
         * \param [in] oldOrient : 传给回调的第一个参数
         * \param [in] newOrient : 传给回调的第二个参数
         */
        void onOrientationChanged(const Quaternion &oldOrient, const Quaternion &newOrient);

        /**
         * \brief 遍历缩放回调表并调用其中每个回调
         * \param [in] oldScaling : 传给回调的第一个参数
         * \param [in] newScaling : 传给回调的第二个参数
         */
        void onScalingChanged(const Vector3 &oldScaling, const Vector3 &newScaling);

    private:
        /// 父节点坐标系下的局部位置
        Vector3             mPosition {};
        /// 父节点坐标系下的局部朝向
        Quaternion          mOrientation {};
        /// 父节点坐标系下的局部缩放
        Vector3             mScaling {REAL_ONE, REAL_ONE, REAL_ONE};

        /// 缓存的局部到世界 Transform
        mutable Transform   mWorldTransform {};
        
        /// 世界 Transform 是否需要重新计算
        mutable bool        mIsDirty {true};

        /// 位置变更回调表类型，键为组件指针
        using PositionCallbacks = TUnorderedMap<Component*, PositionChangedCallback>;
        /// 位置变更回调表
        PositionCallbacks       mPositionCallbacks {};
        
        /// 朝向变更回调表类型，键为组件指针
        using OrientationCallbacks = TUnorderedMap<Component*, OrientationChangedCallback>;
        /// 朝向变更回调表
        OrientationCallbacks    mOrientationCallbacks {};
        
        /// 缩放变更回调表类型，键为组件指针
        using ScalingCallbacks = TUnorderedMap<Component*, ScalingChangedCallback>;
        /// 缩放变更回调表
        ScalingCallbacks        mScalingCallbacks {};
    };
}


#include "T3DTransform3D.inl"


#endif    /*__T3D_TRANSFORM3D_H__*/
