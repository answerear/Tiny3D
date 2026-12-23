# 14 — RHIThread 命令顺序、主线程窗口与 GPU 生命周期

> [总纲](./Metal-Renderer-Backend-todo.md) · `P1-16` · 计划，未实施 · 粗估 5～8 人天（不含待批准项）。
>
> **最低前置**：[08 只读深度](./08-ReadOnly-DepthStencil.md)、[09 窗口](./09-Resize-Window-DPI-And-Editor.md)、[11 查询](./11-GPU-Queries.md)、[13 PS UAV 与间接绘制](./13-PS-UAV-And-Indirect-Draw.md) 的后端部分。外部宿主未接入不阻塞探针验证。

## 1. 目标与范围

仅修改 `source/Plugins/Renderer/Metal/` 的 `T3DMetalContext.h/.mm`、`T3DMetalWindow.h/.mm`、相关资源包装及 `Tests/`。不改 Core 线程实现、调度点或其他后端。让同一帧的图形、计算、拷贝、读回按调用顺序执行，窗口操作不与 RHI 线程相互等待。

先核对 `Core/Runtime/CMakeLists.txt` 和 `Core/Editor/CMakeLists.txt`：二者已定义 `T3D_ENABLE_RHI_THREAD=1`。这不表示 Metal 已入队，也不能只看 `T3DConfig.h` 的默认值。对照 `T3DRHIThread.h::enqueue_unique_command`、`T3DRHIThread.cpp::resume/run`、`T3DAgent.cpp::syncRHIThread/stopRenderThread` 和 D3D11 的命令捕获方式。**入队、CPU 执行完成、GPU 完成是三个不同事件。**

## 2. 实施顺序

1. **主线程拥有窗口。** 在主线程挂载/移除 `CAMetalLayer`，处理 `NSWindow`、`NSView`、DPI、通知与尺寸。用带窗口身份和代次的不可变快照通知渲染侧，在帧边界应用；过时代次不得重绑。后台收到 UI 请求时异步交给主线程，允许延后一帧，不得同步回调正在等待 RHI 的主线程。
2. **录制状态只有一个写入方。** 将参数校验和入队入口与真正的执行函数分开。状态、资源绑定、清除、Draw、Dispatch、Blit、Copy、Query、调试分组、帧提交共用顺序队列。单槽与批量接口复用执行函数；执行体不得再次调用公开入队入口。在 RHI 线程执行 `nextDrawable` 与 Metal 编码，命令块用 `@autoreleasepool`，跨块对象用强引用。线程未运行时沿用已有同步执行语义。
3. **捕获调用时数据。** `ENQUEUE_UNIQUE_COMMAND` 使用返回 `TResult` 的执行体。按值捕获描述、附件/子资源选择、数组和智能指针；初始数据、`writeBuffer`、`updateTexture` 深拷贝有效字节和行/层距，仅复制 `Buffer` 中的指针不够。命令执行完不代表 GPU 已读完，仍须保留 02 的版本与帧额度、10 的 staging、11 的结果槽。
4. **保留返回值语义。** 能同步完成且不碰共享编码状态的纯反射、编译及创建可同步执行，隔离缓存并保护所有权。需要立即报告失败的操作不得用入队成功代替实际成功。确需同步的有序工作，先入队写入持有到完成的结果对象，由引擎调用线程在安全点执行 `T3D_AGENT.syncRHIThread()` 后取结果。不得仅等 promise 或信号量：入队本身不会唤醒工作线程。禁止在 RHI 线程等待自身、持有执行所需锁等待、或从 GPU 回调推进主线程队列。
5. **读回和查询分开。** `map` 在帧内分配票据并排队；帧后 `unmap` 先确保 CPU 批次已执行，再等对应 GPU 提交完成，按 10 消费一次。`resolveQuery(RHIQuery *, QueryResult &)` 只读已发布结果，未完成返回 `QueryStatus::kPending`，不得同步队列或等待 GPU。处理跨帧复用、乱序回调及失败序号。
6. **错误和退出。** 记录异步失败的帧号、命令和底层错误，故障帧不得继续使用无效资源。取 drawable 失败、提交失败、GPU 异常均确保额度只归还一次。关闭时停止接收新工作，在既有安全点排空 CPU 命令，等在途 GPU 工作完成或终止，释放缓存和窗口。沿用 `CallbackGuard`，回调不能访问已析构的 context；不得持回调锁等待完成。若现有生命周期缺少安全点，记录调用栈并请求确认，不改 Agent。

## 3. 独立构建与四层验收

实施后按总纲 §2 在同一 Bash 会话运行。给 01 计划的 `MetalRHIProbe` 增加 `thread-order`；回归此前真实功能，不能仅统计宏出现次数。

```bash
(
  set -e
  metal_build MetalRenderer MetalRHIProbe ShadowApp PostProcessingApp SoftParticleApp
  for c in thread-order clear-switch dynamic-write resize readonly-depth readback queries compute-uav ps-uav indirect-draw; do
    metal_run MetalRHIProbe "$c"
  done
  for app in ShadowApp PostProcessingApp SoftParticleApp; do metal_run "$app"; done
)
```

1. **构建**：检查 Runtime 和启用时的 Editor 插件使用同一实现。分别用 Main Thread Checker、Thread Sanitizer、Address Sanitizer 抽测；ASan 与 TSan 分次构建，不用检查器性能计时。
2. **启动**：核实 Core 的线程启动日志，并记录主线程、RHI 执行线程、GPU 回调的线程标识和帧序号。若只走同步路径，多线程验收未通过。另在 Metal 测试配置中让同一组执行函数全程同步直调，比对结果；两种模式用不同进程，禁止在途切换。该对照不代表已测试关闭 Core 线程宏的构建，不为此修改 Core。
3. **命中**：连续至少 300 帧交替上传、绘制、计算、拷贝和读回；提交后立即回收或改写调用方临时数据，同时切换大小、最小化恢复、轮询 Query。注入空 drawable、创建失败，重复在有未消费票据时退出。记录每类命令非零执行数和提交/完成序号。
4. **结果**：`CASE thread-order PASS` 要求读回与 CPU 参考一致、命令无越序、额度全部归还、退出无超时、无跨线程 UI 访问和 Validation 错误。漏执行、意外回退或 SKIP 均失败。E-6～E-10 相关集成只在获批并就绪后按 09、11～13 的命中条件复测。

## 4. 执行清单

- [ ] 主线程窗口快照与 RHI 状态归属明确，单槽路径不越队。
- [ ] 数据捕获、创建失败、帧额度、读回与 Query 符合各自契约。
- [ ] 验证真实异步执行、退出和故障恢复，保存线程、GPU 与回归证据。
