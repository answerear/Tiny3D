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

#include "IntersectionApp.h"
#include <Render/T3DRenderPipeline.h>
#include <cmath>


using namespace Tiny3D;

static int32_t sGlobalFailCount = 0;

IntersectionApp theApp;

const size_t TriVerticesCount = 3;

const Vector3 TriangleVertices0[TriVerticesCount] =
{
    Vector3(-REAL_ONE, -REAL_ONE, REAL_ZERO),
    Vector3( REAL_ONE, -REAL_ONE, REAL_ZERO),
    Vector3( REAL_ZERO, REAL_ONE, REAL_ZERO)
};

const Vector3 TriangleVertices1[TriVerticesCount] =
{
    Vector3(Real(3), -REAL_ONE, REAL_ZERO),
    Vector3(Real(5), -REAL_ONE, REAL_ZERO),
    Vector3(Real(4),  REAL_ONE, REAL_ZERO)
};

const size_t BoxVerticesCount = 8;

const Vector3 BoxVertices0[BoxVerticesCount] =
{
    Vector3( REAL_HALF,  REAL_HALF,  REAL_HALF),
    Vector3( REAL_HALF, -REAL_HALF,  REAL_HALF),
    Vector3(-REAL_HALF,  REAL_HALF,  REAL_HALF),
    Vector3(-REAL_HALF, -REAL_HALF,  REAL_HALF),
    Vector3( REAL_HALF,  REAL_HALF, -REAL_HALF),
    Vector3( REAL_HALF, -REAL_HALF, -REAL_HALF),
    Vector3(-REAL_HALF,  REAL_HALF, -REAL_HALF),
    Vector3(-REAL_HALF, -REAL_HALF, -REAL_HALF),
};

const Vector3 BoxVertices1[BoxVerticesCount] = 
{
    Vector3(Real(4),  REAL_HALF,  REAL_HALF),
    Vector3(Real(4), -REAL_HALF,  REAL_HALF),
    Vector3(Real(3),  REAL_HALF,  REAL_HALF),
    Vector3(Real(3), -REAL_HALF,  REAL_HALF),
    Vector3(Real(4),  REAL_HALF, -REAL_HALF),
    Vector3(Real(4), -REAL_HALF, -REAL_HALF),
    Vector3(Real(3),  REAL_HALF, -REAL_HALF),
    Vector3(Real(3), -REAL_HALF, -REAL_HALF),
};

const Vector3 BoxVertices2[BoxVerticesCount] =
{
    Vector3( REAL_ONE,  REAL_HALF,  REAL_HALF),
    Vector3( REAL_ONE, -REAL_HALF,  REAL_HALF),
    Vector3(REAL_ZERO,  REAL_HALF,  REAL_HALF),
    Vector3(REAL_ZERO, -REAL_HALF,  REAL_HALF),
    Vector3( REAL_ONE,  REAL_HALF, -REAL_HALF),
    Vector3( REAL_ONE, -REAL_HALF, -REAL_HALF),
    Vector3(REAL_ZERO,  REAL_HALF, -REAL_HALF),
    Vector3(REAL_ZERO, -REAL_HALF, -REAL_HALF),
};

const Vector3 BoxVertices3[BoxVerticesCount] =
{
    Vector3(Real(60),  REAL_HALF,  REAL_HALF),
    Vector3(Real(60), -REAL_HALF,  REAL_HALF),
    Vector3(Real(50),  REAL_HALF,  REAL_HALF),
    Vector3(Real(50), -REAL_HALF,  REAL_HALF),
    Vector3(Real(60),  REAL_HALF, -REAL_HALF),
    Vector3(Real(60), -REAL_HALF, -REAL_HALF),
    Vector3(Real(50),  REAL_HALF, -REAL_HALF),
    Vector3(Real(50), -REAL_HALF, -REAL_HALF),
};

// 近胶囊：覆盖原点附近盒体区域
const Capsule CapsuleNear(
    Vector3(REAL_ZERO, -REAL_HALF, REAL_ZERO),
    Vector3(REAL_ZERO,  REAL_HALF, REAL_ZERO),
    REAL_HALF);

// 远胶囊：平移到 x≈3.5，用于 Ray / Sphere / AABB / OBB / Triangle / Capsule 反例
const Capsule CapsuleFar(
    Vector3(Real(3.5f), -REAL_HALF, REAL_ZERO),
    Vector3(Real(3.5f),  REAL_HALF, REAL_ZERO),
    REAL_HALF);

// 更远胶囊：对齐 BoxVertices3，用于 Frustum 反例
const Capsule CapsuleFarFrustum(
    Vector3(Real(55), -REAL_HALF, REAL_ZERO),
    Vector3(Real(55),  REAL_HALF, REAL_ZERO),
    REAL_HALF);

static void printBoolIntrResult(const char *name, bool actual, bool expected,
    const String &objA, const String &objB)
{
    const bool pass = (actual == expected);
    if (pass)
    {
        printf("%s: expected=%d actual=%d [PASS]\n",
            name, expected ? 1 : 0, actual ? 1 : 0);
    }
    else
    {
        ++sGlobalFailCount;
        printf("%s: expected=%d actual=%d [FAIL] | A={%s} | B={%s}\n",
            name, expected ? 1 : 0, actual ? 1 : 0,
            objA.c_str(), objB.c_str());
    }
    fflush(stdout);
}

static void printIntIntrResult(const char *name, int32_t actual, int32_t expected,
    const String &objA, const String &objB)
{
    const bool pass = (actual == expected);
    if (pass)
    {
        printf("%s: expected=%d actual=%d [PASS]\n",
            name, expected, actual);
    }
    else
    {
        ++sGlobalFailCount;
        printf("%s: expected=%d actual=%d [FAIL] | A={%s} | B={%s}\n",
            name, expected, actual,
            objA.c_str(), objB.c_str());
    }
    fflush(stdout);
}

static void checkTestCond(const char *name, bool cond, int32_t &failCount, const char *detail = nullptr)
{
    if (cond)
    {
        printf("%s: [PASS]\n", name);
    }
    else
    {
        ++failCount;
        ++sGlobalFailCount;
        printf("%s: [FAIL]%s%s\n", name, detail != nullptr ? " | " : "", detail != nullptr ? detail : "");
    }
    fflush(stdout);
}

static Frustum buildFrustumFromMatrix(const Matrix4 &m)
{
    Plane plane[E_MAX_FACE];

    plane[E_FACE_LEFT][0] = m[3][0] + m[0][0];
    plane[E_FACE_LEFT][1] = m[3][1] + m[0][1];
    plane[E_FACE_LEFT][2] = m[3][2] + m[0][2];
    plane[E_FACE_LEFT][3] = m[3][3] + m[0][3];

    plane[E_FACE_RIGHT][0] = m[3][0] - m[0][0];
    plane[E_FACE_RIGHT][1] = m[3][1] - m[0][1];
    plane[E_FACE_RIGHT][2] = m[3][2] - m[0][2];
    plane[E_FACE_RIGHT][3] = m[3][3] - m[0][3];

    plane[E_FACE_BOTTOM][0] = m[3][0] + m[1][0];
    plane[E_FACE_BOTTOM][1] = m[3][1] + m[1][1];
    plane[E_FACE_BOTTOM][2] = m[3][2] + m[1][2];
    plane[E_FACE_BOTTOM][3] = m[3][3] + m[1][3];

    plane[E_FACE_TOP][0] = m[3][0] - m[1][0];
    plane[E_FACE_TOP][1] = m[3][1] - m[1][1];
    plane[E_FACE_TOP][2] = m[3][2] - m[1][2];
    plane[E_FACE_TOP][3] = m[3][3] - m[1][3];

    plane[E_FACE_NEAR][0] = m[3][0] + m[2][0];
    plane[E_FACE_NEAR][1] = m[3][1] + m[2][1];
    plane[E_FACE_NEAR][2] = m[3][2] + m[2][2];
    plane[E_FACE_NEAR][3] = m[3][3] + m[2][3];

    plane[E_FACE_FAR][0] = m[3][0] - m[2][0];
    plane[E_FACE_FAR][1] = m[3][1] - m[2][1];
    plane[E_FACE_FAR][2] = m[3][2] - m[2][2];
    plane[E_FACE_FAR][3] = m[3][3] - m[2][3];

    Frustum frustum;
    for (int32_t i = 0; i < E_MAX_FACE; ++i)
    {
        plane[i].normalize();
        frustum.setFace(static_cast<Face>(i), plane[i]);
    }
    return frustum;
}

IntersectionApp::IntersectionApp()
{
}

IntersectionApp::~IntersectionApp()
{
}


/*******************************************************************************

                                    Y
                                    |
                                    |
                                    |
                                    |
                                    |
                                    |
                                    |
                                    |
                                    |
                                    |______________________________ X
                                   / 
                                  /  O
                                 /
                                /
                               /
                              /
                             /
                            /
                           -Z

 ******************************************************************************/
TResult IntersectionApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    // 射线和三角形相交检测
    testRayTriangle();

    // 射线和平面相交检测
    testRayPlane();

    // 射线和球体相交检测
    testRaySphere();

    // 射线和AABB相交检测
    testRayAabb();

    // 射线和OBB相交检测
    testRayObb();

    // 两个球相交检测
    testSphereSphere();

    // 球和平面相交检测
    testSpherePlane();

    // AABB和平面相交检测
    testAabbPlane();

    // OBB和平面相交检测
    testObbPlane();

    // 视锥体和球相交检测
    testFrustumSphere();

    // 视锥体和AABB相交检测
    testFrustumAabb();

    // 视锥体和OBB相交检测
    testFrustumObb();

    // 射线和胶囊体相交检测
    testRayCapsule();

    // 胶囊体和球体相交检测
    testCapsuleSphere();

    // 胶囊体和AABB相交检测
    testCapsuleAabb();

    // 胶囊体和OBB相交检测
    testCapsuleObb();

    // 胶囊体和平面相交检测
    testCapsulePlane();

    // 胶囊体和三角形相交检测
    testCapsuleTriangle();

    // 两个胶囊体相交检测
    testCapsuleCapsule();

    // 视锥体和胶囊体相交检测
    testFrustumCapsule();

    // E-01：投影矩阵近/远平面与视锥边界临界点测试
    testFrustumProjectionPlanes();

    // E-08：版本号同步、树节点摘除与管线剔除测试
    testBoundAndFrustumSync();

    printf("=== IntersectionApp Summary: totalFailures=%d ===\n", sGlobalFailCount);
    return (sGlobalFailCount == 0) ? T3D_OK : T3D_ERR_FAIL;
}

void IntersectionApp::applicationDidEnterBackground()
{
}

void IntersectionApp::applicationWillEnterForeground()
{
}

void IntersectionApp::applicationWillTerminate()
{

}

void IntersectionApp::applicationLowMemory()
{

}

void IntersectionApp::testRayTriangle()
{
    // 位于 (0, 0, 5) 位置起点，朝向 -Z 方向的射线
    Ray ray(
        Vector3(REAL_ZERO, REAL_ZERO, Real(5)),
        Vector3::NEGATIVE_UNIT_Z * Real(1000));

    // Triangle #0
    Triangle triangle0(TriangleVertices0);

    // 这个Ray和Triangle是相交的
    IntrRayTriangle intr(ray, triangle0);
    printBoolIntrResult("Ray and Triangle #0", intr.test(), true,
        ray.getDebugString(), triangle0.getDebugString());

    // Triangle #1
    Triangle triangle1(TriangleVertices1);

    // 这个Ray和Triangle是不相交的
    intr.setTriangle(&triangle1);
    printBoolIntrResult("Ray and Triangle #1", intr.test(), false,
        ray.getDebugString(), triangle1.getDebugString());
}

void IntersectionApp::testRayPlane()
{
    // 位于 (0, 0, 5) 位置起点，朝向 -Z 方向的射线
    Ray ray(
        Vector3(REAL_ZERO, REAL_ZERO, Real(5)),
        Vector3::NEGATIVE_UNIT_Z * Real(1000));

    // Plane #0
    Plane plane0(
        TriangleVertices0[0], 
        TriangleVertices0[1], 
        TriangleVertices0[2]);

    // 这个Ray和Plane是相交的
    IntrRayPlane intr(ray, plane0);
    printBoolIntrResult("Ray and Plane #0", intr.test(), true,
        ray.getDebugString(), plane0.getDebugString());

    // Plane #1
    Plane plane1(
        Vector3(Real(4), REAL_ONE, REAL_ONE), 
        Vector3(Real(4), -REAL_ONE, REAL_ZERO),
        Vector3(Real(4), REAL_ONE, REAL_ZERO));

    // 这个Ray和Plane是不相交的
    intr.setPlane(&plane1);
    printBoolIntrResult("Ray and Plane #1", intr.test(), false,
        ray.getDebugString(), plane1.getDebugString());
}

void IntersectionApp::testRaySphere()
{
    // 位于 (0, 0, 5) 位置起点，朝向 -Z 方向的射线
    Ray ray(
        Vector3(REAL_ZERO, REAL_ZERO, Real(5)),
        Vector3::NEGATIVE_UNIT_Z * Real(1000));

    // Sphere #0
    Sphere sphere0;
    sphere0.build(BoxVertices0, BoxVerticesCount);

    // 这个Ray和Sphere是相交的
    IntrRaySphere intr(ray, sphere0);
    printBoolIntrResult("Ray and Sphere #0", intr.test(), true,
        ray.getDebugString(), sphere0.getDebugString());

    // Sphere #1
    Sphere sphere1;
    sphere1.build(BoxVertices1, BoxVerticesCount);

    // 这个Ray和Sphere是不相交的
    intr.setSphere(&sphere1);
    printBoolIntrResult("Ray and Sphere #1", intr.test(), false,
        ray.getDebugString(), sphere1.getDebugString());
}


void IntersectionApp::testRayAabb()
{
    // 位于 (0, 0, 5) 位置起点，朝向 -Z 方向的射线
    Ray ray(
        Vector3(REAL_ZERO, REAL_ZERO, Real(5)), 
        Vector3::NEGATIVE_UNIT_Z * Real(1000));

    // AABB #0
    Aabb box0;
    box0.build(BoxVertices0, BoxVerticesCount);

    // 这个Ray和AABB是相交的
    IntrRayAabb intr(ray, box0);
    printBoolIntrResult("Ray and AABB #0", intr.test(), true,
        ray.getDebugString(), box0.getDebugString());

    // AABB #1
    Aabb box1;
    box1.build(BoxVertices1, BoxVerticesCount);

    // 这个Ray和AABB是不相交的
    intr.setAabb(&box1);
    printBoolIntrResult("Ray and AABB #1", intr.test(), false,
        ray.getDebugString(), box1.getDebugString());
}

void IntersectionApp::testRayObb()
{
    // 位于 (0, 0, 5) 位置起点，朝向 -Z 方向的射线
    Ray ray(
        Vector3(REAL_ZERO, REAL_ZERO, Real(5)),
        Vector3::NEGATIVE_UNIT_Z * Real(1000));

    // 构造旋转矩阵
    Matrix3 m;
    m.fromAxisAngle(Vector3::UNIT_Y, Radian(Degree(30).valueRadians()));

    Vector3 points[BoxVerticesCount];
    size_t i = 0;
    for (i = 0; i < BoxVerticesCount; ++i)
    {
        points[i] = m * BoxVertices0[i];
    }

    // OBB #0
    Obb box0;
    box0.build(points, BoxVerticesCount);
    
    // 这个Ray和OBB是相交的
    IntrRayObb intr(ray, box0);
    printBoolIntrResult("Ray and OBB #0", intr.test(), true,
        ray.getDebugString(), box0.getDebugString());

    for (i = 0; i < BoxVerticesCount; ++i)
    {
        points[i] = m * BoxVertices1[i];
    }

    // OBB #1
    Obb box1;
    box1.build(points, BoxVerticesCount);

    // 这个Ray和OBB是不相交的
    intr.setObb(&box1);
    printBoolIntrResult("Ray and OBB #1", intr.test(), false,
        ray.getDebugString(), box1.getDebugString());
}

void IntersectionApp::testSphereSphere()
{
    // Sphere #0
    Sphere sphere0;
    sphere0.build(BoxVertices0, BoxVerticesCount);

    // Sphere #1
    Sphere sphere1;
    sphere1.build(BoxVertices2, BoxVerticesCount);

    // 这两个sphere是相交的
    IntrSphereSphere intr(sphere0, sphere1);
    printBoolIntrResult("Sphere #0 and Sphere #1", intr.test(), true,
        sphere0.getDebugString(), sphere1.getDebugString());

    // Sphere #2
    Sphere sphere2;
    sphere2.build(BoxVertices1, BoxVerticesCount);

    // 这两个sphere是不相交的
    intr.setSphere1(&sphere2);
    printBoolIntrResult("Sphere #0 and Sphere #2", intr.test(), false,
        sphere0.getDebugString(), sphere2.getDebugString());
}

void IntersectionApp::testSpherePlane()
{
    // Sphere
    Sphere sphere;
    sphere.build(BoxVertices0, BoxVerticesCount);

    // Plane #0
    Plane plane0(
        TriangleVertices0[0],
        TriangleVertices0[1],
        TriangleVertices0[2]);

    // 这个Sphere和Plane是相交的 → 0
    IntrSpherePlane intr(sphere, plane0);
    printIntIntrResult("Sphere and Plane #0", intr.test(), 0,
        sphere.getDebugString(), plane0.getDebugString());

    // Plane #1：x=4，法线 +X，球完全在背面 → -1
    Plane plane1(
        Vector3(Real(4), REAL_ONE, REAL_ONE),
        Vector3(Real(4), -REAL_ONE, REAL_ZERO),
        Vector3(Real(4), REAL_ONE, REAL_ZERO));

    // 这个Sphere和Plane是不相交的
    intr.setPlane(&plane1);
    printIntIntrResult("Sphere and Plane #1", intr.test(), -1,
        sphere.getDebugString(), plane1.getDebugString());
}

void IntersectionApp::testAabbPlane()
{
    // Box
    Aabb box;
    box.build(BoxVertices0, BoxVerticesCount);

    // Plane #0
    Plane plane0(
        TriangleVertices0[0],
        TriangleVertices0[1],
        TriangleVertices0[2]);

    // 这个AABB和Plane是相交的 → 0
    IntrAabbPlane intr(box, plane0);
    printIntIntrResult("AABB and Plane #0", intr.test(), 0,
        box.getDebugString(), plane0.getDebugString());

    // Plane #1：x=4，法线 +X，AABB 完全在背面 → -1
    Plane plane1(
        Vector3(Real(4), REAL_ONE, REAL_ONE),
        Vector3(Real(4), -REAL_ONE, REAL_ZERO),
        Vector3(Real(4), REAL_ONE, REAL_ZERO));

    // 这个AABB和Plane是不相交的
    intr.setPlane(&plane1);
    printIntIntrResult("AABB and Plane #1", intr.test(), -1,
        box.getDebugString(), plane1.getDebugString());
}

void IntersectionApp::testObbPlane()
{
    // 构造旋转矩阵
    Matrix3 m;
    m.fromAxisAngle(Vector3::UNIT_Y, Radian(Degree(30).valueRadians()));

    Vector3 points[BoxVerticesCount];
    size_t i = 0;
    for (i = 0; i < BoxVerticesCount; ++i)
    {
        points[i] = m * BoxVertices0[i];
    }

    // OBB
    Obb box;
    box.build(points, BoxVerticesCount);

    // Plane #0
    Plane plane0(
        TriangleVertices0[0],
        TriangleVertices0[1],
        TriangleVertices0[2]);

    // 这个OBB和Plane是相交的 → 0
    IntrObbPlane intr(box, plane0);
    printIntIntrResult("OBB and Plane #0", intr.test(), 0,
        box.getDebugString(), plane0.getDebugString());

    // Plane #1：x=5，法线 +X，OBB 完全在背面 → -1
    Plane plane1(
        Vector3(Real(5), REAL_ONE, REAL_ONE),
        Vector3(Real(5), -REAL_ONE, REAL_ZERO),
        Vector3(Real(5), REAL_ONE, REAL_ZERO));

    // 这个OBB和Plane是不相交的
    intr.setPlane(&plane1);
    printIntIntrResult("OBB and Plane #1", intr.test(), -1,
        box.getDebugString(), plane1.getDebugString());
}

void IntersectionApp::testFrustumSphere()
{
    Frustum frustum;
    buildFrustum(frustum);

    // Sphere #0
    Sphere sphere0;
    sphere0.build(BoxVertices0, BoxVerticesCount);

    // 这个Frustum和Sphere是相交的
    IntrFrustumSphere intr(frustum, sphere0);
    printBoolIntrResult("Frustum and Sphere #0", intr.test(), true,
        frustum.getDebugString(), sphere0.getDebugString());

    // Sphere #1
    Sphere sphere1;
    sphere1.build(BoxVertices3, BoxVerticesCount);

    // 这个Frustum和Sphere是不相交的
    intr.setSphere(&sphere1);
    printBoolIntrResult("Frustum and Sphere #1", intr.test(), false,
        frustum.getDebugString(), sphere1.getDebugString());
}

void IntersectionApp::testFrustumAabb()
{
    Frustum frustum;
    buildFrustum(frustum);

    // AABB #0
    Aabb box0;
    box0.build(BoxVertices0, BoxVerticesCount);

    // 这个Frustum和AABB是相交的
    IntrFrustumAabb intr(frustum, box0);
    printBoolIntrResult("Frustum and AABB #0", intr.test(), true,
        frustum.getDebugString(), box0.getDebugString());

    // AABB #1
    Aabb box1;
    box1.build(BoxVertices3, BoxVerticesCount);

    // 这个Frustum和AABB是不相交的
    intr.setBox(&box1);
    printBoolIntrResult("Frustum and AABB #1", intr.test(), false,
        frustum.getDebugString(), box1.getDebugString());
}

void IntersectionApp::testFrustumObb()
{
    Frustum frustum;
    buildFrustum(frustum);

    // 构造旋转矩阵
    Matrix3 m;
    m.fromAxisAngle(Vector3::UNIT_Y, Radian(Degree(30).valueRadians()));

    Vector3 points[BoxVerticesCount];
    size_t i = 0;
    for (i = 0; i < BoxVerticesCount; ++i)
    {
        points[i] = m * BoxVertices0[i];
    }

    // OBB #0
    Obb box0;
    box0.build(points, BoxVerticesCount);

    // 这个Frustum和OBB是相交的
    IntrFrustumObb intr(frustum, box0);
    printBoolIntrResult("Frustum and OBB #0", intr.test(), true,
        frustum.getDebugString(), box0.getDebugString());

    for (i = 0; i < BoxVerticesCount; ++i)
    {
        points[i] = m * BoxVertices3[i];
    }

    // OBB #1
    Obb box1;
    box1.build(points, BoxVerticesCount);

    // 这个Frustum和OBB是不相交的
    intr.setBox(&box1);
    printBoolIntrResult("Frustum and OBB #1", intr.test(), false,
        frustum.getDebugString(), box1.getDebugString());
}

void IntersectionApp::testRayCapsule()
{
    // 位于 (0, 0, 5) 位置起点，朝向 -Z 方向的射线
    Ray ray(
        Vector3(REAL_ZERO, REAL_ZERO, Real(5)),
        Vector3::NEGATIVE_UNIT_Z * Real(1000));

    // 这个 Ray 和近胶囊是相交的
    IntrRayCapsule intr(ray, CapsuleNear);
    printBoolIntrResult("Ray and Capsule #0", intr.test(), true,
        ray.getDebugString(), CapsuleNear.getDebugString());

    // 这个 Ray 和远胶囊是不相交的
    intr.setCapsule(&CapsuleFar);
    printBoolIntrResult("Ray and Capsule #1", intr.test(), false,
        ray.getDebugString(), CapsuleFar.getDebugString());
}

void IntersectionApp::testCapsuleSphere()
{
    Sphere sphere0;
    sphere0.build(BoxVertices0, BoxVerticesCount);

    // 近胶囊与 Sphere #0 相交
    IntrCapsuleSphere intr(CapsuleNear, sphere0);
    printBoolIntrResult("Capsule #0 and Sphere #0", intr.test(), true,
        CapsuleNear.getDebugString(), sphere0.getDebugString());

    Sphere sphere1;
    sphere1.build(BoxVertices1, BoxVerticesCount);

    // 近胶囊与 Sphere #1 不相交
    intr.setSphere(&sphere1);
    printBoolIntrResult("Capsule #0 and Sphere #1", intr.test(), false,
        CapsuleNear.getDebugString(), sphere1.getDebugString());
}

void IntersectionApp::testCapsuleAabb()
{
    Aabb box0;
    box0.build(BoxVertices0, BoxVerticesCount);

    // 近胶囊与 AABB #0 相交
    IntrCapsuleAabb intr(CapsuleNear, box0);
    printBoolIntrResult("Capsule #0 and AABB #0", intr.test(), true,
        CapsuleNear.getDebugString(), box0.getDebugString());

    Aabb box1;
    box1.build(BoxVertices1, BoxVerticesCount);

    // 近胶囊与 AABB #1 不相交
    intr.setBox(&box1);
    printBoolIntrResult("Capsule #0 and AABB #1", intr.test(), false,
        CapsuleNear.getDebugString(), box1.getDebugString());
}

void IntersectionApp::testCapsuleObb()
{
    Matrix3 m;
    m.fromAxisAngle(Vector3::UNIT_Y, Radian(Degree(30).valueRadians()));

    Vector3 points[BoxVerticesCount];
    size_t i = 0;
    for (i = 0; i < BoxVerticesCount; ++i)
    {
        points[i] = m * BoxVertices0[i];
    }

    Obb box0;
    box0.build(points, BoxVerticesCount);

    // 近胶囊与 OBB #0 相交
    IntrCapsuleObb intr(CapsuleNear, box0);
    printBoolIntrResult("Capsule #0 and OBB #0", intr.test(), true,
        CapsuleNear.getDebugString(), box0.getDebugString());

    for (i = 0; i < BoxVerticesCount; ++i)
    {
        points[i] = m * BoxVertices1[i];
    }

    Obb box1;
    box1.build(points, BoxVerticesCount);

    // 近胶囊与 OBB #1 不相交
    intr.setBox(&box1);
    printBoolIntrResult("Capsule #0 and OBB #1", intr.test(), false,
        CapsuleNear.getDebugString(), box1.getDebugString());
}

void IntersectionApp::testCapsulePlane()
{
    // Plane #0：由 TriangleVertices0 构成，近胶囊与之相交 → 0
    Plane plane0(
        TriangleVertices0[0],
        TriangleVertices0[1],
        TriangleVertices0[2]);

    IntrCapsulePlane intr(CapsuleNear, plane0);
    printIntIntrResult("Capsule #0 and Plane #0", intr.test(), 0,
        CapsuleNear.getDebugString(), plane0.getDebugString());

    // Plane #1：x=4，法线 +X，近胶囊完全在背面 → -1
    Plane plane1(
        Vector3(Real(4), REAL_ONE, REAL_ONE),
        Vector3(Real(4), -REAL_ONE, REAL_ZERO),
        Vector3(Real(4), REAL_ONE, REAL_ZERO));

    intr.setPlane(&plane1);
    printIntIntrResult("Capsule #0 and Plane #1", intr.test(), -1,
        CapsuleNear.getDebugString(), plane1.getDebugString());
}

void IntersectionApp::testCapsuleTriangle()
{
    Triangle triangle0(TriangleVertices0);

    // 近胶囊与 Triangle #0 相交
    IntrCapsuleTriangle intr(CapsuleNear, triangle0);
    printBoolIntrResult("Capsule #0 and Triangle #0", intr.test(), true,
        CapsuleNear.getDebugString(), triangle0.getDebugString());

    Triangle triangle1(TriangleVertices1);

    // 近胶囊与 Triangle #1 不相交
    intr.setTriangle(&triangle1);
    printBoolIntrResult("Capsule #0 and Triangle #1", intr.test(), false,
        CapsuleNear.getDebugString(), triangle1.getDebugString());
}

void IntersectionApp::testCapsuleCapsule()
{
    // 另一近胶囊：沿 X 轻微偏移，仍与 CapsuleNear 相交
    Capsule capsuleOverlap(
        Vector3(REAL_HALF, -REAL_HALF, REAL_ZERO),
        Vector3(REAL_HALF,  REAL_HALF, REAL_ZERO),
        REAL_HALF);

    IntrCapsuleCapsule intr(CapsuleNear, capsuleOverlap);
    printBoolIntrResult("Capsule #0 and Capsule #1", intr.test(), true,
        CapsuleNear.getDebugString(), capsuleOverlap.getDebugString());

    // 近胶囊与远胶囊不相交
    intr.setCapsule1(&CapsuleFar);
    printBoolIntrResult("Capsule #0 and Capsule #2", intr.test(), false,
        CapsuleNear.getDebugString(), CapsuleFar.getDebugString());
}

void IntersectionApp::testFrustumCapsule()
{
    Frustum frustum;
    buildFrustum(frustum);

    // Frustum 与近胶囊相交
    IntrFrustumCapsule intr(frustum, CapsuleNear);
    printBoolIntrResult("Frustum and Capsule #0", intr.test(), true,
        frustum.getDebugString(), CapsuleNear.getDebugString());

    // Frustum 与更远胶囊不相交
    intr.setCapsule(&CapsuleFarFrustum);
    printBoolIntrResult("Frustum and Capsule #1", intr.test(), false,
        frustum.getDebugString(), CapsuleFarFrustum.getDebugString());
}

void IntersectionApp::buildFrustum(Frustum &frustum)
{
    // 构造Frustum的六个平面

    // 近平面
    Plane n(Vector3::NEGATIVE_UNIT_Z, Vector3(0, 0, 10));

    // 远平面
    Plane f(Vector3::UNIT_Z, Vector3(0, 0, -10));

    // 上平面
    Matrix3 m0(Vector3::UNIT_X, Radian(Math::PI / Real(6.0f)));
    Vector3 axis0 = m0 * Vector3::NEGATIVE_UNIT_Y;
    Plane top(axis0, Vector3(0, 10, 0));

    // 下平面
    Matrix3 m1(Vector3::UNIT_X, -Radian(Math::PI / Real(6.0f)));
    Vector3 axis1 = m1 * Vector3::UNIT_Y;
    Plane bottom(axis1, Vector3(0, -10, 0));

    // 左平面
    Matrix3 m2(Vector3::UNIT_Y, Radian(Math::PI / Real(6.0f)));
    Vector3 axis2 = m2 * Vector3::UNIT_X;
    Plane left(axis2, Vector3(-10, 0, 0));

    // 右平面
    Matrix3 m3(Vector3::UNIT_Y, -Radian(Math::PI / Real(6.0f)));
    Vector3 axis3 = m3 * Vector3::NEGATIVE_UNIT_X;
    Plane right(axis3, Vector3(10, 0, 0));

    // Frustum
    frustum.setFace(E_FACE_NEAR, n);
    frustum.setFace(E_FACE_FAR, f);
    frustum.setFace(E_FACE_TOP, top);
    frustum.setFace(E_FACE_BOTTOM, bottom);
    frustum.setFace(E_FACE_LEFT, left);
    frustum.setFace(E_FACE_RIGHT, right);
}

void IntersectionApp::testFrustumProjectionPlanes()
{
    printf("\n=== E-01 Frustum Projection Planes Unit Tests ===\n");
    int32_t fails = 0;

    auto approxVec3 = [](const Vector3 &a, const Vector3 &b, Real eps = Real(1e-3f)) -> bool
    {
        return (a - b).length() <= eps;
    };

    const Real epsR = Real(0.005f);

    // 1. Perspective RH (camera at origin looking down -Z)
    {
        Matrix4 proj(false);
        const Radian fovY(Math::PI / Real(3.0f));
        const Real aspect = Real(4.0f / 3.0f);
        const Real zNear = Real(1.0f);
        const Real zFar = Real(100.0f);
        proj.perspective_RH(fovY, aspect, zNear, zFar);
        Frustum f = buildFrustumFromMatrix(proj);

        auto testSph = [&](const Vector3 &c, Real r) -> bool
        {
            Sphere s(c, r);
            IntrFrustumSphere intr(&f, &s);
            return intr.test();
        };

        checkTestCond("PerspRH near inside (-1.02)", testSph(Vector3(0, 0, Real(-1.02f)), epsR) == true, fails);
        checkTestCond("PerspRH near outside (-0.98)", testSph(Vector3(0, 0, Real(-0.98f)), epsR) == false, fails);
        checkTestCond("PerspRH far inside (-99.98)", testSph(Vector3(0, 0, Real(-99.98f)), epsR) == true, fails);
        checkTestCond("PerspRH far outside (-100.02)", testSph(Vector3(0, 0, Real(-100.02f)), epsR) == false, fails);
        checkTestCond("PerspRH behind camera (+5)", testSph(Vector3(0, 0, Real(5.0f)), epsR) == false, fails);

        // At depth z = -10, halfH = 10 * tan(30 deg), halfW = halfH * aspect
        const Real halfH = Real(10.0f) * Math::tan(fovY * REAL_HALF);
        const Real halfW = halfH * aspect;
        checkTestCond("PerspRH top inside", testSph(Vector3(0, halfH - Real(0.05f), Real(-10.0f)), epsR) == true, fails);
        checkTestCond("PerspRH top outside", testSph(Vector3(0, halfH + Real(0.05f), Real(-10.0f)), epsR) == false, fails);
        checkTestCond("PerspRH bottom inside", testSph(Vector3(0, -halfH + Real(0.05f), Real(-10.0f)), epsR) == true, fails);
        checkTestCond("PerspRH bottom outside", testSph(Vector3(0, -halfH - Real(0.05f), Real(-10.0f)), epsR) == false, fails);
        checkTestCond("PerspRH right inside", testSph(Vector3(halfW - Real(0.05f), 0, Real(-10.0f)), epsR) == true, fails);
        checkTestCond("PerspRH right outside", testSph(Vector3(halfW + Real(0.05f), 0, Real(-10.0f)), epsR) == false, fails);
        checkTestCond("PerspRH left inside", testSph(Vector3(-halfW + Real(0.05f), 0, Real(-10.0f)), epsR) == true, fails);
        checkTestCond("PerspRH left outside", testSph(Vector3(-halfW - Real(0.05f), 0, Real(-10.0f)), epsR) == false, fails);
    }

    // 2. Perspective LH (camera at origin looking down +Z)
    {
        Matrix4 proj(false);
        const Radian fovY(Math::PI / Real(3.0f));
        const Real aspect = Real(4.0f / 3.0f);
        const Real zNear = Real(1.0f);
        const Real zFar = Real(100.0f);
        proj.perspective_LH(fovY, aspect, zNear, zFar);
        Frustum f = buildFrustumFromMatrix(proj);

        auto testSph = [&](const Vector3 &c, Real r) -> bool
        {
            Sphere s(c, r);
            IntrFrustumSphere intr(&f, &s);
            return intr.test();
        };

        checkTestCond("PerspLH near inside (+1.02)", testSph(Vector3(0, 0, Real(1.02f)), epsR) == true, fails);
        checkTestCond("PerspLH near outside (+0.98)", testSph(Vector3(0, 0, Real(0.98f)), epsR) == false, fails);
        checkTestCond("PerspLH far inside (+99.98)", testSph(Vector3(0, 0, Real(99.98f)), epsR) == true, fails);
        checkTestCond("PerspLH far outside (+100.02)", testSph(Vector3(0, 0, Real(100.02f)), epsR) == false, fails);
        checkTestCond("PerspLH behind camera (-5)", testSph(Vector3(0, 0, Real(-5.0f)), epsR) == false, fails);

        const Real halfH = Real(10.0f) * Math::tan(fovY * REAL_HALF);
        const Real halfW = halfH * aspect;
        checkTestCond("PerspLH top inside", testSph(Vector3(0, halfH - Real(0.05f), Real(10.0f)), epsR) == true, fails);
        checkTestCond("PerspLH top outside", testSph(Vector3(0, halfH + Real(0.05f), Real(10.0f)), epsR) == false, fails);
        checkTestCond("PerspLH right inside", testSph(Vector3(halfW - Real(0.05f), 0, Real(10.0f)), epsR) == true, fails);
        checkTestCond("PerspLH right outside", testSph(Vector3(halfW + Real(0.05f), 0, Real(10.0f)), epsR) == false, fails);
    }

    // 3. Orthographic RH (width=20, height=10 -> x in [-10, 10], y in [-5, 5], z in [-50, -1])
    {
        Matrix4 proj(false);
        proj.orthographic_RH(Real(20.0f), Real(10.0f), Real(1.0f), Real(50.0f));
        Frustum f = buildFrustumFromMatrix(proj);

        auto testSph = [&](const Vector3 &c, Real r) -> bool
        {
            Sphere s(c, r);
            IntrFrustumSphere intr(&f, &s);
            return intr.test();
        };

        checkTestCond("OrthoRH near inside (-1.02)", testSph(Vector3(0, 0, Real(-1.02f)), epsR) == true, fails);
        checkTestCond("OrthoRH near outside (-0.98)", testSph(Vector3(0, 0, Real(-0.98f)), epsR) == false, fails);
        checkTestCond("OrthoRH far inside (-49.98)", testSph(Vector3(0, 0, Real(-49.98f)), epsR) == true, fails);
        checkTestCond("OrthoRH far outside (-50.02)", testSph(Vector3(0, 0, Real(-50.02f)), epsR) == false, fails);
        checkTestCond("OrthoRH right inside (9.95)", testSph(Vector3(Real(9.95f), 0, Real(-10.0f)), epsR) == true, fails);
        checkTestCond("OrthoRH right outside (10.05)", testSph(Vector3(Real(10.05f), 0, Real(-10.0f)), epsR) == false, fails);
        checkTestCond("OrthoRH top inside (4.95)", testSph(Vector3(0, Real(4.95f), Real(-10.0f)), epsR) == true, fails);
        checkTestCond("OrthoRH top outside (5.05)", testSph(Vector3(0, Real(5.05f), Real(-10.0f)), epsR) == false, fails);
    }

    // 4. Orthographic LH (width=20, height=10 -> x in [-10, 10], y in [-5, 5], z in [1, 50])
    {
        Matrix4 proj(false);
        proj.orthographic_LH(Real(20.0f), Real(10.0f), Real(1.0f), Real(50.0f));
        Frustum f = buildFrustumFromMatrix(proj);

        auto testSph = [&](const Vector3 &c, Real r) -> bool
        {
            Sphere s(c, r);
            IntrFrustumSphere intr(&f, &s);
            return intr.test();
        };

        checkTestCond("OrthoLH near inside (+1.02)", testSph(Vector3(0, 0, Real(1.02f)), epsR) == true, fails);
        checkTestCond("OrthoLH near outside (+0.98)", testSph(Vector3(0, 0, Real(0.98f)), epsR) == false, fails);
        checkTestCond("OrthoLH far inside (+49.98)", testSph(Vector3(0, 0, Real(49.98f)), epsR) == true, fails);
        checkTestCond("OrthoLH far outside (+50.02)", testSph(Vector3(0, 0, Real(50.02f)), epsR) == false, fails);
        checkTestCond("OrthoLH left inside (-9.95)", testSph(Vector3(Real(-9.95f), 0, Real(10.0f)), epsR) == true, fails);
        checkTestCond("OrthoLH left outside (-10.05)", testSph(Vector3(Real(-10.05f), 0, Real(10.0f)), epsR) == false, fails);
    }

    // 5. End-to-end Camera + FrustumBound near/far check for Perspective and Orthographic
    {
        ScenePtr scene = T3D_SCENE_MGR.createScene("FrustumProjTestScene");
        scene->init();
        T3D_SCENE_MGR.setCurrentScene(scene);

        GameObjectPtr camObj = GameObject::create("ProjCam");
        Transform3D *camXform = camObj->addComponent<Transform3D>();
        scene->getRootTransform()->addChild(camXform);
        camXform->setPosition(Vector3::ZERO);

        Camera *cam = camObj->addComponent<Camera>();
        cam->setProjectionType(Camera::Projection::kPerspective);
        cam->setFovY(Radian(Math::PI / Real(3.0f)));
        cam->setAspectRatio(Real(1.0f));
        cam->setNearPlaneDistance(Real(2.0f));
        cam->setFarPlaneDistance(Real(20.0f));
        FrustumBound *frustum = camObj->addComponent<FrustumBound>();

        GameObjectPtr targetObj = GameObject::create("ProjTarget");
        Transform3D *targetXform = targetObj->addComponent<Transform3D>();
        scene->getRootTransform()->addChild(targetXform);
        SphereBound *targetSph = targetObj->addComponent<SphereBound>();
        targetSph->setParams(Vector3::ZERO, Real(0.1f));

#if (T3D_COORDINATION_RH)
        const Real fwdSign = Real(-1.0f);
#else
        const Real fwdSign = Real(1.0f);
#endif
        targetXform->setPosition(Vector3(0, 0, fwdSign * Real(2.5f)));
        checkTestCond("Camera+FrustumBound Persp near inside", frustum->test(targetSph) == true, fails);
        targetXform->setPosition(Vector3(0, 0, fwdSign * Real(1.5f)));
        checkTestCond("Camera+FrustumBound Persp near outside", frustum->test(targetSph) == false, fails);
        targetXform->setPosition(Vector3(0, 0, fwdSign * Real(19.5f)));
        checkTestCond("Camera+FrustumBound Persp far inside", frustum->test(targetSph) == true, fails);
        targetXform->setPosition(Vector3(0, 0, fwdSign * Real(20.5f)));
        checkTestCond("Camera+FrustumBound Persp far outside", frustum->test(targetSph) == false, fails);

        // Switch camera to Orthographic without calling update() -> immediate sync
        cam->setProjectionType(Camera::Projection::kOrthographic);
        cam->setOrthographicSize(Real(5.0f));
        cam->setAspectRatio(Real(2.0f));
        cam->setNearPlaneDistance(Real(1.0f));
        cam->setFarPlaneDistance(Real(30.0f));

        targetXform->setPosition(Vector3(Real(9.5f), Real(4.5f), fwdSign * Real(15.0f)));
        checkTestCond("Camera+FrustumBound Ortho edge inside", frustum->test(targetSph) == true, fails);
        targetXform->setPosition(Vector3(Real(10.5f), Real(0.0f), fwdSign * Real(15.0f)));
        checkTestCond("Camera+FrustumBound Ortho right outside", frustum->test(targetSph) == false, fails);
        targetXform->setPosition(Vector3(0, 0, fwdSign * Real(30.5f)));
        checkTestCond("Camera+FrustumBound Ortho far outside", frustum->test(targetSph) == false, fails);

        // Cleanup
        T3D_SCENE_MGR.unloadScene(scene);
        T3D_SCENE_MGR.setCurrentScene(nullptr);
        camObj = nullptr;
        targetObj = nullptr;
        GameObject::destroyComponents();
        GameObject::destroyGameObjects();
    }

    printf("E-01 Frustum Projection Tests finished, failures=%d\n", fails);
    fflush(stdout);
}

void IntersectionApp::testBoundAndFrustumSync()
{
    printf("\n=== E-08 Bound & Frustum Sync / Tree Remove / Pipeline Cull Unit Tests ===\n");
    fflush(stdout);
    int32_t fails = 0;

    auto approxVec3 = [](const Vector3 &a, const Vector3 &b, Real eps = Real(1e-3f)) -> bool
    {
        return (a - b).length() <= eps;
    };

    ScenePtr scene = T3D_SCENE_MGR.createScene("BoundSyncTestScene");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    // Build minimal dummy Shader + Material + Mesh so ForwardRenderPipeline::cull() works under NullRenderer
    ShaderVariantPtr vs = ShaderVariant::create(ShaderKeyword(), String("void main() {}"));
    vs->setShaderStage(SHADER_STAGE::kVertex);
    vs->setLanguage(T3D_AGENT.getActiveRHIRenderer()->getShadingLanguage());
    PassPtr pass = Pass::create("ForwardBase");
    pass->addShaderVariant(vs->getShaderKeyword(), vs);
    pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
    TechniquePtr tech = Technique::create("TestTech");
    tech->addPass(pass);
    tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueGeometryStr);
    ShaderPtr shader = T3D_SHADER_MGR.createShader("TestCullShader");
    shader->addTechnique(tech);
    MaterialPtr mat = T3D_MATERIAL_MGR.createMaterial("TestCullMaterial", shader);
    checkTestCond("Create dummy Material for Pipeline::cull() test", mat != nullptr && mat->getCurrentTechnique() != nullptr, fails);

    Buffer emptyIdx;
    SubMeshPtr submesh = SubMesh::create("TestSubMesh", mat->getUUID(), PrimitiveType::kTriangleList, std::move(emptyIdx), true);
    VertexAttributes attrs;
    Vertices verts;
    VertexStrides strides;
    VertexOffsets offsets;
    SubMeshes submeshes;
    submeshes.emplace(submesh->getName(), submesh);
    MeshPtr mesh = T3D_MESH_MGR.createMesh("TestCullMesh", std::move(attrs), std::move(verts), std::move(strides), std::move(offsets), std::move(submeshes));
    checkTestCond("Create dummy Mesh for Pipeline::cull() test", mesh != nullptr, fails);

    // 1. Default enabled & Component* / Bound* polymorphism consistency
    GameObjectPtr obj = GameObject::create("BoundObj");
    Transform3D *objXform = obj->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(objXform);

    AabbBound *aabb = obj->addComponent<AabbBound>();
    SphereBound *sph = obj->addComponent<SphereBound>();
    ObbBound *obb = obj->addComponent<ObbBound>();
    CapsuleBound *cap = obj->addComponent<CapsuleBound>();

    aabb->setParams(Real(-1), Real(1), Real(-1), Real(1), Real(-1), Real(1));
    sph->setParams(Vector3::ZERO, Real(1.0f));
    obb->setCenter(Vector3::ZERO);
    obb->setAxis(Vector3::UNIT_X, Vector3::UNIT_Y, Vector3::UNIT_Z);
    obb->setExtent(Real(1), Real(1), Real(1));
    cap->setParams(Vector3(0, Real(-0.5f), 0), Vector3(0, Real(0.5f), 0), Real(0.5f));

    checkTestCond("Bound default enabled (AABB/Sphere/OBB/Capsule)",
        aabb->isEnabled() && sph->isEnabled() && obb->isEnabled() && cap->isEnabled(), fails);
    checkTestCond("Bound supportsEnabled() == true",
        aabb->supportsEnabled() && sph->supportsEnabled() && obb->supportsEnabled() && cap->supportsEnabled(), fails);

    Component *aabbAsComp = aabb;
    aabbAsComp->setEnabled(false);
    checkTestCond("Component::setEnabled(false) visible via Bound::isEnabled()", !aabb->isEnabled(), fails);
    aabb->setEnabled(true);
    checkTestCond("Bound::setEnabled(true) visible via Component::isEnabled()", aabbAsComp->isEnabled(), fails);

    // 2. Zero-lag synchronization on parent move without calling update()
    GameObjectPtr parentObj = GameObject::create("ParentObj");
    Transform3D *parentXform = parentObj->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(parentXform);
    parentXform->setPosition(Vector3(Real(10), Real(2), Real(-3)));

    GameObjectPtr childObj = GameObject::create("ChildObj");
    Transform3D *childXform = childObj->addComponent<Transform3D>();
    parentXform->addChild(childXform);
    childXform->setPosition(Vector3(Real(1), Real(0), Real(0)));

    AabbBound *cAabb = childObj->addComponent<AabbBound>();
    SphereBound *cSph = childObj->addComponent<SphereBound>();
    ObbBound *cObb = childObj->addComponent<ObbBound>();
    CapsuleBound *cCap = childObj->addComponent<CapsuleBound>();
    cAabb->setParams(Real(-0.5f), Real(0.5f), Real(-0.5f), Real(0.5f), Real(-0.5f), Real(0.5f));
    cSph->setParams(Vector3::ZERO, Real(0.5f));
    cObb->setCenter(Vector3::ZERO);
    cObb->setAxis(Vector3::UNIT_X, Vector3::UNIT_Y, Vector3::UNIT_Z);
    cObb->setExtent(Real(1), Real(1), Real(1));
    cCap->setParams(Vector3(0, Real(-0.5f), 0), Vector3(0, Real(0.5f), 0), Real(0.5f));

    // Move parent WITHOUT calling scene->update() or any onUpdate()
    parentXform->setPosition(Vector3(Real(20), Real(5), Real(1)));
    const Vector3 expectedChildPos(Real(21), Real(5), Real(1));
    checkTestCond("AabbBound zero-lag sync on parent move", approxVec3(cAabb->getAabb().getCenter(), expectedChildPos), fails);
    checkTestCond("SphereBound zero-lag sync on parent move", approxVec3(cSph->getSphere().getCenter(), expectedChildPos), fails);
    checkTestCond("ObbBound zero-lag sync on parent move", approxVec3(cObb->getObb().getCenter(), expectedChildPos), fails);
    checkTestCond("CapsuleBound zero-lag sync on parent move", approxVec3(cCap->getCapsule().getCenter(), expectedChildPos), fails);

    // Local setter invalidates cache without update()
    cAabb->setParams(Real(0), Real(2), Real(-1), Real(1), Real(-1), Real(1));
    checkTestCond("AabbBound local setter zero-lag sync", approxVec3(cAabb->getAabb().getCenter(), expectedChildPos + Vector3(Real(1), 0, 0)), fails);
    cObb->setCenter(Vector3(0, Real(2), 0));
    checkTestCond("ObbBound setCenter zero-lag sync", approxVec3(cObb->getObb().getCenter(), expectedChildPos + Vector3(0, Real(2), 0)), fails);

    // Static object version stability across update() calls (no spurious dirtying)
    const uint64_t staticVerBefore = childXform->getWorldTRSVersion();
    scene->update();
    scene->update();
    const uint64_t staticVerAfter = childXform->getWorldTRSVersion();
    checkTestCond("Static Transform3D version unchanged across scene::update()", staticVerBefore == staticVerAfter, fails);

    // 3. Multi-Bound on same GameObject independent sync
    SphereBound *cSph2 = childObj->addComponent<SphereBound>();
    cSph2->setParams(Vector3(Real(3), 0, 0), Real(0.5f));
    parentXform->setPosition(Vector3(Real(30), Real(0), Real(0)));
    checkTestCond("Multi-Bound #1 independent sync", approxVec3(cSph->getSphere().getCenter(), Vector3(Real(31), 0, 0)), fails);
    checkTestCond("Multi-Bound #2 independent sync", approxVec3(cSph2->getSphere().getCenter(), Vector3(Real(34), 0, 0)), fails);

    // 4. TreeNode::removeChild(UUID) parent pointer & world transform isolation
    const Tiny3D::UUID childID = childXform->getUUID();
    const size_t countBefore = parentXform->getChildrenCount();
    TransformNodePtr remNode = parentXform->removeChild(childID);
    checkTestCond("TransformNode::removeChild(UUID) returns child", remNode.get() == childXform, fails);
    checkTestCond("Detached child getParent() == nullptr", childXform->getParent() == nullptr, fails);
    checkTestCond("Parent children count decremented", parentXform->getChildrenCount() == countBefore - 1, fails);
    checkTestCond("Detached child Bound reverts to local pos (1,0,0)", approxVec3(cSph->getSphere().getCenter(), Vector3(Real(1), 0, 0)), fails);
    parentXform->setPosition(Vector3(Real(500), Real(500), Real(500)));
    checkTestCond("Detached child unaffected by former parent move", approxVec3(cSph->getSphere().getCenter(), Vector3(Real(1), 0, 0)), fails);
    scene->getRootTransform()->addChild(childXform); // re-attach for clean destroy

    // 5. Camera View & Proj zero-lag sync + FrustumBound::syncFromCamera + clone()
    GameObjectPtr camParent = GameObject::create("CamParent");
    Transform3D *camParentXform = camParent->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(camParentXform);

    GameObjectPtr camObj = GameObject::create("TestCamera");
    Transform3D *camXform = camObj->addComponent<Transform3D>();
    camParentXform->addChild(camXform);
    Camera *cam = camObj->addComponent<Camera>();
    cam->setProjectionType(Camera::Projection::kPerspective);
    cam->setFovY(Radian(Math::PI / Real(3.0f)));
    cam->setAspectRatio(Real(1.0f));
    cam->setNearPlaneDistance(Real(1.0f));
    cam->setFarPlaneDistance(Real(50.0f));
    FrustumBound *camFrustum = camObj->addComponent<FrustumBound>();
    scene->addCamera(cam);

    const Matrix4 viewBefore = cam->getViewMatrix();
    camParentXform->setPosition(Vector3(Real(0), Real(0), Real(10)));
    const Matrix4 viewAfter = cam->getViewMatrix(); // NO update() called
    checkTestCond("Camera::getViewMatrix() zero-lag sync on parent move", viewBefore != viewAfter, fails);

    // Clone test: cloned Bound & Camera sync at clone's transform
    GameObjectPtr clonedObj = childObj->clone();
    Transform3D *clonedXform = static_cast<Transform3D *>(clonedObj->getTransformNode());
    scene->getRootTransform()->addChild(clonedXform);
    clonedXform->setPosition(Vector3(Real(-50), Real(0), Real(0)));
    SphereBound *clonedSph = clonedObj->getComponent<SphereBound>();
    checkTestCond("Cloned Bound syncs to new transform", clonedSph != nullptr && approxVec3(clonedSph->getSphere().getCenter(), Vector3(Real(-50), 0, 0)), fails);

    // 6. ForwardRenderPipeline::cull(scene) end-to-end tests
    // Reset camera to origin looking along camera forward
    camParentXform->setPosition(Vector3::ZERO);
    camXform->setPosition(Vector3::ZERO);
    camXform->setOrientation(Quaternion::IDENTITY);

#if (T3D_COORDINATION_RH)
    const Vector3 inFrontPos(Real(0), Real(0), Real(-10));
    const Vector3 farOutPos(Real(0), Real(0), Real(-200));
#else
    const Vector3 inFrontPos(Real(0), Real(0), Real(10));
    const Vector3 farOutPos(Real(0), Real(0), Real(200));
#endif

    // Create two Geometry objects: objIn (inside frustum) and objOut (outside frustum)
    GameObjectPtr objIn = GameObject::create("GeoIn");
    Transform3D *inXform = objIn->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(inXform);
    inXform->setPosition(inFrontPos);
    Geometry *geoIn = objIn->addComponent<Geometry>();
    geoIn->setMeshObject(mesh, submesh);
    SphereBound *sphIn = objIn->addComponent<SphereBound>();
    sphIn->setParams(Vector3::ZERO, Real(1.0f));

    GameObjectPtr objOut = GameObject::create("GeoOut");
    Transform3D *outXform = objOut->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(outXform);
    outXform->setPosition(farOutPos);
    Geometry *geoOut = objOut->addComponent<Geometry>();
    geoOut->setMeshObject(mesh, submesh);
    AabbBound *aabbOut = objOut->addComponent<AabbBound>();
    aabbOut->setParams(Real(-1), Real(1), Real(-1), Real(1), Real(-1), Real(1));

    // Only objIn should pass frustum culling
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() 1 inside, 1 outside -> unbatchedObjects == 1",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 1, fails);

    // Move objOut into frustum without calling update() -> immediately included
    outXform->setPosition(inFrontPos);
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() move objOut into frustum without update -> 2",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 2, fails);

    // Move objOut back out, then simulate onLateUpdate moving camera or narrowing far plane -> objIn culled
    outXform->setPosition(farOutPos);
    cam->setFarPlaneDistance(Real(5.0f)); // objIn at dist 10 is now outside far=5
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() camera farPlane narrowed without update -> 0",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 0, fails);

    // Restore far plane, rotate camera 180 deg so objIn is behind camera -> 0
    cam->setFarPlaneDistance(Real(50.0f));
    camXform->setOrientation(Quaternion(Radian(Math::PI), Vector3::UNIT_Y));
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() camera rotated 180 deg without update -> 0",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 0, fails);

    // Restore camera orientation -> objIn visible again (1)
    camXform->setOrientation(Quaternion::IDENTITY);
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() camera restored -> 1",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 1, fails);

    // Disable camera's FrustumBound -> skips culling, submits both enabled renderables (2)
    camFrustum->setEnabled(false);
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() FrustumBound disabled -> submits all (2)",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 2, fails);
    camFrustum->setEnabled(true);

    // Multi-Bound fallback on objOut: query actual order in getComponents<Bound>(),
    // place 1st Bound outside and 2nd Bound inside, then test disabling 1st and both.
    SphereBound *fallbackInSph = objOut->addComponent<SphereBound>();
    fallbackInSph->setParams(inFrontPos - farOutPos, Real(1.0f)); // world center == inFrontPos
    TArray<BoundPtr> outBounds = objOut->getComponents<Bound>();
    checkTestCond("Pipeline::cull() objOut has 2 Bounds", outBounds.size() == 2, fails);
    Bound *firstBound = outBounds[0].get();
    Bound *secondBound = outBounds[1].get();
    if (firstBound == fallbackInSph)
    {
        // Make firstBound outside and secondBound inside
        fallbackInSph->setParams(Vector3::ZERO, Real(1.0f)); // outside (at farOutPos)
        aabbOut->setParams(
            inFrontPos.x() - farOutPos.x() - Real(1), inFrontPos.x() - farOutPos.x() + Real(1),
            inFrontPos.y() - farOutPos.y() - Real(1), inFrontPos.y() - farOutPos.y() + Real(1),
            inFrontPos.z() - farOutPos.z() - Real(1), inFrontPos.z() - farOutPos.z() + Real(1)); // inside
    }

    // 1st enabled Bound is outside -> objOut culled (total 1)
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() multi-Bound uses 1st enabled (outside) -> 1",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 1, fails);

    // Disable 1st Bound -> falls back to 2nd enabled Bound (inside) -> total 2
    firstBound->setEnabled(false);
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() 1st Bound disabled -> fallback to 2nd enabled (inside) -> 2",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 2, fails);

    // Put 2nd Bound outside as well, then disable both -> no enabled Bound, submit directly (2)
    if (secondBound == fallbackInSph)
    {
        fallbackInSph->setParams(Vector3::ZERO, Real(1.0f));
    }
    else
    {
        aabbOut->setParams(Real(-1), Real(1), Real(-1), Real(1), Real(-1), Real(1));
    }
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() fallback 2nd Bound moved outside -> culled (1)",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 1, fails);
    secondBound->setEnabled(false);
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() all Bounds disabled -> no culling, submit directly (2)",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 2, fails);

    // Explicit renderBound disabled should NOT fall back, submit directly without culling
    aabbOut->setParams(Real(-1), Real(1), Real(-1), Real(1), Real(-1), Real(1)); // outside
    fallbackInSph->setParams(Vector3::ZERO, Real(1.0f)); // outside
    aabbOut->setEnabled(true);
    fallbackInSph->setEnabled(true);
    geoOut->setRenderBound(aabbOut);
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() explicit renderBound enabled (outside) -> culled (1)",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 1, fails);
    aabbOut->setEnabled(false);
    T3D_RENDER_PIPELINE.cull(scene);
    checkTestCond("Pipeline::cull() explicit renderBound disabled -> no fallback, submit directly (2)",
        T3D_RENDER_PIPELINE.getFrameStats().unbatchedObjects == 2, fails);

    // Reset ForwardRenderPipeline cached raw pointers (mCameras/mRenderQueue) before destroying scene objects
    {
        ScenePtr emptyResetScene = Scene::create("EmptyReset");
        T3D_RENDER_PIPELINE.cull(emptyResetScene);
    }

    // Cleanup all test objects & resources
    T3D_SCENE_MGR.unloadScene(scene);
    T3D_SCENE_MGR.setCurrentScene(nullptr);
    obj = nullptr;
    parentObj = nullptr;
    childObj = nullptr;
    camParent = nullptr;
    camObj = nullptr;
    clonedObj = nullptr;
    objIn = nullptr;
    objOut = nullptr;
    GameObject::destroyComponents();
    GameObject::destroyGameObjects();

    T3D_MESH_MGR.unload(mesh);
    T3D_MATERIAL_MGR.unload(mat);
    T3D_SHADER_MGR.unload(shader);

    printf("E-08 Bound & Frustum Sync Tests finished, failures=%d\n", fails);
    fflush(stdout);
}
