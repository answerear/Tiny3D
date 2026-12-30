# 05 — 全屏缩放/跨格式 Blit、`copyTexture` 修复与 GPU `copyBuffer`

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **前置依赖**：[04-Shadow-DepthOnly-And-MSAA.md](./04-Shadow-DepthOnly-And-MSAA.md)
> **覆盖编号**：`P0-9`, `P1-8a`
> **状态**：计划，未实施。**粗估**：4～6 人天（含用例与回归，不含待批准项）。

## 1. 目标与范围

分开三种语义：`blit` 支持颜色缩放/转换，`copyTexture` 精确复制子资源，`copyBuffer` 按字节在 GPU 拷贝。当前跨格式/缩放返回未实现，部分入口未执行待处理的清除或未结束渲染 encoder，缓冲拷贝直接用 CPU `memcpy`。

## 2. 改动边界

- `source/Plugins/Renderer/Metal/Source/T3DMetalContext.mm`：统一四个重载、GPU 传输和私有 MSL 管线；核对 `T3DMetalWindow.mm` 的 drawable 限制。只在 `Metal/Tests/` 给 01 计划新增的可选 macOS `MetalRHIProbe.app` 加独立直调 RHI 用例 `blit-copy`。
- E-5a / E-5b 仅补 `PostProcessingApp.cpp`、`PostProcessShaderSources.cpp`、`HDRShaderSources.cpp`、`SRGBShaderSources.cpp`、`ClearColorMRTShaders.cpp` 的 Metal 图形 MSL 分支。不改 Core；其他 Sample 测试与打包（E-10）、RmlUi（E-9）先确认。多层渲染式 Blit 留 07，读回留 10，HDR Compute Bloom 留 12。

## 3. 实现与失败处理

### 3.1 端点与颜色 Blit（`P0-9a`，属 `P0-9`）

1. 四个入口保留原始 Texture/RT 身份，先调用 `RHICapabilities::checkBlitSubresources(tag, func, srcTex, srcRT, dstTex, dstRT, srcOffset, size, dstOffset, srcSub, dstSub)`。默认 RT 沿用颜色 0 或纯深度附件的子资源。按实际 `PixelBuffer` 类型取通用 `getNativeObject()`，仅已确认的 Metal 2D RT 访问 `getResolveNative()`；普通 Cubemap 不是 `MetalPixelBuffer2D`。拒绝未支持的维度，不能把 3D 当第 0 层。窗口用对应窗口本帧的 drawable、实际像素尺寸和格式，未获取、已提交、跨窗不可用或 `framebufferOnly` 禁止的操作显式失败。
2. `size == Vector3::ZERO` 取两端所选 mip 从各自偏移到末尾的矩形，尺寸不同线性缩放；显式 `size` 为等大区域，接口无额外 filter 参数。校验有限整数坐标、有效宽高、实际边界、slice 数和原生别名；空矩形、越界、重叠、不可变目标不编码，不能截断或以空操作成功。
3. 等大、同格式、单采样且允许原生复制时逐 slice 用 `copyFromTexture:`。MSAA 颜色源按 04 取最新单采样 Resolve；缺有效 Resolve、MSAA 目标、不支持的深度/压缩转换明确拒绝，不把目标写入 Resolve 副本。整数仅做合法同格式精确复制，禁止经浮点采样或线性过滤；压缩拷贝检查块边界。
4. 缩放或跨格式仅用于可读、可按需过滤的归一化/浮点源和可渲染的窗口或 RenderTexture；核对设备格式支持、实际 `ShaderRead` / `RenderTarget` usage 与 framebuffer 限制。用 `[[vertex_id]]` 全屏三角形、左上原点、像素中心和源 mip UV，线性采样限制在源矩形内；同尺寸转换可点采样。sRGB 由格式自动解码/编码一次，等格式原样拷贝不转码；`RGBA16F → BGRA8` 不代替色调映射。
5. 内置 PSO 按源类型、变体、目标格式与样本数独立缓存。目标指定 level/slice、viewport 和裁剪；局部写 `Load`，全覆盖才可 `DontCare`，结束 `Store`。不污染用户 Pending、着色器、PSO、视口和裁剪；下一次 Draw 重放原状态。

### 3.2 顺序与精确纹理复制（`P0-9b`）

- 三条路径共用 02 的顺序：预检 → 帧内检查 `flushPendingClears()` 结果并 `endEncoder()` → 同一 `cmd` 录制独立 encoder 并结束。帧外纯资源操作用同队列独立 command buffer，提交、等待并检查状态；窗口操作须在帧内。任一步失败返回对应错误，不提交残缺的独立命令；帧内异步失败由 02 完成回调记录，验收等 GPU 结束。
- `copyTexture` 先用 `RHICapabilities::checkCopyTexture(..., info)`，按 `TextureCopyInfo` 的 mip、slice、3D 盒及目标偏移精确拷贝；多 mip 按各级尺寸，压缩/深度按设备限制校验。核对原生格式、样本数与描述一致；MSAA 只允许支持的同样本原图复制，写后标记 Resolve 失效，不支持则报错，不能借 Blit 转换。

### 3.3 线性缓冲复制（`P1-8a`）

只接受有原生缓冲的 VB/IB/CB（StructuredBuffer 待 12），拒绝纹理和 `Usage::kImmutable` 目标。按 02 的逻辑长度、当前版本基址和真实 `length` 校验：先验两端 offset，再算 `size == 0` 时的源剩余量，用减法检查容量防溢出；合法空范围不发命令。拒绝同一原生缓冲的重叠区间；按设备核对偏移与长度对齐，不能无声取整。用 `copyFromBuffer:...toBuffer:...size:` 支持 Private，不访问其 `contents`。空资源、越界、非法组合分别返回 `T3D_ERR_INVALID_POINTER`、`T3D_ERR_OUT_OF_BOUND`、`T3D_ERR_INVALID_PARAM`，原生分配/编码失败返回 Metal 错误。

## 4. 验收

实施后在仓库根目录、总纲 §2 同一 Bash 会话启用 Probe 和 Metal 验证：

```bash
metal_build MetalRenderer MetalRHIProbe PostProcessingApp HDRApp SRGBApp &&
metal_run MetalRHIProbe blit-copy &&
metal_run PostProcessingApp &&
metal_run HDRApp &&
metal_run SRGBApp
```

1. 确认构建成功、各进程实际启动 Metal。Probe 分别命中四个重载、原生复制与渲染转换；用四色角标和灰阶核对缩放、偏移、矩形外哨兵、RGBA/BGRA 通道、sRGB、浮点和真实 MSAA Resolve。检查整数精确值及非法过滤、usage、空区域、目标 MSAA 拒绝。
2. 分别在仅有待清除、活跃 Draw 后调用 `copyTexture`，再 Draw 验证结果与用户状态。帧内、帧外测带偏移及 `size=0` 的 `copyBuffer`，用复制后的 VB/CB 绘图并对比前后哨兵。当前 `createMTLBuffer` 只分配 Shared，须增加测试私有 Private 缓冲夹具，复制仍走 RHI。负测越界、重叠、非线性、不可变和未对齐。10 前用已知颜色、捕获或测试私有原生校验，无需 RHI 读回。
3. Sample 核对后处理效果、HDR 图形 Bloom 与 ToneMapping、sRGB 对照。材质全屏绘制不证明 RHI Blit 命中；核对 `HDRBloomTonemapBehaviour` 的像素着色器各级绘制，不算 Compute 通过。记录捕获和计数，Probe 等 GPU 完成且断言、Metal 验证通过才输出 `CASE blit-copy PASS`，否则输出 `CASE blit-copy FAIL` 并非零退出。必测零执行、回退或 SKIP 不得 PASS。

`30-ClearColorMRTApp` 经 Core `UISystem` 创建可选的 Overlay HUD。无 UI 后端且配置未请求插件时，可用快捷键切换模式，核对 MRT 各附件的独立清色与显示。启用后端后另验 HUD 仅在 `PresentCamera` 绘制且按钮与快捷键一致。若需改 RmlUi，先确认 E-9；未解决时登记 HUD 验收阻塞，不移除 HUD，不要求此时完成 10 的读回自检。

```bash
metal_build ClearColorMRTApp && metal_run ClearColorMRTApp
```

## 5. 执行勾选清单

- [ ] `P0-9a` 四重载、端点类型、两条传输路径及格式限制。
- [ ] `P0-9b` 精确拷贝、清除与 encoder 顺序、帧外提交和失败传播。
- [ ] `P1-8a` GPU 缓冲拷贝、边界与命令流保序。
- [ ] 保存 `blit-copy` 与四个 Sample 图形路径的独立证据。
