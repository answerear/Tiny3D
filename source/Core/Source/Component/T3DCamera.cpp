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


#include "T3DConfig.h"
#include "Component/T3DCamera.h"
#include "Kernel/T3DAgent.h"
#include "Kernel/T3DPixelFormat.h"
#include "RHI/T3DRHIContext.h"
#include "Render/T3DRenderTarget.h"
#include "Render/T3DRenderTexture.h"
#include "Kernel/T3DGameObject.h"
#include "Render/T3DRenderWindow.h"
#include "Component/T3DTransform3D.h"
#include "Resource/T3DScene.h"
#include "Resource/T3DSceneManager.h"
#include "Resource/T3DTextureManager.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    CameraPtr Camera::create()
    {
        return T3D_NEW Camera(UUID::generate());
    }
    
    //--------------------------------------------------------------------------

    Camera::Camera(const UUID &uuid)
        : Component(uuid)
    {
        if (Agent::getInstancePtr() != nullptr)
        {
            const RenderSettings &rs = T3D_AGENT.getSettings().renderSettings;
            mTransparentMode = rs.defaultTransparentMode;
            mUseReversedZ = rs.useReversedZ;
        }
    }
    
    //--------------------------------------------------------------------------
    
    Camera::~Camera() 
    {
        releaseSrcRenderTarget();
    }

    //--------------------------------------------------------------------------

    void Camera::releaseSrcRenderTarget()
    {
        if (mSrcRenderTarget != nullptr && mOwnsSrcRenderTarget)
        {
            mSrcRenderTarget->releaseAllResources();
        }

        mSrcRenderTarget = nullptr;
        mOwnsSrcRenderTarget = false;
    }

    //--------------------------------------------------------------------------

    TResult Camera::lookAt(const Vector3 &eye, const Vector3 &obj, const Vector3 &up)
    {
        TResult ret = T3D_OK;

        do
        {
            if (getGameObject() == nullptr)
            {
                ret = T3D_ERR_INVALID_POINTER;
                T3D_LOG_ERROR(LOG_TAG_COMPONENT, "Game object is null when camera look at !");
                break;
            }

            // Transform3D *xform = getGameObject()->getComponent<Transform3D>();
            Transform3D *xform = static_cast<Transform3D *>(getGameObject()->getTransformNode());
            if (xform == nullptr)
            {
                ret = T3D_ERR_INVALID_POINTER;
                T3D_LOG_ERROR(LOG_TAG_COMPONENT, "Transform3D is nullptr when camera look at !");
                break;
            }

            // 构造相机的三个坐标轴，U(x)，V(y)，N(z)
#if (T3D_COORDINATION_RH)
            // 这里使用右手系，所以相机空间里相机是看向 -z 轴方向
            Matrix3 mat;
            mat.lookAt_RH(eye, obj, up);
#else
            // 这里使用左手系，所以相机空间里相机是看向 z 轴方向
            Matrix3 mat;
            mat.lookAt_LH(eye, obj, up);
#endif
            
            // 设置相机位置
            xform->setPosition(eye);

            // 设置相机朝向
            Quaternion orientation;
            orientation.fromRotationMatrix(mat);
            xform->setOrientation(orientation);

            // 设置相机缩放，UVN 相机是没有缩放的
            xform->setScaling(Vector3::UNIT_SCALE);
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    const Matrix4 &Camera::getViewMatrix() const
    {
        if (mIsViewDirty
            || (mXformNode != nullptr && mXformNode->getWorldTRSVersion() != mCachedViewXformVersion))
        {
            const Transform &xform = mXformNode->getLocalToWorldTransform();
        
            // 视图矩阵推导：
            // 其中C是相机进行世界变换的矩阵，
            //  T是平移变换
            //  R是旋转变换
            //  S是缩放变换
            //
            // 由 C = T * R * S
            // 得 C^(-1) = (T * R * S)^(-1) = S^(-1) * R^(-1) * T^(-1)
            // 
        
            // 旋转矩阵
            Matrix4 R = xform.getOrientation();
            // 旋转矩阵是正交矩阵，正交矩阵的逆矩阵是其转置矩阵
            Matrix4 invertR = R.transpose();
            // 平移矩阵
            Matrix4 invertT(false);
            invertT.setTranslate(-xform.getTranslation());
            // 缩放矩阵
            Matrix4 invertS(false);
            const Vector3 &scale = xform.getScaling();
            invertS[0][0] = REAL_ONE / scale.x();
            invertS[1][1] = REAL_ONE / scale.y();
            invertS[2][2] = REAL_ONE / scale.z();

            mViewMatrix = invertS * invertR * invertT;
            mIsViewDirty = false;
            if (mXformNode != nullptr)
            {
                mCachedViewXformVersion = mXformNode->getWorldTRSVersion();
            }
        }
        
        return mViewMatrix;
    }

    //--------------------------------------------------------------------------

    const Matrix4 &Camera::getProjectionMatrix() const
    {
        const bool reversedZ = isReversedZActive();
        if (mIsProjDirty || (mCachedProjReversedZ != reversedZ))
        {
            // M_gl2dx = | 1 0   0   0 |
            //           | 0 1   0   0 |
            //           | 0 0 0.5 0.5 |
            //           | 0 0   0   1 |
            //
            // M_dx2gl = | 1 0 0  0 |
            //           | 0 1 0  0 |
            //           | 0 0 2 -1 |
            //           | 0 0 0  1 |
            //
            // 不管是左手坐标系还是右手坐标系，far 和 near 均是非负数
            
            if (mProjectionType == Projection::kPerspective)
            {
                if (reversedZ)
                {
#if (T3D_COORDINATION_RH)
                    mProjectMatrix.perspectiveReversedZ_RH(mFovY, mAspectRatio, mNear, mFar);
#else
                    mProjectMatrix.perspectiveReversedZ_LH(mFovY, mAspectRatio, mNear, mFar);
#endif
                }
                else
                {
#if (T3D_COORDINATION_RH)
                    mProjectMatrix.perspective_RH(mFovY, mAspectRatio, mNear, mFar);
#else
                    mProjectMatrix.perspective_LH(mFovY, mAspectRatio, mNear, mFar);
#endif
                }
            }
            else
            {
                Real h = mOrthographicSize * 2.0f;
                Real w = mAspectRatio * h;
                if (reversedZ)
                {
#if (T3D_COORDINATION_RH)
                    mProjectMatrix.orthographicReversedZ_RH(w, h, mNear, mFar);
#else
                    mProjectMatrix.orthographicReversedZ_LH(w, h, mNear, mFar);
#endif
                }
                else
                {
#if (T3D_COORDINATION_RH)
                    mProjectMatrix.orthographic_RH(w, h, mNear, mFar);
#else
                    mProjectMatrix.orthographic_LH(w, h, mNear, mFar);
#endif
                }
            }
            
            mIsProjDirty = false;
            mCachedProjReversedZ = reversedZ;
        }
        
        return mProjectMatrix;
    }

    //--------------------------------------------------------------------------

    void Camera::setRenderTarget(RenderTargetPtr target)
    {
        if (target != mRenderTarget)
        {
            releaseSrcRenderTarget();

            if (target != nullptr)
            {
                switch (target->getType())
                {
                case RenderTarget::Type::E_RT_WINDOW:
                    {
                        RenderWindowPtr renderWindow = target->getRenderWindow();
                    
                        // 新建个 render texture ，相机先渲染到 render texture 上，然后再画到屏幕上
                        setupRenderTexture(renderWindow);
                    }
                    break;
                case RenderTarget::Type::E_RT_TEXTURE:
                    {
                        // 渲染目标本来就是渲染纹理，则不创建了渲染纹理，直接绘制到渲染纹理上
                        mSrcRenderTarget = target;
                    }
                    break;
                default:
                    break;
                }
            }
        }
        
        mRenderTarget = target;
    }

    //--------------------------------------------------------------------------

    ComponentPtr Camera::clone() const
    {
        CameraPtr camera = T3D_NEW Camera();
        TResult ret = camera->cloneProperties(this);
        if (T3D_FAILED(ret))
        {
            camera = nullptr;
        }
        return camera;
    }

    //--------------------------------------------------------------------------

    TResult Camera::cloneProperties(const Component *const src)
    {
        TResult ret;

        do
        {
            ret = Component::cloneProperties(src);
            if (T3D_FAILED(ret))
            {
                break;
            }

            const Camera * other = static_cast<const Camera * const>(src);
            // 先拷 HDR、Reversed-Z 与透明模式开关，setRenderTarget 建中间纹理时才会用对格式与采样数
            mAllowHDR = other->mAllowHDR;
            mOcclusionCullingEnabled = other->mOcclusionCullingEnabled;
            mUseReversedZ = other->mUseReversedZ;
            mReversedZFallbackLogged = false;
            mTransparentMode = other->mTransparentMode;
            setRenderTarget(other->mRenderTarget);

            mOrder = other->mOrder;
            mCullingMask = other->mOrder;
            mViewport = other->mViewport;
            mClearFlags = other->mClearFlags;
            mClearColor = other->mClearColor;
            mAttachmentClearColors = other->mAttachmentClearColors;
            mClearDepth = other->mClearDepth;
            mClearStencil = other->mClearStencil;
            mViewMatrix = other->mViewMatrix;
            mProjectMatrix = other->mProjectMatrix;
            mIsProjDirty = true;
            ++mProjMVersion;
            mProjectionType = other->mProjectionType;
            mFovY = other->mFovY;
            mAspectRatio = other->mAspectRatio;
            mOrthographicSize = other->mOrthographicSize;
            mFar = other->mFar;
            mNear = other->mNear;
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    void Camera::setAttachmentClearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        if (attachmentIndex >= T3D_MAX_RENDER_TARGET)
        {
            T3D_LOG_ERROR(LOG_TAG_COMPONENT, "Camera : attachment clear color index %u exceeds T3D_MAX_RENDER_TARGET (%u) !",
                attachmentIndex, T3D_MAX_RENDER_TARGET);
            return;
        }

        if (mAttachmentClearColors.size() <= attachmentIndex)
        {
            mAttachmentClearColors.resize(static_cast<size_t>(attachmentIndex) + 1u, mClearColor);
        }
        mAttachmentClearColors[attachmentIndex] = color;
    }

    //--------------------------------------------------------------------------

    void Camera::setAllowHDR(bool allow)
    {
        if (allow == mAllowHDR)
        {
            return;
        }

        mAllowHDR = allow;

        // 已经建好的中间纹理格式不对了，按新设置重建
        if (mOwnsSrcRenderTarget && mRenderTarget != nullptr
            && mRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            releaseSrcRenderTarget();
            setupRenderTexture(mRenderTarget->getRenderWindow());
        }
    }

    //--------------------------------------------------------------------------

    void Camera::setTransparentMode(TransparentMode mode)
    {
        if (mode == mTransparentMode)
        {
            return;
        }

        mTransparentMode = mode;

        // 透明模式切换可能改变中间 RT 的 MSAA 采样数（如 PPLL OIT 一期需要 1x 单采样），按新设置重建
        if (mOwnsSrcRenderTarget && mRenderTarget != nullptr
            && mRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            releaseSrcRenderTarget();
            setupRenderTexture(mRenderTarget->getRenderWindow());
        }
    }

    //--------------------------------------------------------------------------

    void Camera::setUseReversedZ(bool enabled)
    {
        if (enabled == mUseReversedZ)
        {
            return;
        }

        mUseReversedZ = enabled;
        mReversedZFallbackLogged = false;
        mIsProjDirty = true;
        ++mProjMVersion;

        // Reversed-Z 切换会改变中间深度纹理格式（优先 D32F_S8 / D32F），若拥有窗口中间 RT 则重建
        if (mOwnsSrcRenderTarget && mRenderTarget != nullptr
            && mRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            releaseSrcRenderTarget();
            setupRenderTexture(mRenderTarget->getRenderWindow());
        }
    }

    //--------------------------------------------------------------------------

    bool Camera::isReversedZActive() const
    {
        if (!mUseReversedZ)
        {
            return false;
        }

        if (Agent::getInstancePtr() == nullptr)
        {
            return false;
        }

        RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx != nullptr && ctx->getCapabilities().supportsReversedZ)
        {
            return true;
        }

        if (!mReversedZFallbackLogged)
        {
            mReversedZFallbackLogged = true;
            const char *camName = (getGameObject() != nullptr) ? getGameObject()->getName().c_str() : "<unnamed>";
            T3D_LOG_WARNING(LOG_TAG_COMPONENT,
                "Camera [%s] : Reversed-Z requested but active RHI backend does not support [0, 1] clip depth (supportsReversedZ = false), falling back to standard depth.",
                camName);
        }
        return false;
    }

    //--------------------------------------------------------------------------

    Real Camera::getEffectiveClearDepth() const
    {
        return isReversedZActive() ? (REAL_ONE - mClearDepth) : mClearDepth;
    }

    //--------------------------------------------------------------------------

    bool Camera::shouldForceSingleSampleRT() const
    {
        if (mTransparentMode != TransparentMode::kOITLinkedList)
        {
            return false;
        }

        if (Agent::getInstancePtr() == nullptr)
        {
            return false;
        }

        RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
        return (ctx != nullptr && ctx->getCapabilities().supportsOITLinkedList());
    }

    //--------------------------------------------------------------------------

    PixelFormat Camera::chooseColorFormat(RenderWindow *window) const
    {
        const RenderWindowDesc &desc = window->getDescriptor();
        const uint32_t effectiveSampleCount = shouldForceSingleSampleRT() ? 1u : desc.MSAA.Count;

        if (mAllowHDR)
        {
            RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx != nullptr)
            {
                const RHICapabilities &caps = ctx->getCapabilities();
                // 后处理要采样，MSAA 时还要能 resolve
                uint32_t required = kFormatSupportTexture | kFormatSupportRenderTarget;
                if (effectiveSampleCount > 1)
                {
                    required |= kFormatSupportMultisample;
                }

                const PixelFormat candidates[] =
                {
                    PixelFormat::E_PF_R16G16B16A16_FLOAT,
                    PixelFormat::E_PF_R11G11B10_FLOAT,
                };
                for (PixelFormat candidate : candidates)
                {
                    if (caps.supportsFormat(candidate, required))
                    {
                        return candidate;
                    }
                    T3D_LOG_WARNING(LOG_TAG_COMPONENT, "Camera [%s] : HDR format %s is not usable as a %srender target, trying next.",
                        getGameObject()->getName().c_str(), PixelFormatUtil::getName(candidate),
                        effectiveSampleCount > 1 ? "multisampled " : "");
                }
            }

            T3D_LOG_WARNING(LOG_TAG_COMPONENT, "Camera [%s] : no floating-point render target available, falling back to 8-bit, brightness above 1 will be clipped.",
                getGameObject()->getName().c_str());
        }

        switch (desc.ColorDepth)
        {
        case 8:
            return PixelFormat::E_PF_PALETTE8;
        case 16:
            return PixelFormat::E_PF_B5G6R5;
        case 32:
            return PixelFormat::E_PF_B8G8R8A8;
        case 24:
        default:
            return PixelFormat::E_PF_B8G8R8;
        }
    }

    //--------------------------------------------------------------------------

    PixelFormat Camera::chooseDepthFormat(RenderWindow *window) const
    {
        const RenderWindowDesc &desc = window->getDescriptor();
        const uint32_t effectiveSampleCount = shouldForceSingleSampleRT() ? 1u : desc.MSAA.Count;

        if (isReversedZActive())
        {
            RHIContextPtr ctx = (Agent::getInstancePtr() != nullptr) ? T3D_AGENT.getActiveRHIContext() : nullptr;
            if (ctx != nullptr)
            {
                const RHICapabilities &caps = ctx->getCapabilities();
                uint32_t required = kFormatSupportDepthStencil;
                if (effectiveSampleCount > 1u)
                {
                    required |= kFormatSupportMultisample;
                }

                const PixelFormat candidates[] =
                {
                    PixelFormat::E_PF_D32_FLOAT_S8X24_UINT,
                    PixelFormat::E_PF_D32_FLOAT,
                };
                for (PixelFormat candidate : candidates)
                {
                    if (caps.supportsFormat(candidate, required))
                    {
                        return candidate;
                    }
                }
            }

            const char *camName = (getGameObject() != nullptr) ? getGameObject()->getName().c_str() : "<unnamed>";
            T3D_LOG_WARNING(LOG_TAG_COMPONENT,
                "Camera [%s] : floating-point depth format unavailable for Reversed-Z, falling back to D24_UNORM_S8_UINT.",
                camName);
        }

        return PixelFormat::E_PF_D24_UNORM_S8_UINT;
    }

    //--------------------------------------------------------------------------

    void Camera::setupRenderTexture(RenderWindow *window)
    {
        String name = getGameObject()->getName() + "##RT";
        const RenderWindowDesc &desc = window->getDescriptor();
        const bool forceSingleSample = shouldForceSingleSampleRT();
        const uint32_t sampleCount = forceSingleSample ? 1u : desc.MSAA.Count;
        const uint32_t sampleQuality = forceSingleSample ? 0u : desc.MSAA.Quality;
        const PixelFormat format = chooseColorFormat(window);
        const PixelFormat depthFormat = chooseDepthFormat(window);

        // 顏色紋理。后处理要把它当 SRV 采样，必须 shaderReadable。
        RenderTexturePtr renderTexture = T3D_TEXTURE_MGR.createRenderTexture(
            name, desc.Width, desc.Height, format, 1, sampleCount, sampleQuality, true);

        // 深度模板紋理
        name = name + "_DS";
        RenderTexturePtr depthTexture = T3D_TEXTURE_MGR.createRenderTexture(
            name, desc.Width, desc.Height, depthFormat, 1, sampleCount, sampleQuality);

        // 設置原始渲染目標
        mSrcRenderTarget = RenderTarget::create(renderTexture, depthTexture);
        mOwnsSrcRenderTarget = true;
    }

    //--------------------------------------------------------------------------

    TResult Camera::trySetOrder(uint32_t newOrder)
    {
        if (newOrder == mOrder)
        {
            return T3D_OK;
        }

        if (mRegisteredScene == nullptr)
        {
            mOrder = newOrder;
            return T3D_OK;
        }

        TResult ret = mRegisteredScene->updateCameraOrder(this, mOrder, newOrder);
        if (T3D_SUCCEEDED(ret))
        {
            mOrder = newOrder;
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    void Camera::updateOrder(uint32_t newOrder)
    {
        trySetOrder(newOrder);
    }

    //--------------------------------------------------------------------------

    TResult Camera::startInScene(Scene *scene, bool *outNeedsRenderTargetRebind)
    {
        GameObject *go = getGameObject();
        if (go != nullptr)
        {
            mXformNode = static_cast<Transform3D *>(go->getTransformNode());
            mIsViewDirty = true;
            mCachedViewXformVersion = 0;
        }

        if (outNeedsRenderTargetRebind != nullptr)
        {
            *outNeedsRenderTargetRebind = (mRenderTarget == nullptr);
        }

        if (scene != nullptr)
        {
            return scene->addCamera(this);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void Camera::onStart()
    {
        // 优先使用宿主所属 Scene；离线/反序列化时回退到当前场景，若仍为空则由 Scene::onPostLoad 补登记
        GameObject *go = getGameObject();
        Scene *scene = (go != nullptr && go->getScene() != nullptr)
            ? go->getScene()
            : T3D_SCENE_MGR.getCurrentScene().get();
        startInScene(scene);
    }

    //--------------------------------------------------------------------------

    void Camera::onDestroy()
    {
        mXformNode = nullptr;

        if (mRegisteredScene != nullptr)
        {
            Scene *scene = mRegisteredScene;
            scene->removeCamera(this);
        }
        else if (GameObject *go = getGameObject(); go != nullptr && go->getScene() != nullptr)
        {
            go->getScene()->removeCamera(this);
        }
        
        Component::onDestroy();
    }

    //--------------------------------------------------------------------------
}
