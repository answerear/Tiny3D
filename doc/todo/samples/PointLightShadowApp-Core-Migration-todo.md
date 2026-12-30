# `25-PointLightShadowApp` 回归引擎接口整改方案

> **登记日期**：2026-12-22
>
> **状态**：✅ 已完成（2026-12-22 D3D11 + OpenGL 4 双后端验收通过）
>
> **整改优先级**：P1（引擎能力已 100% 完备，且 `31-ReflectionProbeApp` 已跑通 6 台 `Camera` 渲染 Cubemap + `generateMips()` 的成熟范例）
>
> **定位**：`25-PointLightShadowApp`（G-03 Cubemap 按面渲染 + G-04 `generateMips()` VSM 点光源软阴影可视化验证 Sample）目前是**纯 RHI 裸绘实现**——场景几何不进引擎 `Scene`，`PointLightShadowBehaviour::onPostRender(RHIContext *ctx)` 手工完成 6 面阴影绘制与主房间绘制。本文档参考 `31-ReflectionProbeApp` 的成功架构，指导将 `25-PointLightShadowApp` 完整迁移至标准 `Scene` + `Mesh` + `Geometry` + `Material` + 多 `Camera` + `ForwardRenderPipeline`，彻底消除全部 `RHIContext` 与 `T3D_RENDER_STATE_MGR` 直调。
>
> **关联文件**：
> - Sample：`source/Samples/25-PointLightShadowApp/PointLightShadowApp.h/.cpp`、`PointLightShadowBehaviour.h/.cpp`、`PointLightShadowShaders.h/.cpp`
> - 参考范例：`source/Samples/31-ReflectionProbeApp/ReflectionProbeApp.cpp`、`ReflectionProbeBehaviour.cpp`、`ReflectionProbeShaders.cpp`
> - 关联文档：[`../RHI-D3D11-Modern-Engine-Gaps-todo.md`](../RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-03、G-04、§7.1 第 8 条）

---

## 1. 现状盘点（绕开引擎接口的具体位置）

| 编号 | 位置 | 当前 RHI 直调内容 | 根因 |
|---|---|---|---|
| **P1** | `PointLightShadowBehaviour.cpp:30-32, 124` | `#include "RHI/T3DRHIContext.h"`、`ctx->getCapabilities()` | 能力查询未走 `T3D_AGENT.getRenderCapabilities()` |
| **P2** | `PointLightShadowBehaviour.cpp:183-216` | 手工调用 `T3D_RENDER_BUFFER_MGR.addVertexDeclaration` / `loadVertexBuffer` / `loadConstantBuffer` 自建 `mRoomVB`、`mMarkerVB`、`mShadowCB`、`mSceneCB` | 场景几何未构建为引擎 `Mesh` + `Geometry` + `AabbBound` 挂入 `Scene` |
| **P3** | `PointLightShadowBehaviour.cpp:219-231` | 手工调用 `T3D_RENDER_STATE_MGR.loadRasterizerState / loadDepthStencilState / loadBlendState / loadSamplerState` | 渲染状态未由 `Pass::setRenderState()` 与 `Texture::setSamplerDesc()` 承载 |
| **P4** | `PointLightShadowBehaviour.cpp:398-446` | `renderShadowCube(RHIContext *ctx)`：在 `onPostRender` 中循环 6 次手调 `ctx->setRenderTarget(mFaceTargets[face])`、`ctx->setViewProjectionTransform`、`uploadCb`、`ctx->clearColor`、`ctx->clearDepthStencil`、`ctx->beginPass/endPass/reset`、`ctx->render` | 未使用 6 台标准 `Camera`（`order = -10..-5`）配合 `RenderTarget::create(mDistanceCube, slice(face), mDepthCube, slice(face))` 由 `ForwardRenderPipeline` 自动调度 |
| **P5** | `PointLightShadowBehaviour.cpp:450-517` | `renderScene(RHIContext *ctx)`：手动切换回主相机 RT，手动 `packMatrix`、`uploadCb`、`ctx->setPSPixelBuffers`、`ctx->setPSSamplers`、`ctx->render` 绘制房间与光源小球 | 未使用主 `Camera` + `Material` + `ForwardRenderPipeline` 正常渲染场景 |
| **P6** | `PointLightShadowShaders.cpp` | 直接构造孤立的 `ShaderVariantPtr`（借助 dummy `Shader`），且使用自定义 `packMatrix`（GL 手动转置）；无 HLSL/GLSL 后端直接返回失败导致黑屏 | 未构造标准 `Shader` / `Technique` / `Pass(LightMode="ForwardBase")` 使用引擎内置 `Tiny3DPerDraw` + `Tiny3DPerFrame`，也不满足 §7.1 第 8 条无源码降级规范 |

---

## 2. Core 引擎层前置检查

- **Core 改动需求**：**无**。
- 所有所需能力已在引擎中就绪并经 `31-ReflectionProbeApp` / `32-HiZOcclusionApp` 验证通过：
  1. `T3D_TEXTURE_MGR.createRenderTexture(..., TEXTURE_TYPE::TT_CUBE, ..., kGPUGenerateMips)`；
  2. `RenderTarget::create(mDistanceCube, TextureSubresource::slice(face), mDepthCube, TextureSubresource::slice(face))`；
  3. 多 `Camera` 按 `order` 顺序依次渲染（`order = -10..-5` 渲染 6 个 Cubemap 阴影面，`order = 0` 渲染主场景）；
  4. `CameraBehaviour::onPreRender(RHIContext *)` 在主相机清屏与绘制前触发（且在所有 `order < 0` 的阴影面相机完成之后），函数体内直接调用 `mDistanceCube->generateMips()`（完全不碰 `ctx`）；
  5. `Camera::setCullingMask(...)` + `GameObject::setCameraMask(...)` 区分「投射阴影的房间几何层（Shadow + Scene）」与「不受阴影/不投阴影的光源标记小球层（仅 Scene）」；
  6. `Transform3D::setPosition(mLightPos)` 驱动移动光源小球及 6 台挂在光源节点下的阴影面相机同步移动，无需动态重写 `mMarkerVB`！

---

## 3. 目标引擎架构设计

### 3.1 场景树与图层掩码（LayerMask）规划

```text
SceneRoot (cameraMask = kShadowLayerMask | kSceneLayerMask)
├── RoomRoot (cameraMask = kShadowLayerMask | kSceneLayerMask)
│   ├── RoomVisGO       (cameraMask = kSceneLayerMask)  -> Mesh(SubMesh "#scene",  RoomSceneMaterial)
│   └── RoomShadowGO    (cameraMask = kShadowLayerMask) -> Mesh(SubMesh "#shadow", RoomShadowMaterial)
│   (共用同一个 Mesh 的 VB，或按 32-HiZOcclusionApp 双 SubMesh 拆分，避免任何重复顶点缓冲)
├── PointLightRig (Transform3D 每帧由 Behaviour 设为 mLightPos)
│   ├── LightMarkerGO   (cameraMask = kSceneLayerMask)  -> Sphere Mesh + EmissiveMarkerMaterial（随父节点移动，不再每帧改写 VB）
│   ├── ShadowCam_+X    (order = -10, cullingMask = kShadowLayerMask, RT = mFaceTargets[0])
│   ├── ShadowCam_-X    (order = -9,  cullingMask = kShadowLayerMask, RT = mFaceTargets[1])
│   ├── ShadowCam_+Y    (order = -8,  cullingMask = kShadowLayerMask, RT = mFaceTargets[2])
│   ├── ShadowCam_-Y    (order = -7,  cullingMask = kShadowLayerMask, RT = mFaceTargets[3])
│   ├── ShadowCam_+Z    (order = -6,  cullingMask = kShadowLayerMask, RT = mFaceTargets[4])
│   └── ShadowCam_-Z    (order = -5,  cullingMask = kShadowLayerMask, RT = mFaceTargets[5])
└── MainCamera          (order = 0,   cullingMask = kSceneLayerMask,  RT = WindowRT)
    ├── FrustumBound
    ├── PointLightShadowSyncBehaviour (CameraBehaviour: onPreRender 中调 mDistanceCube->generateMips())
    └── PointLightOrbitBehaviour      (Behaviour: onUpdate 中驱动 PointLightRig 位置与材质 gLightParams)
```

> **关键细节（阴影面相机与左手/右手 Cubemap 朝向）**：
> - 检查 `Camera::lookAt` 使用的坐标系约定（`T3D_COORDINATION_RH`）。直接参考 `ReflectionProbeApp.cpp:46-54` 的 `kCubeFaces[6]` 经实机双后端验证过的朝向表，每帧在 `PointLightOrbitBehaviour::onUpdate()` 中（或在 `PointLightRig` 局部旋转固定后仅平移 `PointLightRig`）更新 6 台阴影面相机的位置为 `mLightPos`，`fovY = 90°`、`aspect = 1.0f`、`near = 0.05f`、`far = mLightRange`、`clearColor = ColorRGBA(1, 1, 1, 1)`、`clearFlags = ClearFlags::kSolidColor`。
> - 注意：`ForwardRenderPipeline::cull()` 在 `onUpdate()` 之后执行，因此必须在 `Behaviour::onUpdate()` 中更新 `PointLightRig` 的位置和 6 台阴影面相机位姿（遵循 `T3DCamera.h:45` 帧内时序约定，禁止在 `onPreRender` 中移动相机）。

### 3.2 Shader 与 Material 重构（`PointLightShadowShaders.h/.cpp`）

将原本裸 `ShaderVariant` 升级为标准 `Shader` / `Technique` / `Pass`（`LightMode = "ForwardBase"`，`Queue = "Geometry"`）：

1. **统一使用引擎内置变换 cbuffer（消除 `packMatrix` 与手动 `uploadCb`）**：
   - 顶点着色器使用标准 `Tiny3DPerDraw`（`tiny3d_ObjectToWorld`）与 `Tiny3DPerFrame`（`tiny3d_MatrixVP`），与 `ReflectionProbeShaders.cpp` / `HiZOcclusionShaders.cpp` 保持一致；
   - `RenderState` 直接配置在 `Pass` 上（`CullMode = CullingMode::kNone`、`DepthTestEnable = true`、`DepthWriteEnable = true`、`BlendEnable = false`），彻底删除 `T3D_RENDER_STATE_MGR` 直调。
2. **拆分为 3 套标准材质**：
   - `RoomShadowMaterial`（Shadow Distance Pass）：`cbuffer` 仅含 `gLightPosRange (xyz = mLightPos, w = mLightRange)`，PS 输出 `float4(d, d*d, 0, 1)`；
   - `RoomSceneMaterial`（主场景 VSM 光照 Pass）：`cbuffer` 含 `gLightPosRange`、`gLightColor`、`gShadowParams (x = mShadowMip, y = minVariance, z = bleedReduction, w = 1)`，采样 `TextureCube gDistanceCube`（通过 `material->setTexture("gDistanceCube", mDistanceCube->getUUID())` 绑定，`mDistanceCube->setSamplerDesc(clampTrilinear)`）；
   - `LightMarkerMaterial`（光源发光小球）：简单自发光材质（无需采样阴影 Cube），小球作为独立静态球体 `Mesh` 挂在 `PointLightRig` 节点下。
3. **无源码 / 不支持浮点格式后端的安全降级（满足 §7.1 第 8 条）**：
   - 若 `R32G32_FLOAT` 与 `R16G16_FLOAT` 均不支持，或当前渲染后端无 HLSL/GLSL 内嵌源码：打一次 `WARNING`，禁用 6 台阴影面相机，场景切换为不含 VSM 阴影的基础点光源光照材质（或引擎内置默认漫反射材质），禁止黑屏。

---

## 4. 分步迁移清单

1. **重构 `PointLightShadowShaders.h/.cpp`**：
   - 移除返回裸 `ShaderVariantPtr` + dummy `Shader` 的 `createPLShader`；
   - 改为 `ShaderPtr createPointLightShadowShader(PointLightShadowShaderKind kind)`，构造完整 `Shader -> Technique -> Pass(ForwardBase) -> RenderState`，支持 `kShadowDistance`、`kLitRoom`、`kLightMarker` 与 `kFallback`。
2. **重构 `PointLightShadowApp.h/.cpp`**：
   - 接管场景搭建：`setupShadowCubeTextures()`（用 `T3D_AGENT.getRenderCapabilities()` 查询格式，创建 `mDistanceCube`、`mDepthCube` 与 6 个 `mFaceTargets`）、`buildRoomMesh()`（复用原 `buildRoom` 顶点生成逻辑生成引擎 `Mesh` + 双 SubMesh + `AabbBound`）、`buildMarkerMesh()`、`buildCameras()`（6 台阴影面相机 + 1 台主相机）。
   - 在 `applicationWillTerminate()` 中显式释放 `mFaceTargets`、`mDistanceCube`、`mDepthCube`、`mMaterials` 与 `mShaders`。
3. **重构 `PointLightShadowBehaviour.h/.cpp`**：
   - 删除所有 `RHI/T3DRHIContext.h`、`T3D_RENDER_STATE_MGR`、`T3D_RENDER_BUFFER_MGR`、`packMatrix`、`uploadCb`、`bindGeometry`、`renderShadowCube`、`renderScene` 与 `onPostRender`；
   - 拆分为两个轻量组件（与 `ReflectionProbeBehaviour` 同构）：
     - `PointLightShadowSyncBehaviour : public CameraBehaviour`：在 `onPreRender(RHIContext *)` 中仅调用 `mDistanceCube->generateMips()`（不使用 `ctx`）；
     - `PointLightOrbitBehaviour : public Behaviour`：在 `onUpdate()` 中更新 `mLightPos`、`PointLightRig` 的 `Transform3D` 位置、以及 `RoomShadowMaterial` / `RoomSceneMaterial` 的 `gLightPosRange` uniform。

---

## 5. 验收清单

1. **静态检查**：
   - `source/Samples/25-PointLightShadowApp/` 下全局搜索 `T3DRHIContext`、`getActiveRHIContext`、`T3D_RENDER_STATE_MGR`、`T3D_RENDER_BUFFER_MGR`，匹配数均为 `0`。
2. **视觉与功能验收（D3D11 + GL4 双后端）**：
   - 点光源小球沿椭圆轨道上下浮动，柱子、箱子、悬空搁板的 VSM 软阴影从光源向外实时投射，6 个 Cube 面拼接无缝、无面翻转/错位；
   - 阴影柔和度（`SampleLevel(..., mip = 1.5)` 依赖 `generateMips()`）与原版一致；
   - 在支持/不支持自定义 Shader 的后端均不崩溃、无黑屏，日志无 `ERROR` / 意外 `WARNING`。
3. **可选补充校验**：
   - 可参考 `31-ReflectionProbeApp` 在第 2 帧对 `mDistanceCube` mip 0 与 mip 2 做一次只读 `map/unmap` 校验，确认 `generateMips()` 产出了有效非零距离与方差数据。
