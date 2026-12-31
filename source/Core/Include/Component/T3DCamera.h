/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, publish, distribute, sublicense, and/or sell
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

#ifndef __T3D_CAMERA_H__
#define __T3D_CAMERA_H__


#include "Component/T3DComponent.h"
#include "Kernel/T3DConstant.h"
#include "Render/T3DRenderTarget.h"
#include "Render/T3DViewport.h"


namespace Tiny3D
{
    /**
     * \brief 场景相机组件，保存视图与投影参数、清屏设置和渲染目标
     * \remarks onStart 在宿主非空时缓存其 Transform3D 节点，并通过 mXformNode->getWorldTRSVersion()
     *          惰性检测视图矩阵失效（支持父节点移动、挂接与脱离）；当前 Scene 非空时 addCamera。
     *          当前 Scene 为空时不登记；Scene::onPostLoad 会把该场景里的 Camera 登记到自身。
     *          onDestroy 清空节点缓存、从当前 Scene 移除本相机，再调用 Component::onDestroy。析构时 releaseSrcRenderTarget。
     *          前向管线跳过未 enabled 的相机；宿主非空且不在激活层级中时也跳过。
     *          帧内时序约定：相机位姿（Transform3D）与投影参数只在 onUpdate() / onLateUpdate() 中修改；
     *          CameraBehaviour::onPreRender() 在 ForwardRenderPipeline::cull() 之后执行，此时本帧剔除结果已经确定，
     *          onPreRender() 只应做视口、清屏等渲染参数调整，不应再移动相机。
     */
    TCLASS()
    class T3D_ENGINE_API Camera : public Component
    {
        friend class Scene;
        friend class GameObject;

        TRTTI_ENABLE(Component)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 投影类型，决定 getProjectionMatrix 走透视还是正交
         */
        TENUM()
        enum class Projection : uint32_t
        {
            /// 正交投影：全高为 orthographicSize 的两倍，宽度为该全高乘 aspectRatio
            kOrthographic = 0,
            /// 透视投影：使用 fovY、aspectRatio 与近远平面
            kPerspective
        };

        /**
         * \brief 清屏方式，由前向管线在绑定渲染目标之后解释
         */
        TENUM()
        enum class ClearFlags : uint32_t
        {
            /// 清颜色、深度和模板，并绘制天空盒；解析不到天空盒材质时改为 kSolidColor，不再画天空盒
            kSkybox = 0,
            /// 用 ClearColor 清颜色，并清深度与模板
            kSolidColor,
            /// 不清颜色，只清深度与模板
            kDepthOnly,
            /// 不清颜色、深度和模板
            kNothing,
            /// 只清颜色附件，不清深度与模板（适用于共享深度缓冲的 MRT / 叠加 Pass）
            kColorOnly
        };
        
        /**
         * \brief 用新生成的 UUID 构造 Camera
         * \return 指向新实例的 CameraPtr
         */
        static CameraPtr create();

        /**
         * \brief 析构时调用 releaseSrcRenderTarget
         */
        ~Camera() override;

        /**
         * \brief 本相机使用 enabled 开关
         * \return 返回 true
         */
        bool supportsEnabled() const override { return true; }

        /**
         * \brief 用默认构造创建 Camera 并拷贝属性
         * \return cloneProperties 成功时返回新组件；失败时返回 nullptr
         * \remarks 不走 create()。新实例的 UUID 保持 UUID::INVALID，构造时不进入 msComponents
         */
        ComponentPtr clone() const override;

        /**
         * \brief 把宿主 Transform3D 设成从 eye 看向 obj 的位置与朝向
         * \param [in] eye : 写入 Transform3D 的位置
         * \param [in] obj : 观察目标点，参与朝向矩阵
         * \param [in] up : 上方向，参与朝向矩阵
         * \return 调用成功返回 T3D_OK；宿主 GameObject 或 TransformNode 为 nullptr 时返回 T3D_ERR_INVALID_POINTER，并写错误日志
         * \remarks 按 T3D_COORDINATION_RH 选择 lookAt_RH 或 lookAt_LH，把结果写成四元数朝向，缩放设为 Vector3::UNIT_SCALE
         */
        TResult lookAt(const Vector3 &eye, const Vector3 &obj, const Vector3 &up);

        /// 返回 mRenderTarget；未设置时为 nullptr
        RenderTarget *getRenderTarget() const { return mRenderTarget; }

        /**
         * \brief 更换最终渲染目标，并在指针变化时准备实际绘制目标
         * \param [in] target : 新的最终目标，可为 nullptr
         * \remarks 与当前 mRenderTarget 不是同一指针时先 releaseSrcRenderTarget。
         *          target 为窗口时用其 RenderWindow 调用 setupRenderTexture；
         *          为纹理目标时把 mSrcRenderTarget 指到 target，且不取得所有权；
         *          其它类型或 target 为 nullptr 时不再建立源目标。
         *          最后无论指针是否相同，都把 mRenderTarget 设为 target
         */
        void setRenderTarget(RenderTargetPtr target);

        /// 返回实际绘制用的源渲染目标；尚未建立时为 nullptr
        RenderTarget *getSrcRenderTarget() const { return mSrcRenderTarget;}

        /**
         * \brief 返回源渲染目标上的颜色纹理
         * \return mSrcRenderTarget->getRenderTexture() 的结果
         * \note mSrcRenderTarget 为 nullptr 时会解引用空指针
         */
        RenderTexturePtr getRenderTexture() const { return mSrcRenderTarget->getRenderTexture(); }

        /// 返回是否为自建中间颜色纹理请求浮点格式
        TPROPERTY(RTTRFuncName="AllowHDR", RTTRFuncType="getter", "TOOLTIP"="Render window cameras into a floating-point buffer so brightness above 1 survives until post-processing.")
        bool getAllowHDR() const { return mAllowHDR; }

        /**
         * \brief 设置是否为自建中间纹理请求浮点格式
         * \param [in] allow : 与 mAllowHDR 相同时直接返回
         * \remarks 值变化后，若本相机拥有源目标、最终目标非空且类型为窗口，则释放并按新设置重建中间纹理。
         *          直接绑到纹理目标时不重建。格式选择见 chooseColorFormat
         */
        TPROPERTY(RTTRFuncName="AllowHDR", RTTRFuncType="setter")
        void setAllowHDR(bool allow);

        /// 返回是否启用 GPU 遮挡剔除（默认 false）
        TPROPERTY(RTTRFuncName="OcclusionCulling", RTTRFuncType="getter", "TOOLTIP"="Enable hardware occlusion query + predication culling during forward rendering.")
        bool isOcclusionCullingEnabled() const { return mOcclusionCullingEnabled; }

        /// 设置是否启用 GPU 遮挡剔除
        TPROPERTY(RTTRFuncName="OcclusionCulling", RTTRFuncType="setter")
        void setOcclusionCullingEnabled(bool enabled) { mOcclusionCullingEnabled = enabled; }

        /// 返回透明队列渲染模式（默认 kSortedAlpha）
        TPROPERTY(RTTRFuncName="TransparentMode", RTTRFuncType="getter", "TOOLTIP"="Transparent queue rendering mode (sorted alpha or per-pixel linked list OIT).")
        TransparentMode getTransparentMode() const { return mTransparentMode; }

        /**
         * \brief 设置透明队列渲染模式
         * \param [in] mode : 与 mTransparentMode 相同时直接返回
         * \remarks 值变化后，若本相机拥有源目标、最终目标非空且类型为窗口，则释放并按新设置重建中间纹理（kOITLinkedList 且后端支持 PS UAV 时降为 1x 单采样）
         */
        TPROPERTY(RTTRFuncName="TransparentMode", RTTRFuncType="setter")
        void setTransparentMode(TransparentMode mode);

        /// 返回 mOrder
        TPROPERTY(RTTRFuncName="Order", RTTRFuncType="getter")
        uint32_t getOrder() const { return mOrder; }

        /**
         * \brief 修改渲染排序
         * \param [in] order : 传给 updateOrder；与 mOrder 相同时该函数不做修改
         */
        TPROPERTY(RTTRFuncName="Order", RTTRFuncType="setter")
        void setOrder(uint32_t order) { updateOrder(order); }

        /**
         * \brief 可检查地修改渲染排序：未登记时仅改值，已登记时通过所属 Scene 迁移键；失败保留旧值与原登记
         */
        TResult trySetOrder(uint32_t order);

        /// 返回当前登记所属的场景（非拥有，摘除或卸载时清空）
        Scene *getRegisteredScene() const { return mRegisteredScene; }

        // 反射注册按属性名的字母序排列，Viewport 排在最后，因此这里的分组标题只会
        // 覆盖它自己。分组标题只能在字母序上划边界，无法像 Unity 那样任意归组。
        // 标签还必须写成一行，跨行的标签会被预处理器漏掉（见 CHECK_TAG_RET_FILE_SPEC）
        /// 返回 mViewport
        TPROPERTY(RTTRFuncName="Viewport", RTTRFuncType="getter", "HEADER"="Output", "TOOLTIP"="Sub-region of the render target to draw into.")
        const Viewport &getViewport() const { return mViewport; }

        /// 将 mViewport 设为 vp
        TPROPERTY(RTTRFuncName="Viewport", RTTRFuncType="setter")
        void setViewport(const Viewport &vp) { mViewport = vp; }

        /// 返回 mClearFlags
        TPROPERTY(RTTRFuncName="ClearFlags", RTTRFuncType="getter")
        ClearFlags getClearFlags() const { return mClearFlags; }

        /// 将 mClearFlags 设为 flags
        TPROPERTY(RTTRFuncName="ClearFlags", RTTRFuncType="setter")
        void setClearFlags(ClearFlags flags) { mClearFlags = flags; }

        /// 返回 mClearColor（含 Alpha 通道）
        TPROPERTY(RTTRFuncName="ClearColor", RTTRFuncType="getter")
        const ColorRGBA &getClearColor() const { return mClearColor; }

        /// 将 mClearColor 设为 color（ColorRGB 可隐式转换为 alpha = 1.0f 的 ColorRGBA）
        TPROPERTY(RTTRFuncName="ClearColor", RTTRFuncType="setter")
        void setClearColor(const ColorRGBA &color) { mClearColor = color; }

        /// 是否启用了按颜色附件分别清屏（当 mAttachmentClearColors 非空时返回 true）
        bool hasAttachmentClearColors() const { return !mAttachmentClearColors.empty(); }

        /// 返回按颜色附件配置的清屏色数组（为空表示全部附件统一使用 mClearColor）
        const ColorArray &getAttachmentClearColors() const { return mAttachmentClearColors; }

        /// 一次性设置按颜色附件清屏色数组；传入空数组等价于 clearAttachmentClearColors()
        void setAttachmentClearColors(const ColorArray &colors) { mAttachmentClearColors = colors; }

        /**
         * \brief 设置单个颜色附件的清屏色
         * \param [in] attachmentIndex : 颜色附件下标（须小于 T3D_MAX_RENDER_TARGET）
         * \param [in] color : 目标清除色（保留 Alpha）
         * \remarks 若数组长度不足 attachmentIndex + 1，则以当前 mClearColor 填充新增槽位后再写入；
         *          attachmentIndex >= T3D_MAX_RENDER_TARGET 时打错误日志并忽略
         */
        void setAttachmentClearColor(uint32_t attachmentIndex, const ColorRGBA &color);

        /// 清除按附件清屏配置，恢复所有颜色附件统一使用 mClearColor
        void clearAttachmentClearColors() { mAttachmentClearColors.clear(); }

        /// 返回是否请求启用 Reversed-Z 深度约定（近平面 = 1，远平面 = 0）
        TPROPERTY(RTTRFuncName="UseReversedZ", RTTRFuncType="getter", "TOOLTIP"="Use reversed depth buffer ([1 near, 0 far]) with floating-point depth for superior large-scene depth precision.")
        bool getUseReversedZ() const { return mUseReversedZ; }

        /**
         * \brief 设置是否启用 Reversed-Z 深度约定
         * \param [in] enabled : 与 mUseReversedZ 相同时直接返回
         * \remarks 值变化后置脏投影矩阵并递增 mProjMVersion；若本相机拥有源目标且最终目标为窗口，
         *          同步重建中间渲染目标（开启时优先选用浮点深度格式 D32F_S8 / D32F）
         */
        TPROPERTY(RTTRFuncName="UseReversedZ", RTTRFuncType="setter")
        void setUseReversedZ(bool enabled);

        /**
         * \brief 返回当前相机实际生效的 Reversed-Z 状态
         * \return mUseReversedZ 为真且活动 RHI 后端支持 supportsReversedZ 时返回 true；
         *         后端不支持时首次触发会输出一次警告并自动退化为 Standard-Z（返回 false）
         */
        bool isReversedZActive() const;

        /// 返回 getProjectionMatrix() 输出矩阵是否直接处于 [0, 1] 裁剪深度范围（Reversed-Z 激活时为 true）
        bool isProjectionDepthZeroToOne() const { return isReversedZActive(); }

        /**
         * \brief 返回实际传给 RHI clearDepth / clearDepthStencil 的深度清除值
         * \return Standard-Z 返回 mClearDepth（默认 1.0）；Reversed-Z 返回 1.0 - mClearDepth（默认 0.0）
         */
        Real getEffectiveClearDepth() const;

        /// 返回 mClearDepth
        TPROPERTY(RTTRFuncName="ClearDepth", RTTRFuncType="getter", "RANGE_MIN"=0, "RANGE_MAX"=1)
        Real getClearDepth() const { return mClearDepth; }

        /// 将 mClearDepth 设为 depth；不裁剪取值
        TPROPERTY(RTTRFuncName="ClearDepth", RTTRFuncType="setter")
        void setClearDepth(Real depth) { mClearDepth = depth; }

        /// 返回 mClearStencil
        TPROPERTY(RTTRFuncName="ClearStencil", RTTRFuncType="getter")
        uint8_t getClearStencil() const { return mClearStencil; }

        /// 将 mClearStencil 设为 stencil
        TPROPERTY(RTTRFuncName="ClearStencil", RTTRFuncType="setter")
        void setClearStencil(uint8_t stencil) { mClearStencil = stencil; }

        /// 返回 mProjectionType
        TPROPERTY(RTTRFuncName="ProjectionType", RTTRFuncType="getter")
        Projection getProjectionType() const { return mProjectionType; }

        /**
         * \brief 写入投影类型；仅当类型变化时把 mIsProjDirty 置真并递增 mProjMVersion
         * \param [in] type : 透视或正交
         */
        TPROPERTY(RTTRFuncName="ProjectionType", RTTRFuncType="setter")
        void setProjectionType(Projection type)
        {
            if (mProjectionType != type)
            {
                mProjectionType = type; mIsProjDirty = true; ++mProjMVersion;
            }
        }

        /// 返回透视垂直视场角 mFovY
        TPROPERTY(RTTRFuncName="FovY", RTTRFuncType="getter", "DISPLAY_NAME"="Field of View", "RANGE_MIN"=1, "RANGE_MAX"=179)
        const Radian &getFovY() const { return mFovY; }

        /**
         * \brief 写入垂直视场角，并把 mIsProjDirty 置真并递增 mProjMVersion
         * \param [in] fovY : 新的视场角；与原值相同时也置脏
         */
        TPROPERTY(RTTRFuncName="FovY", RTTRFuncType="setter")
        void setFovY(const Radian &fovY) { mFovY = fovY; mIsProjDirty = true; ++mProjMVersion; }

        /// 返回 mAspectRatio
        TPROPERTY(RTTRFuncName="AspectRatio", RTTRFuncType="getter")
        const Real &getAspectRatio() const { return mAspectRatio; }

        /**
         * \brief 写入宽高比，并把 mIsProjDirty 置真并递增 mProjMVersion
         * \param [in] ratio : 新的宽高比；与原值相同时也置脏
         */
        TPROPERTY(RTTRFuncName="AspectRatio", RTTRFuncType="setter")
        void setAspectRatio(const Real &ratio) { mAspectRatio = ratio; mIsProjDirty = true; ++mProjMVersion; }

        /// 返回 mOrthographicSize；投影重算时全高取该值的两倍
        TPROPERTY(RTTRFuncName="OrthographicSize", RTTRFuncType="getter")
        const Real &getOrthographicSize() const { return mOrthographicSize; }

        /**
         * \brief 写入正交尺寸，并把 mIsProjDirty 置真并递增 mProjMVersion
         * \param [in] size : 新的尺寸；与原值相同时也置脏。投影重算时全高取该值的两倍
         */
        TPROPERTY(RTTRFuncName="OrthographicSize", RTTRFuncType="setter")
        void setOrthographicSize(const Real &size) { mOrthographicSize = size; mIsProjDirty = true; ++mProjMVersion; }

        /// 返回远裁剪距离 mFar
        TPROPERTY(RTTRFuncName="FarPlane", RTTRFuncType="getter")
        const Real &getFarPlaneDistance() const { return mFar; }

        /**
         * \brief 写入远裁剪距离，并把 mIsProjDirty 置真并递增 mProjMVersion
         * \param [in] f : 新的远平面距离；与原值相同时也置脏
         */
        TPROPERTY(RTTRFuncName="FarPlane", RTTRFuncType="setter")
        void setFarPlaneDistance(const Real &f) { mFar = f; mIsProjDirty = true; ++mProjMVersion; }

        /// 返回近裁剪距离 mNear
        TPROPERTY(RTTRFuncName="NearPlane", RTTRFuncType="getter")
        const Real &getNearPlaneDistance() const { return mNear; }

        /**
         * \brief 写入近裁剪距离，并把 mIsProjDirty 置真并递增 mProjMVersion
         * \param [in] n : 新的近平面距离；与原值相同时也置脏
         */
        TPROPERTY(RTTRFuncName="NearPlane", RTTRFuncType="setter")
        void setNearPlaneDistance(const Real &n) { mNear = n; mIsProjDirty = true; ++mProjMVersion; }

        /// 返回单调递增的投影参数版本号；投影参数修改时递增
        uint64_t getProjMVersion() const { return mProjMVersion; }

        /// 返回 mCullingMask
        TPROPERTY(RTTRFuncName="CullingMask", RTTRFuncType="getter")
        uint32_t getCullingMask() const { return mCullingMask; }

        /**
         * \brief 写入层剔除掩码
         * \param [in] mask : 保存到 mCullingMask，函数内不解释各位
         * \remarks 前向管线用该掩码与根 GameObject 的 cameraMask 按位与，结果非零才对本相机做视锥剔除
         */
        TPROPERTY(RTTRFuncName="CullingMask", RTTRFuncType="setter")
        void setCullingMask(uint32_t mask) { mCullingMask = mask; }
        
        /**
         * \brief 返回世界到相机的视图矩阵
         * \return mIsViewDirty 为真或 mXformNode->getWorldTRSVersion() 与 mCachedViewXformVersion 不等时，
         *         用 mXformNode 的 LocalToWorld 求逆并写入缓存、更新版本号与清脏标记后返回；否则直接返回缓存
         * \remarks 逆矩阵按逆缩放、旋转转置、平移取反相乘，顺序为逆缩放乘逆旋转乘逆平移
         * \note 不检查 mXformNode；尚未在 onStart 缓存时会解引用空指针
         */
        const Matrix4 &getViewMatrix() const;

        /**
         * \brief 返回投影矩阵
         * \return mIsProjDirty 为假时直接返回缓存。为真时按投影类型与 T3D_COORDINATION_RH 调用 perspective_RH/LH 或 orthographic_RH/LH，清脏标记后返回缓存
         * \remarks 正交投影的全高是 mOrthographicSize 的两倍，宽度是该全高乘 mAspectRatio。
         *          mIsProjDirty 默认为 false，在投影 setter 把它置真之前返回默认构造的矩阵
         */
        const Matrix4 &getProjectionMatrix() const;
        
    protected:
        /// 默认构造：不登记 msComponents；视图矩阵初始为脏，投影矩阵初始不为脏
        Camera() = default;

        /**
         * \brief 以指定 UUID 构造并登记到 msComponents
         * \param [in] uuid : 传给 Component 的构造函数
         * \remarks 函数体为空。视图矩阵初始为脏，投影矩阵初始不为脏
         */
        Camera(const UUID &uuid);

        /**
         * \brief 缓存宿主 Transform3D；当前 Scene 非空时登记本相机
         * \remarks 宿主非空时把其 TransformNode 写入 mXformNode，并重置视图缓存版本号以触发首次重算；此处不检查 TransformNode 是否为空。
         *          当前 Scene 为空时不调用 addCamera。Scene::onPostLoad 会把正在加载的场景里的 Camera 登记到该场景
         */
        void onStart() override;

        /**
         * \brief 清空 Transform3D 节点缓存并移除场景登记，再调用 Component::onDestroy
         * \remarks 当前 Scene 非空时 removeCamera(this)。不在这里释放渲染目标
         */
        void onDestroy() override;

        /**
         * \brief 拷贝 enabled、HDR 开关、渲染目标以及清屏和投影参数
         * \param [in] src : 源组件；基类返回成功后 static_cast 为 Camera。为 nullptr 时会在转型后解引用
         * \return Component::cloneProperties 的结果；失败时不再拷贝其余字段
         * \remarks 先写 mAllowHDR，再 setRenderTarget，使窗口目标按该开关建立中间纹理。
         *          mOrder 直接赋值，不调用 updateOrder。mCullingMask 写成源对象的 mOrder，不读取源的 mCullingMask。
         *          拷贝视图与投影缓存后把 mIsProjDirty 置真。不修改 mIsViewDirty、mXformNode 与源目标所有权标志
         */
        TResult cloneProperties(const Component * const src) override;

        /// 当前透明模式是否要求窗口中间渲染纹理降为 1x 单采样（kOITLinkedList 且活动 RHI 满足 PPLL OIT 能力）
        bool shouldForceSingleSampleRT() const;

        /**
         * \brief 按窗口尺寸、MSAA 和颜色格式创建中间颜色与深度纹理，作为本相机拥有的源目标
         * \param [in] window : 提供宽高、色深与 MSAA；实现不检查空指针
         * \remarks 颜色纹理名称为宿主名称加 "##RT"，格式来自 chooseColorFormat，shaderReadable 为 true。读取宿主名称时不检查空指针。
         *          深度纹理名称再加 "_DS"，格式为 E_PF_D24_UNORM_S8_UINT。完成后 mOwnsSrcRenderTarget 为 true
         */
        void setupRenderTexture(RenderWindow *window);

        /**
         * \brief 为中间颜色纹理选择像素格式
         * \param [in] window : 读取色深与 MSAA；实现不检查空指针
         * \return mAllowHDR 时，若活动 RHI 支持相应能力，依次尝试 R16G16B16A16_FLOAT、R11G11B10_FLOAT 并返回第一个可用格式。都不满足或没有活动 RHI 时按色深回退：8 为 E_PF_PALETTE8，16 为 E_PF_B5G6R5，32 为 E_PF_B8G8R8A8，24 及其余为 E_PF_B8G8R8
         * \remarks 能力要求为纹理与渲染目标；窗口 MSAA 数量大于 1 时再要求多重采样。回退日志会读取宿主名称
         */
        PixelFormat chooseColorFormat(RenderWindow *window) const;

        /**
         * \brief 为中间深度模板纹理选择像素格式
         * \param [in] window : 读取 MSAA 采样数
         * \return Reversed-Z 激活时依次尝试 E_PF_D32_FLOAT_S8X24_UINT、E_PF_D32_FLOAT；
         *         其余情况或浮点深度不可用时返回 E_PF_D24_UNORM_S8_UINT
         */
        PixelFormat chooseDepthFormat(RenderWindow *window) const;

        /**
         * \brief 更新 mOrder；有当前 Scene 时先按旧顺序移除，再按新顺序登记
         * \param [in] newOrder : 与 mOrder 相同时直接返回。无当前 Scene 时只写 mOrder
         */
        void updateOrder(uint32_t newOrder);

        /**
         * \brief 放下源渲染目标；仅当 mOwnsSrcRenderTarget 为真时才 releaseAllResources
         * \remarks 无论是否拥有，最后都把 mSrcRenderTarget 置为 nullptr，并把所有权标志清为 false
         */
        void releaseSrcRenderTarget();
        
    protected:
        /// 实际绘制用的源渲染目标（窗口相机时为中间 RenderTexture）
        RenderTargetPtr     mSrcRenderTarget {nullptr};
        /// 最终渲染目标
        RenderTargetPtr     mRenderTarget {nullptr};
        /// mSrcRenderTarget 是否由本相机创建。绑定纹理目标时它只是外部对象的
        /// 引用，附件的所有权在持有者那边，而且往往被多台相机共用，误释放会把
        /// 别人正在用的纹理一起卸载掉
        bool    mOwnsSrcRenderTarget {false};
        /// 窗口相机是否请求浮点中间渲染纹理
        bool    mAllowHDR {false};
        /// 是否启用 GPU 遮挡剔除
        bool    mOcclusionCullingEnabled {false};
        /// 是否请求启用 Reversed-Z（近 = 1，远 = 0）
        bool    mUseReversedZ {false};
        /// 后端不支持 Reversed-Z 时的降级警告只打一次
        mutable bool mReversedZFallbackLogged {false};
        /// 上一次计算 mProjectMatrix 时是否处于 Reversed-Z 模式
        mutable bool mCachedProjReversedZ {false};
        /// 透明队列渲染模式
        TransparentMode mTransparentMode {TransparentMode::kSortedAlpha};
        
        /// 渲染顺序
        uint32_t    mOrder {0};
        /// 层剔除掩码
        uint32_t    mCullingMask {0xFFFFFFFF};
        /// 相机视口
        Viewport    mViewport {};
        /// 背景清屏方式
        ClearFlags  mClearFlags {ClearFlags::kSkybox};
        /// 背景填充颜色（支持 Alpha 通道）
        ColorRGBA   mClearColor {ColorRGBA::BLACK};
        /// 可选按颜色附件清屏色数组；为空时所有颜色附件统一使用 mClearColor
        ColorArray  mAttachmentClearColors {};
        /// 深度缓冲填充值
        Real    mClearDepth {1.0f};
        /// 模板缓冲填充值
        uint8_t mClearStencil {0};
        
        /// 缓存的视图矩阵
        mutable Matrix4 mViewMatrix {}; 
        /// 缓存的投影矩阵
        mutable Matrix4 mProjectMatrix {};

        /// 视图矩阵是否需要重新计算
        mutable bool mIsViewDirty {true};
        /// 投影矩阵是否需要重新计算
        mutable bool mIsProjDirty {false};

        /// 投影参数版本号（初始为 1，投影参数变化时递增）
        uint64_t mProjMVersion {1};
        /// 缓存视图矩阵时对应的世界变换版本号
        mutable uint64_t mCachedViewXformVersion {0};

        /// 投影类型
        Projection  mProjectionType {Projection::kPerspective};

        /// 垂直视场角（透视投影）
        Radian  mFovY {Math::PI / REAL_HALF};
        /// 宽高比（透视投影）
        Real    mAspectRatio {16.0f / 9.0f};
        /// 正交相机半高度
        Real    mOrthographicSize {1.0f};
        /// 远裁剪面距离
        Real    mFar {REAL_ZERO};
        /// 近裁剪面距离
        Real    mNear {REAL_ZERO};

        /// 缓存宿主 Transform3D 并在指定场景中登记相机（供受控启动与 onStart 共用）
        TResult startInScene(Scene *scene, bool *outNeedsRenderTargetRebind = nullptr);

        /// 仅由 Scene 维护非拥有归属指针
        void setRegisteredScene(Scene *scene) { mRegisteredScene = scene; }

        /// 宿主 Transform3D 指针（onStart 缓存）
        Transform3D *mXformNode {nullptr};
        /// 当前登记所属的 Scene（非拥有，由 Scene::addCamera / removeCamera / onUnload 维护）
        Scene       *mRegisteredScene {nullptr};
    };
}


#endif    /*__T3D_CAMERA_H__*/
