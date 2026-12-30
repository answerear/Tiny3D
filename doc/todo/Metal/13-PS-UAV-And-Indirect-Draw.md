# 13 — PS UAV（像素级可读写绑定）与间接绘制（`renderIndirect` / `renderIndexedIndirect`）

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **最低前置**：[12 — StructuredBuffer 与 Compute UAV](./12-StructuredBuffer-And-Compute-UAV.md)
> **任务**：`P1-11b`、`P1-13` · **状态**：实施计划，未实施 · **粗估**：4～6 人天（不含待批准项）

## 1. 目标与现状

Metal 目前沿用基类 PS UAV 接口，两个间接绘制入口显式不支持。计划分别验证片元阶段写入、后续读取和 GPU 参数驱动的两种绘制。RHI 能力、引擎 PPLL（逐像素链表透明）与样例回退是三种不同结果。

## 2. 改动范围

- `source/Plugins/Renderer/Metal/Include/T3DMetalContext.h`、`Source/T3DMetalContext.mm`：补 `setPSUnorderedAccessBuffers`、阶段绑定、屏障、间接绘制与能力探测。仅在 `Metal/Tests/` 给 01 计划新增的 macOS `MetalRHIProbe.app` 加两个独立 RHI 用例 `ps-uav`、`indirect-draw`。
- E-5b 仅可给 `source/Samples/28-OITApp/OITShaders.cpp` 补 Metal 选择与 MSL 源码。`kHLSL` 是初始值，`resolveRendererLanguage` 会覆盖语言；真正缺口是只识别 D3D11/GL4，且二选一源码分支不足以选 Metal。Core OIT（E-6）、跨编译规则（E-4）、样例逻辑/打包（E-10）均待确认；本篇不改 Core，也不以这些变更为前提。

## 3. 实现与错误处理

### 3.1 PS UAV 绑定与可见性（`P1-11b`）

1. `fillCapabilities` 结合设备、片元阶段实际可写资源类型、访问模式、格式与槽位预算决定 `supportsPixelShaderUnorderedAccess`。`readWriteTextureSupport` 非空不代表所有格式、片元原子操作或计数器都可用。与 12 共享的能力和上限须对启用阶段均成立。
2. `setPSUnorderedAccessBuffers` 先调 `RHICapabilities::checkPSUnorderedAccessBuffers`，检查总区间、数组长度、`kGPUUnorderedAccess` 和当前颜色输出数；非空 `u#` 不得落入颜色槽。再按 12 校验对象、纹理/Typed 与 Counter 专属上限、单 mip、层范围、格式及附件/SRV 冲突。非法返回 `T3D_ERR_INVALID_PARAM`，不部分更新；不支持返回 `T3D_ERR_NOT_IMPLEMENT`。
3. PS 独立缓存 buffer、counter、可写纹理视图，按实际 MSL 映射绑定 Fragment 阶段，不挤占预留 `buffer(23..30)`。显式初值按命令顺序在绘制前写入一次；空数组或 `kKeepUAVCounter` 保留。`nullptr` 解绑，`reset` 清空；切换 RT 保留合法项，解绑并记录与新颜色槽冲突的项。
4. `uavBarrier` 覆盖显式列表或空表所指的全部已绑定 CS/PS UAV，含计数器。PS 写后接 PS/CS 读、Blit 或 Indirect 时，使用设备支持的阶段屏障，或结束 Render encoder，保存附件并用 Load 恢复，在受跟踪资源上保序；重绑时保留 PS UAV，不重复清除或重置计数。MSL 需要深度剔除先于写入时使用 `[[early_fragment_tests]]` 并验证被遮挡片元无副作用。

### 3.2 PPLL 的额外条件

`T3DRHICapabilities.h` 中 `supportsOITLinkedList()` 是现有组合判断，不能单独赋值。要求以下条件**同时成立**：

- `supportsPixelShaderUnorderedAccess`、`supportsStructuredBuffer`、`supportsAppendConsumeBuffer`；
- `supportsFormat(PixelFormat::E_PF_R32_UINT, kFormatSupportUnorderedAccess)`；
- `maxUnorderedAccessSlots >= 3`、`maxImageUnorderedAccessSlots >= 2`、`maxCounterUnorderedAccessSlots >= 3`，对应 `u1` 头指针纹理和 `u2` 带计数器的节点缓冲。

引擎路径还要求有效尺寸、**一个颜色附件、单采样（1×）**。`T3DAgent.cpp` 创建默认窗口时直接请求 4×，不能仅靠改 cfg 推断实效；探针显式创建 1× 离屏目标。09 实现窗口 MSAA 后复查实际附件，若要调整样例的目标或公共窗口策略，分别报 E-10 或单独请求 Core 审批，不能关闭全局 MSAA 来通过测试。

另验 R32_UINT 头指针原子交换、节点分配及容量保护；普通读写或无颜色附件测试不能证明 PPLL。按清头、计数置零、Build、屏障、Resolve、解绑顺序验证，正反提交同一组不同深度的透明片元，比较最终颜色。硬件或实现缺少必要原子语义时明确记录受阻，不宣称链表可用。

### 3.3 间接绘制（`P1-13`）

- `T3DRenderConstant.h` 已断言结构大小；在 Metal 内用 `sizeof`、逐字段 `offsetof` 和类型核对原生布局。`DrawIndirectArgs` 对应 `MTLDrawPrimitivesIndirectArguments` 的 `vertexCount, instanceCount, vertexStart, baseInstance`（16 字节）；`DrawIndexedIndirectArgs` 对应 `MTLDrawIndexedPrimitivesIndirectArguments` 的 `indexCount, instanceCount, indexStart, baseVertex, baseInstance`（20 字节）。`baseVertexLocation/baseVertex` 为 **`int32_t`**，其他字段为 `uint32_t`。
- 两入口校验线性参数缓冲、底层对象，索引版还要有效 IB；缺对象报 `T3D_ERR_INVALID_POINTER`，缺 `kGPUIndirectArgs` 或偏移未按 4 字节对齐报 `T3D_ERR_INVALID_PARAM`。先验 `argsOffset <= length` 再验剩余长度，越界报 `T3D_ERR_OUT_OF_BOUND`。能力关闭报 `T3D_ERR_NOT_IMPLEMENT`。
- 同步 GPU 写入的参数和索引，复用直接绘制的空裁剪、`ensureEncoder()`、`bindCurrentPipeline()`、拓扑和资源状态；传播编码错误。`renderIndirect` 调 `drawPrimitives:indirectBuffer:indirectBufferOffset:`，`renderIndexedIndirect` 调 `drawIndexedPrimitives:indexType:indexBuffer:indexBufferOffset:indirectBuffer:indirectBufferOffset:`。按 IB 选 UInt16/UInt32；使用当前物理基址，不再叠加参数内的 `indexStart`。不读回参数后模拟直接绘制。两入口均可用才开启 `supportsIndirectDraw`。

## 4. 验收命令与判据

实施后，在仓库根沿用总纲 §2 同一 Bash 会话及 Metal Validation 设置：

```bash
metal_build MetalRenderer MetalRHIProbe
metal_run MetalRHIProbe ps-uav
metal_run MetalRHIProbe indirect-draw
```

1. **构建/启动**：两个目标成功，分别确认 Probe 加载 Metal、能力位和格式/槽位上限，记录实际绘制及读回次数。
2. **`ps-uav`**：单采样 RT 上片元写 `u1` R32_UINT 与 `u2` 节点/计数器，分别验证指定资源与空表屏障，后续 PS/CS 消费。读回纹理、节点、`copyStructureCount` 结果和颜色，与已知可见/遮挡区域比对；测试保留/重置、换 RT、解绑和冲突拒绝。另列链表原子交换与 Resolve 结果，不将普通 UAV 写入计为引擎 PPLL。
3. **`indirect-draw`**：由 CS 产生非零偏移参数；真实调用非索引及索引两入口，覆盖非零起点、实例、合法负顶点基址、16/32 位 IB。帧内 `map`、帧后 `unmap`，将非空颜色覆盖与参考绘制比对，另验零实例不写、错误标志、缺 IB、偏移未对齐及越界。
4. **结果**：各自输出 `CASE ps-uav PASS` 或 `CASE ps-uav FAIL`、`CASE indirect-draw PASS` 或 `CASE indirect-draw FAIL`。成功退出 0，失败非零；必测项零执行、回退、SKIP、数据不符或 Validation 报错均不得 PASS。

样例具备 MSL 和运行包后单列集成复测：

```bash
metal_build OITApp ComputeApp
metal_run OITApp
metal_run ComputeApp
```

- `T3DForwardRenderPipeline.cpp::compileBuiltinOITShader` 仅有 D3D11/GL4 分支，内置全屏、清除、Resolve 着色器缺 MSL。仅补样例不能打通引擎 PPLL；E-6 未确认时标阻塞。`28-OITApp` 无自动 GPU 读回，按 `O` 切换或看到请求模式日志不能证明执行。用帧捕获区分真实 Build/Resolve、`kSortedAlpha` 回退及初始化失败，分别记录。
- `20-ComputeApp` 受 12 的后端掩码限制；`ComputeCases.cpp` 中 `dispatchIndirect` 或读回计数不证明绘制，`ParticleSystem.cpp` 可选路径仅调用 `renderIndexedIndirect`。粒子画面不能代替两种间接绘制的结果断言。

## 5. 任务清单

- [ ] `P1-11b`：完成 PS 绑定、冲突检查、屏障和能力探测，运行 `ps-uav`。
- [ ] `P1-13`：核对参数布局，实现两种 GPU 间接绘制，运行 `indirect-draw`。
- [ ] 分列 RHI 结果、PPLL、SortedAlpha 和集成阻塞；不把待批改动列为已完成。
