# 01 — Metal 首帧：ARC、基础 MSL 反射、绑定与 PSO

> **状态**：计划，未实施、未验收。所属[总纲](./Metal-Renderer-Backend-todo.md)；前置：无，按总纲 §2 准备 macOS 环境。
>
> **任务**：`P0-0`、`P0-1`、`P0-4`、`P0-6`、`P0-7a`、`P0-8`、`P1-10a`、`P0-13a`。粗估 **5～7 人天**（含探针与验收，不含待批准项）。
>
> **范围**：`source/Plugins/Renderer/Metal/`（下称 `Metal/`）及 E-5a 的 `source/Samples/Common/SampleShaders.cpp`、新建 `SampleShaders_msl.h`、`05-GeometryApp/GeometryApp.cpp`、`07-SceneApp/SceneApp.cpp` 的 macOS MSL 接入。不得为测试改 Core；额外样例逻辑或打包变更须先确认 E-10。

## 1. 目标与依赖

先用内嵌 MSL 跑通 `05-GeometryApp` 和 `07-SceneApp` 的材质、矩阵和纹理采样，不依赖离线 `.tshader`。`Material::init(shouldReflect=true)` 在编译后调用反射，`ShaderVariantInstance` 据此分配 CB、纹理与采样器表。当前 Metal 两个反射接口只返回成功，故 `P0-7a` 必须在首帧前完成；[03](./03-MSL-Reflection-And-Console-Toolchain.md) 再扩展反射与 Console。多帧动态写入交给 [02](./02-Clear-Scissor-FrameSync-And-Reset.md)。

## 2. 关键实现与错误路径

### 2.1 编译语言与对象所有权（`P0-0`）

- `source/CMakeLists.txt` 的 `project(Tiny3D)` 未显式启用 OBJCXX，`Metal/Runtime/CMakeLists.txt` 仅对 `COMPILE_LANGUAGE:OBJCXX` 加 `-fobjc-arc`。在 `Metal/CMakeLists.txt` 的 macOS 分支、进入 `Runtime` 前按需启用 OBJCXX。核对生成工程和实际 `.mm` 编译行的 Objective-C++ 模式及有效 `-fobjc-arc`，可用 `__has_feature(objc_arc)` 兜底；不能仅凭生成表达式认定已启用。
- `createMTLBuffer`、`compileMSLFunction` 是共用头 `Include/T3DMetalContext.h` 声明的 `MetalContext` 成员。当前 `(__bridge void *)` 不转移所有权，调用方 `setNativeObject` 留存前可能失去最后一个强引用。把两个实现移入 `Source/T3DMetalContext.mm` 的 `Impl`，移除原成员声明，返回 `id<MTLBuffer>` / `id<MTLFunction>`，不向纯 C++ 头暴露 ObjC 类型。
- 核对 VB/IB/CB、编译校验和各 `create*Shader` 调用点。调用方用强局部变量接收，再 `setNativeObject((__bridge void *)obj)`，沿用 `MetalAssign` 的 retain 和包装器析构 release，不再额外 retain。分配或编译失败返回空指针或对应错误，不发布空壳资源。

### 2.2 编译、反射与样例（`P0-8`、`P0-7a`、`P0-13a`）

1. `compileShader` 保留 `!hasCompiled()` 时成功后执行的 `setBytesCode(code, length)`。`getBytesCode` 未编译时取源码，`setBytesCode` 复制到独立字节码区并置 `hasCompiled=true`；此阶段保存的是 MSL 文本。已编译时不重复写。`ShaderVariant::reflect()` 临时编译成功并完成反射后会按进入时状态调用 `invalidateRHI()`，保留源码和反射表。
2. 按设备、完整源码和编译选项缓存 `MTLLibrary`，函数再区分入口和阶段；哈希冲突须比原值。优先 `main0`，再查 `main` 和对应阶段的 `vertex_main` / `vs_main`、`fragment_main` / `ps_main`；核对 `functionType`，禁取任意首函数。空源码、解码失败、无匹配入口或编译失败返回 `T3D_ERR_METAL_SHADER`，记录阶段、入口和可用的 `NSError`，不缓存失败结果。
3. 新建纯 C++ `Metal/Base/Include/T3DMetalMSLReflect.h` 和 `Metal/Base/Source/T3DMetalMSLReflect.cpp`，在 `Runtime/CMakeLists.txt` 显式加入包含路径和源文件。`reflectShaderAllBindings` 按选中的 VS/PS 入口解析 `constant` 结构体和 `[[buffer(n)]]`，逐成员填 CB 名、参数名、绑定点、类型、字节偏移和大小；按 MSL 布局计算对齐。独立解析 `[[texture(n)]]` 与 `[[sampler(n)]]`，按名称配对，`reflectSamplerBindings` 复用同一结果更新已有参数，不照搬 HLSL 寄存器号。未支持的布局、重复槽或越界须报错，不提交半张表；确无资源的阶段才允许空表。
4. 对照 `SampleShaders_hlsl.h`，由 `Common/SampleShaders.cpp` 仅在 `T3D_OS_OSX` 引入共享 MSL 定义；两 App 补相应 `extern` 和 Metal 分支的源码、长度。VS 用 `[[attribute(0)]]`、`[[attribute(1)]]` 取位置、UV。反射后 `Tiny3DPerDraw`（槽 0）含 `tiny3d_ObjectToWorld`、`tiny3d_WorldToObject`；`Tiny3DPerFrame`（槽 1）含 `tiny3d_MatrixV`、`tiny3d_MatrixP`、`tiny3d_MatrixVP`。核对矩阵顺序与行列约定；PS 用 `texCube`（2D）和 `samplertexCube`。不改其他平台。
5. HS/DS/GS 不支持实际编译、反射或绑定：返回 `T3D_ERR_NOT_IMPLEMENT`，创建返回 `nullptr`。`PassInstance` 会为缺席阶段调用 `set*Shader(nullptr)`，仅此类纯解绑可安全空操作。不以无原生函数的对象表示支持；Compute 留到 12。

### 2.3 槽位、步长与延迟绑定（`P0-1`、`P1-10a`、`P0-6`）

- `Include/T3DMetalPrerequisites.h` 统一 `kMetalMaxBufferSlots=31`、`kMetalMaxVertexBufferSlots=8`、`kMetalVertexBufferIndexBase=23`。低位 `0..22` 留给 CB 等资源。逻辑 VB 槽 `0..7` 仅在写 `attributes[i].bufferIndex`、`layouts[]` 和 `setVertexBuffer:offset:atIndex:` 时映射到 `23..30`；统一由绘制前下发，移除 `setVertexBuffers` 的低位直绑。
- 批量更新先用 `start <= limit && count <= limit - start` 校验全段。顶点声明另查属性数、格式、逻辑槽和 `offset + size` 溢出，**检查后**才索引 `vb[8]`、`strides[8]`、`perInstance[8]`、`stepRates[8]`。优先实绑 stride，零时取本槽最大属性末端；过小、越界或步进矛盾返回 `T3D_ERR_INVALID_PARAM`，不部分修改。
- `Impl` 分 VS/PS 持有 CB（资源、范围、偏移）、纹理、采样器及各自 dirty mask，VB 另存资源、stride 和偏移。可先用 23/31/16 槽的三张表，检查表容量、设备限制后再移位；保留 `checkConstantBufferRanges` 和 256 字节偏移对齐。无 encoder 也缓存；显式 `nullptr` 清槽、清偏移并置脏，同一 encoder 必须下发 `nil`；非空但原生对象无效则报错。新 encoder 重标有效槽，绘制前 `flushGraphicsBindings()` 重放，成功才清对应位。缺必需资源时拒绝绘制。

### 2.4 管线缓存与混合（`P0-4`）

`bindCurrentPipeline` 用同一份规范化数据生成描述符和 `MetalPSOKey`。替换裸指针异或，`unordered_map` 哈希只选桶，等值比较完整字段：

- 稳定的 VS/PS 函数标识（保活或带代次）、有序颜色附件数量和每槽格式（含空槽）、深度与模板格式、实际附件采样数；检查采样数一致并设置 `rasterSampleCount`。
- 顶点属性索引、格式、偏移、槽，每槽有效 stride、步进方式与 `stepRate`；独立混合开关、各有效 RT 的混合开关、RGB/Alpha 因子与操作、写掩码及 `AlphaToCoverageEnable`，同步设置 `alphaToCoverageEnabled`。动态 `blendConstant` 不入键。
- `T3DRenderConstant.h` 的 R/B 分别是位 1/3，Metal 是位 3/1；`T3DMetalMapping.mm` 逐通道映射 `kWriteMask*` 到 `MTLColorWriteMask*`，不可强转。建 PSO 失败记录描述和 `NSError`，返回 `T3D_ERR_METAL_PSO`，不入缓存。MSAA 实际覆盖率留给 [04](./04-Shadow-DepthOnly-And-MSAA.md)。

## 3. 独立探针（拟新增）

在 `source/Plugins/Renderer/Metal/Tests/` 新建可选窗口测试目标 `MetalRHIProbe`，产物 `MetalRHIProbe.app`，**当前不存在**。在 `Metal/CMakeLists.txt` 的 `Runtime` 之后，仅 `TINY3D_OS_MACOSX AND TINY3D_BUILD_SAMPLES` 时加入 `Tests`。测试计数、故障注入和观测接口限 Metal 测试配置，不改 Core。

- `Plugins` 的配置早于 `Samples`，不能依赖后者目录内才设置的 `TINY3D_*_INC_DIR`。按 Runtime 的 `*_SOURCE_DIR` 自行列出头目录，显式引用 `${CMAKE_SOURCE_DIR}/Samples/Common` 的 `main.cpp`、`SampleApp.cpp`，加测试自己的 `SampleWindowApp` 子类及唯一全局实例。参照 `05-GeometryApp` 的 macOS 链接项、`MACOSX_BUNDLE` 和 `tiny3d_setup_macos_sample(MetalRHIProbe)` 打包；直接使用原生 API 的测试 `.mm` 另链 Metal 并核实 ARC。
- `main.cpp` 返回 `app->go(...)`，而 `SampleWindowApp::go` 仅返回初始化状态。测试子类覆盖 `go`，调用基类并在退出后合并初始化结果和用例终态，未完成按失败返回。启动回调解析参数，`onRender` 中经 `Agent::getActiveRHIContext()` 录制，`onPostRender` 在 `endRender` 后处理结果；不要嵌套 `beginRender/endRender`。轮询事件时允许正常退出，终态后禁止重复录制。若需验证“未调用 Pass”，分开统计测试命令与引擎自身录制。

统一 `metal_run MetalRHIProbe <用例名>`，本篇注册 `first-frame`，02 增加 `clear-switch`、`dynamic-write`，03～15 继续复用。记录设备、命中次数、预期与实测值，等待 GPU 完成再输出唯一终态 `CASE <用例名> PASS`（退出 0）或 `CASE <用例名> FAIL`（非零）。未知用例、超时、缺证据均失败。10 之前可在测试侧将离屏目标经原生 Metal 复制到共享缓冲并比对像素，不能绕开待测 RHI 绘制或假设已有 RHI 读回。

## 4. 四层验收

实施后，在仓库根目录沿用总纲 §2 同一 Bash 会话及验证环境。交互样例观察后正常退出，再运行下一项。

```bash
metal_build MetalRenderer GeometryApp SceneApp MetalRHIProbe
metal_run GeometryApp
metal_run SceneApp
metal_run MetalRHIProbe first-frame
```

1. **构建**：上述目标全部成功，留存 `.mm` 的语言和 ARC 编译证据，确认 3 个 App 打包本次插件。
2. **启动**：均记录 Metal 设备、窗口与 drawable，使用 `kMSL`；窗口打开不等于出图。`04-CameraApp` 仅建多视口并设清屏色，不计为着色器或几何验收。
3. **功能命中**：`05-GeometryApp` 的纹理立方体、`07-SceneApp` 的五个对象须有实际绘制和独立变换。`first-frame` 校验反射表和编译标记、非同号纹理/采样器、CB 与 VB 0/7 共存、预绑定跨 encoder 重放与空解绑、不同 stride 和 R/B 单通道写入；相同键命中、改布局或混合时分离。负例覆盖 VB 8、CB 23、错阶段及 HS/DS/GS 非空请求，逐项核对错误且不发非法 draw。
4. **结果**：保存样例首帧、探针预期像素与实测值、`CASE first-frame PASS` 和退出码。Metal API/Shader Validation 零错误、零断言，无异常退出。任何必测项零执行、回退、`SKIP` 或仅清屏均不得 PASS。

## 5. 执行清单

- [ ] `P0-0`：实查 OBJCXX、ARC 与创建、失败、析构路径。
- [ ] `P0-8`、`P0-7a`、`P0-13a`：编译状态、入口校验、基础反射和两 App 的 macOS MSL 闭环。
- [ ] `P0-1`、`P1-10a`、`P0-6`：槽位、步长、解绑和重放通过正反例。
- [ ] `P0-4`：PSO 全字段比较、通道映射与 Alpha-to-Coverage 描述符一致。
- [ ] 新建并打包探针，留存两样例与 `first-frame` 四层验收证据。
