# 08 — 只读深度模板视图（`supportsReadOnlyDepthStencil`）

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **前置依赖**：[07-Array-Cube-Mip-RT-Subresource-And-Mips.md](./07-Array-Cube-Mip-RT-Subresource-And-Mips.md)
> **覆盖编号**：`P1-6`
> **状态**：计划，未实施。**粗估**：3～5 人天（含设备验证与回归，不含待批准项）。

## 1. 目标与范围

对照 D3D11 G-06，保护指定的深度/模板分量，并在 Metal 允许的组合上让同一深度子资源在同一 Pass 参与深度测试和 PS 采样。当前能力为 false，`setRenderTarget` 已调用公共检查，但三个清除入口未过滤，状态只有一个原生对象。关闭写掩码不等于平台允许附件与 SRV 同绑。

## 2. 改动边界

- `source/Plugins/Renderer/Metal/Source/T3DMetalContext.mm` 负责能力判定、目标切换、清除过滤、原生 DSS 创建及绑定冲突检查。`Include/T3DMetalRenderState.h`、`Source/T3DMetalRenderState.cpp` 仅存 C++ 描述、掩码及不透明句柄，沿用 01 所有权封装；不在 `.cpp` 或公共头直接使用 Objective-C。
- 只在 `Metal/Tests/` 为 01 计划新增的可选 macOS `MetalRHIProbe.app` 增加独立直调 RHI 用例 `readonly-depth`。E-5b 只补 `SoftParticleShaders.cpp` 的 Metal MSL 分支。不改 Core；其他 Sample 测试与打包（E-10）、RmlUi（E-9）须先确认。

## 3. 实现与失败处理（`P1-6`）

### 3.1 目标与掩码

`setRenderTarget` 先检查 `mCapabilities.checkReadOnlyDepthStencil(tag, "setRenderTarget", rt)`；非空取 `rt->getDepthStencilReadOnly()`，空目标取 `kDepthStencilWritable`。按 `kReadOnlyDepth`、`kReadOnlyStencil` 两位解释组合，拒绝未知位、无外挂深度、格式不符、无模板却要求模板只读或 07 子资源非法。失败返回 `T3D_ERR_INVALID_PARAM`，不覆盖旧绑定。

验证通过后按 02 先落实旧目标待清除，结束旧 Pass，再保存新目标与只读位快照；同一 RT 对象更改位后也要重新绑定，不能仅比较指针。`resetRenderTarget`、`reset`、切回可写或窗口默认附件时清零。检测到绑定期间标志变化而未重绑时拒绝继续使用旧状态。

### 3.2 清除与保存

`clearDepth`、`clearStencil`、`clearDepthStencil` 分别传 `kReadOnlyDepth`、`kReadOnlyStencil`、`kReadOnlyDepthStencil` 作为待清除的 `parts`。真实静态接口为 `uint32_t RHICapabilities::filterDepthStencilClear(const char *tag, const char *func, const RenderTarget *renderTarget, uint32_t parts)`。只用**返回掩码**更新允许的清除值及 pending 位；返回 0 时不拆 Pass、不改其他待清除，保留公共告警并返回 `T3D_OK`。

`ensureEncoder` 对只读分量必须 `Load`，禁止 `Clear`、丢弃或隐式改写；按 04 保留跨 Pass 数据，核实所选存储动作在该设备允许同时采样。可写分量仍可独立清除和写入。不能靠 `Load + Store` 推论同绑安全。

### 3.3 原生深度模板状态

保留原始 `DepthStencilDesc`；可写沿用主 DSS，按只读位缓存深度只读、模板只读、双只读三种变体。深度只读强制 `depthWriteEnabled = NO`；模板只读使前后面 `writeMask = 0` 且写操作为 Keep。保留深度/模板比较、读掩码、`StencilRef` 与未保护分量的语义，不修改共享原状态。

默认 `defaultDSS` 也走同一选择逻辑。`setDepthStencilState`、切 RT、`applyEncoderState` 和新 encoder 重放均使用当前掩码。创建失败沿调用链返回错误并阻止 Draw，不能回退到可写 DSS；原状态替换、设备重建或析构时释放缓存。

### 3.4 同绑安全与能力开关

- 以底层纹理、实际 mip/slice 范围和分量判断别名，覆盖 07 的视图、先绑 SRV 后挂 RT、反向顺序及 Pending 重放。采样要求 `ShaderRead` 和匹配的深度纹理类型。禁止采样仍可写的同一分量；对打包深度模板另一分量可写、MSAA、不同着色阶段等未经证实的组合先拒绝，解绑后不能残留旧槽。
- 先查部署 SDK、系统和 GPU 家族的明确限制；仅在允许的组合上用测试私有配置验证候选能力，再以正式开关重跑。重点验证单采样 D32 和 `D24S8` 实际映射的 `Depth32Float_Stencil8`。须确认同一子资源在同一次绘制中既参加测试又被 PS 读取，保留数据正确，API/Shader Validation 无冲突，才允许 `fillCapabilities` 对已验证设备声明 `supportsReadOnlyDepthStencil`。不允许或无法证明时保持 false、明确拒绝并记录阻塞；复制深度、拆成只采样的 Pass 或硬粒子均不能证明该能力。

## 4. 验收

实施后在仓库根目录、总纲 §2 同一 Bash 会话启用 Probe 和 Metal 验证：

```bash
metal_build MetalRenderer MetalRHIProbe SoftParticleApp &&
metal_run MetalRHIProbe readonly-depth &&
metal_run SoftParticleApp
```

1. 确认构建、Metal 启动、设备/系统和能力值。Probe 写已知深度阶梯和模板标记，依次绑定可写、仅深度只读、仅模板只读、双只读；三种清除入口与原本可写的 DSS 交叉验证。通过后续比较着色核对只读值不变、可写分量确实改变，覆盖默认 DSS、拆 Pass、重置、解绑后下一帧重写。
2. 双只读时同一 Draw 开深度测试并采样同一深度，预期近端按采样值显色、遮挡区保留背景；捕获对照纹理标识、范围、DSS 与 PS 槽。负测无外挂、非法位、可写附件与重叠 SRV（含视图别名），须在提交违规命令前拒绝。10 前用已知颜色、GPU 捕获或测试私有原生校验，不依赖 RHI 读回。
3. `27-SoftParticleApp` 检查 `SoftParticleBehaviour` 实际选择 `kReadOnlyDepthStencil`、粒子 PS 采样 `SPDepth`、交界渐隐且遮挡有效，下一帧不再残留 SRV。保存命中计数和验证结果；Probe 成功输出 `CASE readonly-depth PASS`，失败输出 `CASE readonly-depth FAIL` 并非零退出。必测零执行、硬粒子回退、SKIP、能力关闭或验证错误均不能 PASS。

## 5. 执行勾选清单

- [ ] `P1-6` 目标掩码、清除过滤与跨 Pass 保留。
- [ ] 默认和自定义 DSS 变体、状态切换及失败传播。
- [ ] 验证同绑限制与别名冲突，仅对证据充分的设备开能力。
- [ ] 留存 `readonly-depth` 和 `27-SoftParticleApp` 软粒子路径证据。
