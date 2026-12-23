# 15 — 单槽绑定、窗口 Blit、资源存储与 PSO 缓存

> [总纲](./Metal-Renderer-Backend-todo.md) · 前置：[14 RHIThread](./14-RHIThread-Multithreading.md) · 计划，未实施。
>
> 必做：`P2-4`、`P2-5`、`P2-6`、`P3-4`，粗估 4～7 人天。可选：`P2-3`、`P3-5`，另估 2～4 人天。仅改 `source/Plugins/Renderer/Metal/` 的 Context、Window、Mapping、资源包装与 `Tests/`。

## 1. 优先保证行为等价

开始前保存 14 已通过版本的构建标识、回归输出与性能基线。按下列小项逐一切换、比对。修复错误是必做项；存储与缓存策略若没有实测收益或引入回退，保持原默认值并记录结果。

### 1.1 单槽、空绘制与诊断（`P2-4`、`P2-6`）

- 按 `T3DRHIContext.h` 覆盖 `setVertexBuffer`、`setVSConstantBuffer`、`setPSConstantBuffer`，保留 stride、偏移、范围、槽位与空解绑语义。单命令按值保存参数和强引用，执行侧与批量接口共用校验、Pending 和 dirty mask；不在调用线程直接改表。用分配次数和编码时间确认是否真的消除了临时数组成本。
- `renderInstanced` / `renderIndexedInstanced` 在实例数或对应顶点/索引数为零时返回 `T3D_OK`，不发 draw，也不能丢失 02 的延迟清除。非零 `startInstance` 仍按能力与范围检查；不在 CPU 猜测间接参数内容。
- `collectInformation()` 记录设备、支持的 GPU family、统一内存、缓冲上限、工作集建议值及读写纹理级别。按 SDK 和系统版本保护属性访问。`MetalMapVertexFormat`、`MetalMapPrimitive` 未知输入记录枚举及调用位置，由调用者拒绝非法绘制，避免静默映射或逐帧刷屏。

### 1.2 窗口作为源和目标（`P2-4`）

接续 [05](./05-Blit-CopyTexture-And-CopyBuffer.md) 和 [09](./09-Resize-Window-DPI-And-Editor.md)。`checkBlitSubresources` 预检后还须核对实际像素范围、当前帧、窗口代次和读写用途。对 `RenderWindow → RT/Texture`，在 present **之前**落地待清除和绘制，结束 encoder，按需 Resolve 到同一个有效 drawable。禁止重新取另一个 drawable 充当源，拒绝过期、未定义或源目标重叠的数据。

默认保留 `framebufferOnly = NO`。若评估 `YES`，drawable 只能作渲染附件，既不能采样/读回，也不能作 Blit encoder 的复制源或目的。需窗口读取时用可读中间纹理并最终绘制到窗口，或保持 `NO`。写入窗口后同步 MSAA 有效状态，禁止旧 Resolve 覆盖新内容。无等价路径时明确报错，不以切换开关换取错误画面。

## 2. 可测的优化

### 2.1 资源存储（`P2-5`）

按设备和使用方式决策，不把统一内存等同于 Shared 总是最快。优先在非统一内存设备评估无 CPU 直接访问的静态/不可变 VB、IB 和纹理：先用 CPU 可写 staging，按 05～07 的偏移、行距、层和 mip 编码上传，再按顺序使用 Private 资源。检查分配和提交失败；上传完成前不得回收 staging。禁止对 Private 直接取 `contents` 或 `replaceRegion`。动态写、CPU 读回与计数器保持 02、10、12 的同步约束。

仅设备支持且不需要后续 Load、采样、跨 Pass 保存、复制或读回的瞬态附件才考虑 Memoryless。缺对应硬件时只报告已测设备，不将未测策略全局启用。

### 2.2 管线二进制归档（`P3-4`）

1. `MTLBinaryArchive` 是 01 内存 PSO 缓存之外的可选加速层。按设备、系统版本、编译选项、源码和入口、布局/归档版本隔离。用本用户可写的应用缓存目录；macOS 的 `Dir::getCachePath()` 可能落在 App 内，先核实，禁止写入已签名 Bundle。
2. 对 Render 和 Compute 描述符分别接入 `binaryArchives` 与对应的 `add*PipelineFunctionsWithDescriptor:error:`。以完整 PSO 键判等。首次无文件、损坏、不兼容、不可写或 API 不可用都须回退正常在线编译并记录原因；在线编译失败仍按真实错误返回。
3. 串行维护归档，安全点写同目录临时文件，成功后原子替换。避免并发写、退出等待回调锁或半写文件破坏旧缓存。独立进程验证冷/热启动，测试时用 `MTLPipelineOptionFailOnBinaryArchiveMiss` 区分真正命中和在线编译；只看到文件存在不能算命中。

## 3. 可选项，分别验收

- `P2-3`：`clearColorRect` 先用 `RHICapabilities::checkClearColorRect` 裁剪，空区不操作，非法参数返回原错误。保留附件内容，用指定附件写掩码、禁用混合和深度模板写入、设置 scissor 绘制常色三角形，恢复原状态。测 MRT 非零槽、边界、越界、后续绘制和读回；支持范围与契约不符时维持 `supportsClearColorRect=false`。
- `P3-5`：只在现有配置能表达且显示设备支持时试验 sRGB 或 EDR。同步 `CAMetalLayer` 的像素格式、颜色空间、EDR 开关与实际 PSO/Resolve 格式。用线性渐变、超过 1 的亮度值检查双重转换、截断和显示器切换。缺配置入口或硬件记未测；若要扩展公共窗口描述，先报批。

## 4. 独立构建与四层验收

在 01 计划的 `MetalRHIProbe` 中增加 `window-blit` 和 `performance`。后者用固定场景和独立测试缓存目录，支持 `cold`、`warm`、`corrupt` 三种参数；只损坏专用测试副本。按总纲 §2 用同一 Bash 会话，先做 Debug 正确性验证：

```bash
(
  set -e
  metal_build MetalRenderer MetalRHIProbe
  for c in thread-order dynamic-write blit-copy resize readback compute-uav window-blit; do
    metal_run MetalRHIProbe "$c"
  done
  for mode in cold warm corrupt; do metal_run MetalRHIProbe performance "$mode"; done
)
```

性能对照另开子 Shell，基线与候选均使用相同的测试负载、分辨率、VSync、设备和系统。不要求旧版本已有新探针：可先在 14 版本加入同一测试负载，关闭优化后留档，再逐项启用。计时不带 Validation、Sanitizer 或帧捕获，另用 Instruments Metal System Trace 和 GPU Frame Capture 分析原因。

```bash
(
  set -e
  export METAL_CONFIG=Release METAL_BIN="$PWD/source/bin/OSX/Release"
  unset MTL_DEBUG_LAYER MTL_SHADER_VALIDATION MTL_DEBUG_LAYER_ERROR_MODE
  metal_build MetalRenderer MetalRHIProbe
  metal_run MetalRHIProbe performance cold
  metal_run MetalRHIProbe performance warm
)
```

1. **构建与启动**：分别核对 Debug、Release、插件路径、实际设备、存储策略和缓存键。计时前确认校验层已关闭。
2. **命中**：交替单槽与批量绑定、空绘制后清屏、窗口双向 Blit、缩放与 MSAA、静态上传后立即使用、Render/Compute 归档命中和损坏恢复。每个模式记录对应的实际路径及次数。
3. **结果**：读回逐项比对参考，断言零实例 draw 计数不增、热启动命中、损坏后在线恢复。各进程分别输出 `CASE window-blit PASS` 或 `CASE performance PASS`；必测路径未执行、意外回退、像素差异或验证错误均失败。缺硬件/未选做项单列，不计通过。
4. **性能证据**：每组至少 3 次，记录首帧和 PSO 创建耗时、预热后至少 300 帧 CPU 编码与 GPU 帧时的中位数和 P95、分配次数及峰值内存。列出波动与退化项；功能通过不代表优化有效。

## 5. 执行清单

- [ ] 单槽/批量等价、空绘制、窗口双向 Blit 及诊断验证通过。
- [ ] 存储策略、归档冷/热/坏文件回退有独立证据。
- [ ] Debug 回归与 Release 对照分开留档；可选项注明通过、未选或阻塞。
