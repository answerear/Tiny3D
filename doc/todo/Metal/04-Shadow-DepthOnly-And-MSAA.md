# 04 — 阴影 Depth-Only PSO、深度持久化 Store 与 MSAA

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **前置依赖**：[03-MSL-Reflection-And-Console-Toolchain.md](./03-MSL-Reflection-And-Console-Toolchain.md)
> **覆盖编号**：`P0-2`, `P0-3`, `P0-5`
> **状态**：计划，未实施。**粗估**：3～5 人天（含用例与回归，不含待批准项）。

## 1. 目标与范围

让阴影可写、可跨 Pass 采样；让同一套着色器交替渲染单采样和多采样目标。现有 `bindCurrentPipeline` 强制要求 PS，未设置管线采样数；`ensureEncoder` 丢弃深度/模板，颜色仅 Resolve 也不能保证后续加载原多采样内容。

## 2. 改动边界

- `source/Plugins/Renderer/Metal/`：以 `Source/T3DMetalContext.mm` 的建纹理、切目标、编码、PSO 和 SRV 绑定为主；按需调整 `T3DMetalRenderBuffer` 的 Resolve 生命周期。只在 `Metal/Tests/` 为 01 计划新增的可选 macOS `MetalRHIProbe.app` 增加独立直调 RHI 用例 `depth-msaa`。
- E-5a / E-5b 只补 `ShadowApp.cpp`（阴影与前向）和 `ReversedZShaders.cpp` 的 Metal MSL 分支，沿用 03 的入口和反射。复测 02 的 `22-DynamicBatchApp`。不改 Core；其他 Sample 测试或打包（E-10）、RmlUi（E-9）须先确认。

## 3. 实现与失败处理

### 3.1 无 PS 的管线（`P0-2`）

允许显式 `setPixelShader(nullptr)`，清除旧 PS，`fragmentFunction = nil`，01 的 PSO 键与取函数路径均处理空 PS；缺 VS、非空着色器无原生函数、无有效附件时拒绝绘制。按**实际 Pass**逐槽填写颜色、深度、模板格式，只有未挂载的槽为 `MTLPixelFormatInvalid`。挂色但无 PS 时保留格式，禁用混合并关闭颜色写掩码，不能被后续 Blend 状态覆盖。创建失败记录附件组合和 `NSError`，返回 `T3D_ERR_METAL_PSO`，不缓存失败项。

### 3.2 真实采样数（`P0-3`）

`createRenderTexture` 核对格式、`supportsTextureSampleCount:` 与实际分配；不支持的多采样请求明确失败，避免 `ClampSampleCount` 静默改变契约。`ensureEncoder` 在取得 drawable、窗口深度等实际纹理后，从首个有效渲染附件取样本数（纯深度用深度），逐一检查尺寸与样本数。Resolve 另验同格式、同尺寸、单采样。将实值同时写入 `rasterSampleCount` 与 PSO 键。附件不匹配在开 Pass 前报错；原生纹理或 encoder 创建失败不得消耗未执行的清除。

### 3.3 跨 Pass 存储、Resolve 与 SRV（`P0-5`）

- 延续 02 的清除顺序。外挂深度、模板及可能在同帧重开的窗口深度均 `Store`，重开按各自清除位选 `Clear` 或 `Load`。只在能证明不再加载、采样或复制时允许 `DontCare`，不能只按“窗口内部”判临时。
- 多采样颜色后续既要 `Load` 又要采样时用 `StoreAndMultisampleResolve`；不支持时先 `Store`，在读取前以设备支持的独立路径解析并保留原样本，否则拒绝该组合。仅确认原样本不再需要才允许 `MultisampleResolve`。每次写入使旧 Resolve 失效，切目标、拆 Pass、重绑及 05 拷贝后都要追踪最新版本。
- `setVSPixelBuffers` / `setPSPixelBuffers` 及 Pending 重放按反射类型选资源：普通 `texture2d` 读最新单采样颜色，显式多采样输入读可读的原纹理；不能把 `getNativeObject()` 一律当单采样 SRV。深度/模板多采样先保证原样本保存；现有 Resolve 只为颜色分配。无匹配的深度解析纹理、设备能力或确定的深度过滤语义时，拒绝单采样读取多采样深度。不得在同一 Pass 采样仍可写的附件。

## 4. 验收

实施后在仓库根目录、总纲 §2 的同一 Bash 会话启用 Probe 与 Metal 验证，逐个关闭交互程序再继续：

```bash
metal_build MetalRenderer MetalRHIProbe ShadowApp &&
metal_run MetalRHIProbe depth-msaa &&
metal_run ShadowApp
```

1. 构建成功并确认各进程实际启动 Metal。Probe 用相同 VS 在纯深度、挂色无 PS、正常着色间切换；绘制前景后强制拆 Pass，再用遮挡与模板比较验证前景保留、挂色哨兵不变。切走后采样 ShadowMap，核对遮挡/受光两区。
2. 在支持的机器上交替跑 1× 和真实 4×（或设备支持的其他 >1×），含多采样纯深度、颜色+深度模板；两次 Pass 分区写入，再由普通 SRV 显示 Resolve。捕获核对实际样本数、PSO、两区颜色和斜边部分覆盖值；错配样本数必须在编码前失败。10 前用已知颜色、GPU 捕获或测试私有原生校验，不依赖 RHI 读回。
3. `12-ShadowApp` 查方向光阴影与非恒定深度。记录命中计数、预期与实测；Probe 等 GPU 完成，成功输出 `CASE depth-msaa PASS`，失败输出 `CASE depth-msaa FAIL` 并非零退出。必测零执行、回退到 1×、SKIP 或 Metal 验证错误都不能 PASS。

`22-DynamicBatchApp` 的阴影与可选 HUD 分项验收。无 UI 后端且配置未请求插件时，可用快捷键开关合批，验证完整阴影；启用后端后另测 Core 画布上的按钮和统计同步。若需改 RmlUi，先确认 E-9，未解决时登记 HUD 验收阻塞，不能删去 HUD 或阴影，也不能把无 HUD 运行计为完整通过。检查 Shadow、Forward 绘制数均非零且阴影一致：

```bash
metal_build DynamicBatchApp && metal_run DynamicBatchApp
```

`33-ReversedZApp` 的 macOS 分支缺 `tiny3d_setup_macos_sample`，打包修复待 E-10 确认，未解决登记阻塞。获批并补齐后另跑：

```bash
metal_build ReversedZApp && metal_run ReversedZApp
```

核对标准/反向 Z 的清除值、比较方向、近远遮挡和 `[0,1]` 投影，不重复 Z 重映射；读回自检留 10，不把跳过记成通过。

## 5. 执行勾选清单

- [ ] `P0-2` 无 PS 与带 PS 切换、真实附件格式和颜色保护。
- [ ] `P0-3` 实测多采样，验证 PSO 分离、错误组合拒绝。
- [ ] `P0-5` 跨 Pass 深度/模板、多采样保存、Resolve 和 SRV 结果一致。
- [ ] 留存 `depth-msaa`、阴影与合批复测证据；单列 Reversed-Z 审批与验证状态。
