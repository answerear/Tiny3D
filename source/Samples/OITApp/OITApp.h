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

#ifndef __OIT_APP_H__
#define __OIT_APP_H__


#include "../Common/SampleApp.h"


/**
 * \brief 引擎原生 PPLL OIT（顺序无关透明）示范工程（全标准场景树与材质管线，零 RHIContext 直调）
 * \remarks
 *   演示 ForwardRenderPipeline 原生 PPLL OIT 能力：
 *   - 彩色玻璃窗（A-后）：DualSource 混合（不支持双源时自动选用 Zero/SrcColor 回退材质）；
 *   - 旋转托盘酒杯、醒酒瓶与彩色玻璃酒瓶（B）：带 LightMode="OITBuild" Pass 的材质，走逐像素链表精确排序；
 *   - 前景护栏玻璃（A-前）与右侧展柜玻璃：各自持有独立实例 Material::setBlendConstant() 动态淡出，
 *     分别验证 A-前 在 OIT Resolve 之后绘制，以及同 BlendState 不同 BlendConstant 独立缓存；
 *   - 快捷键：[O] 实时切换 kOITLinkedList / kSortedAlpha，[P] 暂停巡游，[B] 切换动态合批。
 */
class OITApp : public SampleWindowApp
{
public:
    OITApp();
    ~OITApp() override;

protected:  /// from Tiny3D::Application
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;

    void applicationWillTerminate() override;

private:
    Tiny3D::CameraPtr   mMainCamera;
    Tiny3D::MaterialPtr mOpaqueMaterial;
    Tiny3D::MaterialPtr mWindowMaterial;
    Tiny3D::MaterialPtr mCaseGlassMaterial;
    Tiny3D::MaterialPtr mFrontPaneMaterial;
    Tiny3D::MaterialPtr mGlassPPLLMaterial;
    Tiny3D::MeshPtr     mBarMesh;
    Tiny3D::MeshPtr     mTrayMesh;
};


#endif  /*__OIT_APP_H__*/
