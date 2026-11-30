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

#ifndef __T3D_MATH_LIB_H__
#define __T3D_MATH_LIB_H__


#include <T3DMathPrerequisites.h>

#include <T3DReal.h>
#include <T3DDegree.h>
#include <T3DRadian.h>
#include <T3DMath.h>
#include <T3DColor4.h>
#include <T3DColorRGB.h>
#include <T3DColorARGB.h>
#include <T3DColorRGBA.h>
#include <T3DRect.h>
#include <T3DVector2.h>
#include <T3DVector3.h>
#include <T3DVector4.h>
#include <T3DMatrix2.h>
#include <T3DMatrix3.h>
#include <T3DQuaternion.h>
#include <T3DMatrix4.h>
#include <T3DRay.h>
#include <T3DPlane.h>
#include <T3DTriangle.h>
#include <T3DSphere.h>
#include <T3DCapsule.h>
#include <T3DAabb.h>
#include <T3DObb.h>
#include <T3DFrustum.h>

#include <T3DIntrRayTriangle.h>
#include <T3DIntrRayPlane.h>
#include <T3DIntrRaySphere.h>
#include <T3DIntrRayAabb.h>
#include <T3DIntrRayObb.h>
#include <T3DIntrRayCapsule.h>

#include <T3DIntrSphereTriangle.h>
#include <T3DIntrSpherePlane.h>
#include <T3DIntrSphereSphere.h>
#include <T3DIntrSphereObb.h>
#include <T3DIntrSphereAabb.h>

#include <T3DIntrCapsuleCapsule.h>
#include <T3DIntrCapsuleSphere.h>
#include <T3DIntrCapsuleAabb.h>
#include <T3DIntrCapsuleObb.h>
#include <T3DIntrCapsulePlane.h>
#include <T3DIntrCapsuleTriangle.h>

#include <T3DIntrAabbPlane.h>
#include <T3DIntrAabbAabb.h>
#include <T3DIntrAabbObb.h>

#include <T3DIntrObbPlane.h>
#include <T3DIntrObbObb.h>

#include <T3DIntrFrustumAabb.h>
#include <T3DIntrFrustumObb.h>
#include <T3DIntrFrustumSphere.h>
#include <T3DIntrFrustumCapsule.h>

#include <T3DIntrPointSphere.h>
#include <T3DIntrPointAabb.h>
#include <T3DIntrPointObb.h>
#include <T3DIntrPointFrustum.h>
#include <T3DIntrPointCapsule.h>


namespace Tiny3D
{
    /// 值为 0。__T3D_REAL_TYPE__ 等于它时，Real 定义为 float32_t
    #define __T3D_LOW_PRECISION_FLOAT__         0
    /// 值为 1。__T3D_REAL_TYPE__ 等于它时，Real 定义为 float64_t
    #define __T3D_HIGH_PRECISION_FLOAT__        1
    /// 值为 2。__T3D_REAL_TYPE__ 等于它时，Real 定义为 fix32_t
    #define __T3D_LOW_PRECISION_FIX__           2
    /// 值为 3。__T3D_REAL_TYPE__ 等于它时，Real 定义为 fix64_t
    #define __T3D_HIGH_PRECISION_FIX__          3

    /// 当前实数精度选择，展开为 __T3D_LOW_PRECISION_FLOAT__
    #define __T3D_REAL_TYPE__   __T3D_LOW_PRECISION_FLOAT__

    /**
     * \brief 按 __T3D_REAL_TYPE__ 选定的实数类型：__T3D_LOW_PRECISION_FIX__ 时为 fix32_t，__T3D_HIGH_PRECISION_FIX__ 时为 fix64_t，__T3D_LOW_PRECISION_FLOAT__ 时为 float32_t，__T3D_HIGH_PRECISION_FLOAT__ 时为 float64_t
     */
    #if __T3D_REAL_TYPE__ == __T3D_LOW_PRECISION_FIX__
        using Real = fix32_t;
    #elif __T3D_REAL_TYPE__ == __T3D_HIGH_PRECISION_FIX__
        using Real = fix64_t;
    #elif __T3D_REAL_TYPE__ == __T3D_LOW_PRECISION_FLOAT__
        using Real = float32_t;
    #elif __T3D_REAL_TYPE__ == __T3D_HIGH_PRECISION_FLOAT__
        using Real = float64_t;
    #endif


    /// TDegree<Real> 的别名
    using Degree = TDegree<Real>;
    /// TRadian<Real> 的别名
    using Radian = TRadian<Real>;
    /// TMath<Real> 的别名
    using Math = TMath<Real>;

    /// TSize<size_t> 的别名
    using Size = TSize<size_t>;
    /// TSize<Real> 的别名
    using RealSize = TSize<Real>;

    /// TPoint<size_t> 的别名
    using Point = TPoint<size_t>;
    /// TPoint<Real> 的别名
    using RealPoint = TPoint<Real>;

    /// TRect<size_t> 的别名
    using Rect = TRect<size_t>;
    /// TRect<Real> 的别名
    using RealRect = TRect<Real>;

    /// TVector2<Real> 的别名
    using Vector2 = TVector2<Real>;
    /// TVector3<Real> 的别名
    using Vector3 = TVector3<Real>;
    /// TVector4<Real> 的别名
    using Vector4 = TVector4<Real>;
    /// TVector4<float32_t> 的别名
    using Vector4f = TVector4<float32_t>;
    /// TMatrix2<Real> 的别名
    using Matrix2 = TMatrix2<Real>;
    /// TMatrix3<Real> 的别名
    using Matrix3 = TMatrix3<Real>;
    /// TMatrix4<Real> 的别名
    using Matrix4 = TMatrix4<Real>;
    /// TQuaternion<Real> 的别名
    using Quaternion = TQuaternion<Real>;

    /// TRay<Real> 的别名
    using Ray = TRay<Real>;
    /// TTriangle<Real> 的别名
    using Triangle = TTriangle<Real>;
    /// TPlane<Real> 的别名
    using Plane = TPlane<Real>;
    /// TSphere<Real> 的别名
    using Sphere = TSphere<Real>;
    /// TCapsule<Real> 的别名
    using Capsule = TCapsule<Real>;
    /// TAabb<Real> 的别名
    using Aabb = TAabb<Real>;
    /// TObb<Real> 的别名
    using Obb = TObb<Real>;
    /// TFrustum<Real> 的别名
    using Frustum = TFrustum<Real>;

    /// TIntrRayTriangle<Real> 的别名
    using IntrRayTriangle = TIntrRayTriangle<Real>;
    /// TIntrRayPlane<Real> 的别名
    using IntrRayPlane = TIntrRayPlane<Real>;
    /// TIntrRaySphere<Real> 的别名
    using IntrRaySphere = TIntrRaySphere<Real>;
    /// TIntrRayAabb<Real> 的别名
    using IntrRayAabb = TIntrRayAabb<Real>;
    /// TIntrRayObb<Real> 的别名
    using IntrRayObb = TIntrRayObb<Real>;
    /// TIntrRayCapsule<Real> 的别名
    using IntrRayCapsule = TIntrRayCapsule<Real>;

    /// TIntrSphereTriangle<Real> 的别名
    using IntrSphereTriangle = TIntrSphereTriangle<Real>;
    /// TIntrSpherePlane<Real> 的别名
    using IntrSpherePlane = TIntrSpherePlane<Real>;
    /// TIntrSphereSphere<Real> 的别名
    using IntrSphereSphere = TIntrSphereSphere<Real>;
    /// TIntrSphereAabb<Real> 的别名
    using IntrSphereAabb = TIntrSphereAabb<Real>;
    /// TIntrSphereObb<Real> 的别名
    using IntrSphereObb = TIntrSphereObb<Real>;

    /// TIntrCapsuleCapsule<Real> 的别名
    using IntrCapsuleCapsule = TIntrCapsuleCapsule<Real>;
    /// TIntrCapsuleSphere<Real> 的别名
    using IntrCapsuleSphere = TIntrCapsuleSphere<Real>;
    /// TIntrCapsuleAabb<Real> 的别名
    using IntrCapsuleAabb = TIntrCapsuleAabb<Real>;
    /// TIntrCapsuleObb<Real> 的别名
    using IntrCapsuleObb = TIntrCapsuleObb<Real>;
    /// TIntrCapsulePlane<Real> 的别名
    using IntrCapsulePlane = TIntrCapsulePlane<Real>;
    /// TIntrCapsuleTriangle<Real> 的别名
    using IntrCapsuleTriangle = TIntrCapsuleTriangle<Real>;

    /// TIntrAabbPlane<Real> 的别名
    using IntrAabbPlane = TIntrAabbPlane<Real>;
    /// TIntrAabbAabb<Real> 的别名
    using IntrAabbAabb = TIntrAabbAabb<Real>;
    /// TIntrAabbObb<Real> 的别名
    using IntrAabbObb = TIntrAabbObb<Real>;

    /// TIntrObbPlane<Real> 的别名
    using IntrObbPlane = TIntrObbPlane<Real>;
    /// TIntrObbObb<Real> 的别名
    using IntrObbObb = TIntrObbObb<Real>;

    /// TIntrFrustumSphere<Real> 的别名
    using IntrFrustumSphere = TIntrFrustumSphere<Real>;
    /// TIntrFrustumAabb<Real> 的别名
    using IntrFrustumAabb = TIntrFrustumAabb<Real>;
    /// TIntrFrustumObb<Real> 的别名
    using IntrFrustumObb = TIntrFrustumObb<Real>;
    /// TIntrFrustumCapsule<Real> 的别名
    using IntrFrustumCapsule = TIntrFrustumCapsule<Real>;

    /// TIntrPointSphere<Real> 的别名
    using IntrPointSphere = TIntrPointSphere<Real>;
    /// TIntrPointAabb<Real> 的别名
    using IntrPointAabb = TIntrPointAabb<Real>;
    /// TIntrPointObb<Real> 的别名
    using IntrPointObb = TIntrPointObb<Real>;
    /// TIntrPointFrustum<Real> 的别名
    using IntrPointFrustum = TIntrPointFrustum<Real>;
    /// TIntrPointCapsule<Real> 的别名
    using IntrPointCapsule = TIntrPointCapsule<Real>;


    /// 展开为 TReal<Real>::ZERO
    #define REAL_ZERO           TReal<Real>::ZERO
    /// 展开为 TReal<Real>::HALF
    #define REAL_HALF           TReal<Real>::HALF
    /// 展开为 TReal<Real>::ONE
    #define REAL_ONE            TReal<Real>::ONE
    /// 展开为 TReal<Real>::MINUS_ONE
    #define REAL_MINUS_ONE      TReal<Real>::MINUS_ONE
    /// 展开为 TReal<Real>::INF
    #define REAL_INF            TReal<Real>::INF
    /// 展开为 TReal<Real>::MINUS_INF
    #define REAL_MINUS_INF      TReal<Real>::MINUS_INF
    /// 展开为 TReal<Real>::EPSILON
    #define REAL_EPSILON        TReal<Real>::EPSILON
}


#endif  /*__T3D_MATH_LIB_H__*/
