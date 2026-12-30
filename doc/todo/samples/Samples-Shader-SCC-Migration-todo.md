# Tiny3D Samples Shader 统一迁移到 `scc` 的方案

> **登记日期**：2026-12-28
>
> **状态**：P0、P1、P2、P3、P4、P5（P5.1、P5.2）已完成（2026-12-29），待实施 P6。下文保留整体迁移方案与 P0～P5 实测证据，P6 尚待实施。
>
> **实施顺序**：P0 验证工具链 → P1 建立生成与嵌入流程 → P2 以 `35-ReadbackApp` 试点 → P3～P5 分批迁移 → P6 收尾公共 Shader。
>
> **范围**：12 个在各自 `*Shaders.cpp` 中维护多后端源码的图形 Sample、`20-ComputeApp`、`23-HDRApp` 的 Compute Bloom，以及老 Sample 共用的 `Common/SampleShaders_*.h`。

## 1. 目标与边界

每个逻辑 Shader 只维护一份 HLSL 源文件。由 `scc` 离线生成各后端代码，再由工具生成 C++ 嵌入文件。Sample 运行时仍使用内嵌数据创建 `ShaderVariant`，不需要安装 `scc`，也不需要从磁盘读取源文件。

迁移解决的是**同一份渲染逻辑需要在多个后端重复维护**的问题。C++ 中保留生成的字符串和字节数组是预期行为；禁止的是手写多套实现、手工复制编译结果和直接修改生成文件。

- D3D11 使用的 HLSL 也走 `scc`，统一处理语义和反射命名。
- 本次保留现有 Pass、Technique、RenderState、材质和调度逻辑。不将 Sample 全部改成运行时加载 `.tshader`，也不改变已有 Bundle / UI 资源路径。
- 优先保持已支持后端的行为和最低设备要求。补齐 Vulkan、GLES3、Metal 等缺失能力单独验收，不以生成了文件作为支持证明。
- 工具链、Core、RHI 或 Renderer 的缺陷单独登记、修复和验证。不得在 Sample 中长期手改生成结果来规避底层问题。
- 专门测试后端源码、命名或绑定行为的用例允许保留明确登记的测试输入，详见 P5。`03-IntersectionApp` 的 NullRenderer 空桩不在迁移范围内。

## 2. 现状与迁移清单

### 2.1 现有公共链路

源文件位于 [`assets/samples/shaders/`](../../../assets/samples/shaders/)。老 Sample 通过 [`Common/SampleShaders.cpp`](../../../source/Samples/Common/SampleShaders.cpp) 按平台包含 `SampleShaders_{hlsl,gl4,gles3,vk,msl}.h`，再从中选择对应常量。

现有 [`embed-sample-shaders.ps1`](../../../source/Tools/SampleShaderEmbedder/embed-sample-shaders.ps1) 从 `output/` 读取已编译产物，通过 `$jobs` 替换公共头文件里的指定常量。它只覆盖部分常量，不负责完整编译，也未覆盖 Metal。`SampleShaders_msl.h` 有 23 个常量，需要逐项建立源文件映射并核对实际行为；不能只凭代码风格判定某个常量的生成来源。

### 2.2 需要迁移的 14 个 Sample

下列后端指当前专用 Shader 文件中的实现或选择分支，不表示已通过实机验证。前 12 个图形 Sample 在现有源目录下未找到相应的独立源文件，其专用 Shader 也没有 Vulkan 数据分支。

**P2：基础验证类（已完成）**

- [x] [`35-ReadbackApp`](../../../source/Samples/35-ReadbackApp/ReadbackShaders.cpp)：Solid / Spin VS、Solid / Sample2D PS；D3D11、GL4、GLES3、Metal。首个试点。
- [x] [`34-ResizeWindowApp`](../../../source/Samples/34-ResizeWindowApp/ResizeWindowShaders.cpp)：Solid / Spin VS、Solid / Sample2D PS；D3D11、GL4、GLES3、Metal。已核对常量缓冲名（`ResizeDemoCB` vs `ReadbackDemoCB`）与 GL/GLES 下 Sample2D UV 翻转差异，确认不与 Readback 共用源文件。
- [x] [`36-GPUQueryApp`](../../../source/Samples/36-GPUQueryApp/GPUQueryShaders.cpp)：Solid VS、Solid / Sample2D / Workload PS；D3D11、GL4、GLES3、Metal。
- [x] [`26-OcclusionCullingApp`](../../../source/Samples/26-OcclusionCullingApp/OcclusionCullingShaders.cpp)：城市场景 VS / PS；D3D11、GL4、GLES3、Metal。

**P3：常规图形类（已完成，D3D11、GL4、Metal 分支）**

- [x] [`25-PointLightShadowApp`](../../../source/Samples/25-PointLightShadowApp/PointLightShadowShaders.cpp)：阴影距离、房间光照、光源标记与降级路径。
- [x] [`29-TextureUpdateApp`](../../../source/Samples/29-TextureUpdateApp/TextureUpdateShaders.cpp)：基础光照、2D、2D Array、3D 和 CubeMap 采样。
- [x] [`31-ReflectionProbeApp`](../../../source/Samples/31-ReflectionProbeApp/ReflectionProbeShaders.cpp)：展厅、反射材质与降级路径。
- [x] [`27-SoftParticleApp`](../../../source/Samples/27-SoftParticleApp/SoftParticleShaders.cpp)：场景、深度采样、软粒子与最终输出。

**P4：复杂渲染管线类（已完成）**

- [x] [`33-ReversedZApp`](../../../source/Samples/33-ReversedZApp/ReversedZShaders.cpp)：场景、阴影、天空盒与深度验证；D3D11、GL4、Metal。
- [x] [`32-HiZOcclusionApp`](../../../source/Samples/32-HiZOcclusionApp/HiZOcclusionShaders.cpp)：线性深度、软硬件归约、场景与监视画面；D3D11、GL4、Metal。
- [x] [`30-ClearColorMRTApp`](../../../source/Samples/30-ClearColorMRTApp/ClearColorMRTShaders.cpp)：MRT、透明累积与合成、窗口与玻璃材质；D3D11、GL4、Metal。
- [x] [`28-OITApp`](../../../source/Samples/28-OITApp/OITShaders.cpp)：透明构建、普通前向和降级路径；D3D11、GL4。

**P5：混合来源及计算类（已完成）**

- [x] [`20-ComputeApp`](../../../source/Samples/20-ComputeApp/ComputeShaderSources.cpp)：44 个源码获取函数，覆盖 CS、VS、PS、GS。复用 13 个已有源文件（微调 5 个对齐格式/跨阶段寄存器/FXC 限制）、新增 28 个权威 HLSL 源文件（含 1 个四色编译期宏变体）；清理公共 `COMPUTE_LINEAR_WRITE*` 重复定义，删除 `kDummyVK`，登记 K25 GL 旧版 `SPIRV_Cross_Combined` 向后兼容测试特例。
- [x] [`23-HDRApp`](../../../source/Samples/23-HDRApp/HDRBloomComputeSources.cpp)：迁移 Downsample / Upsample 两个 Compute Bloom 内核至权威源 `HDRBloomDownsample.cshader` / `HDRBloomUpsample.cshader`，按 4 种 UAV 像素格式（`rgba16f`/`rgba32f`/`r11g11b10f`/`rgba8`）离线生成变体，运行时仅选择；消除手写 HLSL/GLSL 及 `%FORMAT%` 替换。图形路径随 P6 验证。

## 3. 目标设计

### 3.1 源文件与生成文件

沿用 `.vshader`、`.pshader`、`.cshader` 和 `#pragma` 入口约定。Geometry Shader 拟用 `.gshader`，先在 P0 验证。公共函数放入 `.cginc`，平台差异优先通过统一的编译宏表达。

建议目录如下。首批保留现有文件的位置，由清单显式映射，避免目录调整和渲染行为变化混在一次提交中。

```text
assets/samples/shaders/
├── Common/                      # 多个 Sample 复用的阶段源码
├── Include/                     # 公共 .cginc
├── ReadbackApp/                 # 各 Sample 独有的源码，按需建立同名目录
├── ComputeApp/
├── HDRApp/
└── output/                      # 编译中间产物，不提交

source/Samples/
├── Common/
│   ├── SampleShaders.cpp        # 现有公共常量的编译入口
│   ├── SampleShaders_*.h        # 公共生成结果
│   └── SampleShaderSource.h/.cpp  # 拟新增的公共数据与选择接口
└── 35-ReadbackApp/
    ├── ReadbackShaders.h/.cpp   # 对外接口、创建及业务逻辑
    └── Generated/
        └── ReadbackShaders_*.h  # 仅本 Sample 使用的生成结果
```

公共 Shader 集中生成，专用 Shader 只由所属 Sample 的一个编译单元按平台包含，避免所有 Sample 都编入无关的 SPIR-V 数组。生成头文件提交 Git，标明生成来源和再生成命令；中间输出、缓存和临时文件不提交。

目标及建议生成文件后缀：

- Direct3D 11：`-t hlsl` → `_hlsl.h`。
- OpenGL 4：`-t glsl` → `_gl4.h`。
- OpenGL ES 3：`-t essl` → `_gles3.h`。
- Vulkan：`-t spirv` → `_vk.h`。
- Metal：`-t msl_macos` → `_msl_osx.h`，`-t msl_ios` → `_msl_ios.h`。不同平台分开生成和选择，不按同一个 MSL 语言枚举混用。

### 3.2 Samples 层公共接口

`SampleShaderSource` 负责按当前平台、Renderer 和目标变体选择数据，返回数据指针、有效字节长度、阶段和语言。可提供 `ShaderVariant` 创建助手，但不统一接管各 Sample 的反射、编译时机或 Pass 组装。

- 文本长度不包含末尾 `\0`；SPIR-V 使用 `alignas(4)` 字节数组和明确长度，不可使用 `strlen`。例如 `ReadbackShaders.cpp` 的 `compileStage()` 需要先改为接收显式长度。
- 缺失目标时返回明确失败，日志给出 Sample、Shader、阶段和后端。可选功能由业务代码按能力走已验证的降级路径，不得将未知后端默认映射为 HLSL。
- 保留原有 `ShaderKeyword`、阶段、语言及资源绑定契约。首批保留现有 `*Shaders.h` 对外接口，缩小调用方改动。

### 3.3 生成工具与清单

在 `source/Tools/SampleShaderEmbedder/` 下已落地跨平台 Python 生成器 [`generate_sample_shaders.py`](../../../source/Tools/SampleShaderEmbedder/generate_sample_shaders.py)、清单 [`shaders.json`](../../../source/Tools/SampleShaderEmbedder/shaders.json) 和 [`README.md`](../../../source/Tools/SampleShaderEmbedder/README.md)，并将 [`embed-sample-shaders.ps1`](../../../source/Tools/SampleShaderEmbedder/embed-sample-shaders.ps1) 收敛为转发至 Python 生成器的薄封装层，不再独立维护两份映射。

清单至少记录：所属 Sample、逻辑 ID、源文件、阶段、入口、C++ 符号、目标后端、编译参数、宏、变体、输出位置与例外原因。入口和阶段与源文件 `#pragma` 交叉校验。相同文件名或不同宏产生的变体必须隔离输出，不能相互覆盖。

以下为已落地命令行接口，工作目录为 `source/Tools/SampleShaderEmbedder/`：

```powershell
python generate_sample_shaders.py --all
python generate_sample_shaders.py --sample ReadbackApp
python generate_sample_shaders.py --target msl_macos
python generate_sample_shaders.py --sample HDRApp --target glsl
python generate_sample_shaders.py --verify
```

生成器要求：

1. 按清单调用 `scc -N`，首版每次只传一个 `-t`。虽然命令行接受多目标，[`T3DShaderCrossApp.cpp`](../../../source/Tools/ShaderCrossCompiler/Source/T3DShaderCrossApp.cpp) 启动时仍按单个目标字符串选择 Console Renderer，需实测 Metal 目标和插件环境。
2. 为每次生成创建干净的临时输出目录。检查返回码、诊断信息、预期产物、长度和格式，不能误用上次的文件。SPIR-V 至少校验完整头、字节对齐和入口，不能只检查魔数。
3. 支持公共 include、预处理宏和格式变体。增量生成须跟踪 `.cginc`、参数和工具版本变化；无法确定依赖时重新编译。
4. 固定输出顺序、编码和换行，避免绝对路径和时间戳。只替换有变化的文件；本次请求全部成功后再更新正式结果，失败保留原文件。局部生成不删除其他目标。
5. `--verify` 从权威源重新生成到临时目录并比较，报告缺失、过期和多余文件，不改工作区。差异或编译错误返回非零值；明确区分不支持与未验证。
6. 后续可提供 `GenerateSampleShaders`、`VerifySampleShaders` 两个可选 CMake 目标。普通 Sample 构建直接使用已提交的生成文件，不强制依赖 Python 或宿主机 `scc`。

## 4. 实施阶段与验收

### P0：验证 `scc` 和迁移前基准

- [x] 记录工具版本、编译参数、目标设备、当前通过的用例、画面或回读基准，以及已知失败和跳过项。
- [x] 用 `05-GeometryApp`、`ForwardPass`、`GPUSkinForwardPass` 验证顶点属性、矩阵、光照、阴影、蒙皮和纹理采样。
- [x] 用 `ComputeLinearWrite`、`ComputeSaxpy`、`HDRBloomDownsample` 验证 CS、CB、SRV、UAV 与写入格式；用 `pointExpandFullscreenGSSource()` 验证几何阶段及目标限制。
- [x] 核对 GLSL / ESSL 版本。[`T3DShaderCompiler.cpp`](../../../source/Tools/ShaderCrossCompiler/Source/T3DShaderCompiler.cpp) 将 Shader Model 5.0 映射到 GLSL 450 / ESSL 320；现有部分手写实现只需 GLSL 430、ESSL 310 或 300。不能默认提高最低设备要求（已在 `scc` 新增 `-m <version>` 显式指定目标方言版本）。
- [x] 核对 Metal 生成入口与 [`T3DMetalContext.mm`](../../../source/Plugins/Renderer/Metal/Source/T3DMetalContext.mm) 的函数查找规则，以及 Buffer / Texture / Sampler 索引；核对 Vulkan 入口、Descriptor Set 和 Binding。

**通过条件**：每个目标分别记录“已生成、原生编译与反射通过、实机运行通过”三层证据。设备不可用标为未验证，能力不支持给出原因。阻断现有后端的缺陷先独立解决。

#### P0 验收记录（2026-12-28）

**1. 环境、工具版本与编译参数**

- 仓库提交：`Refactor` 分支（基准提交 `c211e24f`）
- 目标测试设备：Windows x64（Intel Core Ultra 7 265KF, 130GB RAM, NVIDIA GeForce RTX 5060）；Android / macOS / iOS 设备当前不可用
- 工具版本：`scc.exe` `0.0.1`（`source/bin/Windows/Debug/scc.exe`）、`dxcompiler.dll` `1.9.0.5403 (release-1.9.2607, f77bcaa4c)`、`spirv-cross` 上游 `vulkan-sdk-1.4.370.0`（commit `9386697ee5848b5244ebd39009568822a9d915bb`，`source/External/spirv-cross/`，零本地补丁）
- 原生校验工具：`d3dcompiler_47.dll`（`D3DCompile`）、Vulkan SDK `1.4.341.1`（`glslangValidator.exe`、`spirv-val.exe`）
- 标准验证参数：`scc <input> -o <outDir> -t <target> -N -O0`（版本降级验证附加 `-m <version>`）

**2. P0 阶段发现并独立修复的阻断缺陷**

1. **Console 模式初始化 ShadowMap 导致 `scc` 崩溃/退出 `rc=16900`**：`Agent::init` 未保存 `isWindowApp`，`setActiveRHIRenderer()` 无条件调用 `mRenderPipeline->init()`，而 `D3D11/VK/MetalConsoleContext::createRenderTexture()` 返回 `nullptr`。已修复 `T3DAgent.h/.cpp` 与 `T3DShaderCrossApp.cpp`（同步修复 `autoCreateWindow=false` 与 macOS `MetalRendererConsole` 插件加载）。
2. **`scc` 命令行与版本传递缺陷**：修复 `-h`/`-v` 未短路返回；新增 `-m <version>` 支持按目标覆盖 GLSL/ESSL/HLSL/MSL 版本（如 `essl -m 300`、`glsl -m 430`）；修复 MSL 误将 HLSL `#pragma target`（`"40"`/`"50"`）写入 `msl_version` 的问题（默认 `20100` 即 MSL 2.1，支持点分格式如 `2.1`）。
3. **D3D11 Compute `RWTexture.GetDimensions()` 生成非法 HLSL（阻断 `HDRBloomDownsample`）**：旧版 2019 年 `spirv-cross`（`cb686a5d`）的 `OpImageQuerySize` 未区分 storage image（`RWTexture*`），导致 FXC 报 `error X3017`。**不改第三方源码**，已将 `source/External/spirv-cross/` 整体升级为上游原生 `vulkan-sdk-1.4.370.0`（`9386697e`，零本地补丁）；上游原生通过 `spvImageSize(RWTexture2D<float4>, out uint)` 修复此问题，并同时顺带解决了旧版对 `ComputeParticleCull` / `ComputeParticleUpdate` / `ParticleDraw.vshader` 报 `Reading structs from ByteAddressBuffer not yet supported.` 的既有缺陷。
   - **升级对拍捕获并修复的适配缺陷**：新版 SPIRV-Cross 的 `compiler.get_name()` 保留 SPIR-V 原始 `OpName` 点号（如 `"type.RWStructuredBuffer.uint"` / `"counter.var.gVisible"`），导致 `T3DSpirvCrossDriver.cpp` 的 `renameStorageBuffers()` 原下划线匹配失效。已在 `T3DSpirvCrossDriver.cpp` 中增加 `normalizeOpName()`（将 `.` 归一化为 `_` 后匹配），恢复所有 `T3D_Buffer_<kind>l<len><name>`（`sb`/`rwsb`/`rwbab`/`cnt`）命名；对 `embed-sample-shaders.ps1` 托管的全部 44 个公共常量对拍确认：26/44 逐字节完全一致，全部 41 个有效常量的反射契约 100% 一致（其余 3 项为旧头文件中的 `COMPUTE_LINEAR_WRITE` 占位符及旧版未重命名 ESSL）。
   - **全仓 38 个 `assets/samples/shaders/` 回归**：GLSL `glslangValidator` 38/38 PASS，HLSL `D3DCompile` 37/38 PASS（仅 `ComputeReflectProbe.cshader` 因无条件写共享内存触发 FXC 静态竞争检查 `error X3694`，P5.1 专项核对）。
4. **Metal MSL 入口命名与资源槽位冲突**：`T3DSpirvCrossDriver.cpp` 原先保留 HLSL 入口名（`vert`/`frag`/`CSMain`）且仅对 `separate_images`/`separate_samplers` 重排 binding，导致 `T3DMetalContext.mm` / `T3DMetalMSLReflect.cpp` 查找不到入口，且 `ComputeSaxpy`（3 个 buffer 均落 `[[buffer(0)]]`）与 `HDRBloomDownsample`（SRV/UAV 均落 `[[texture(0)]]`）发生槽位冲突。已统一将 MSL 入口重命名为 `main0`，并对 `uniform_buffers + storage_buffers` 连续编号 `[[buffer(0..N)]]`、对 `separate_images + storage_images` 连续编号 `[[texture(0..N)]]`。
5. **GLSL Geometry Shader `gl_PerVertex` 冲突**：`T3DSpirvCrossDriver.cpp` 无条件设置 `opts.separate_shader_objects = true` 导致 GLSL GS 产出非法无实例名 `in/out gl_PerVertex` 重声明。已限制仅 VS/PS 启用 `separate_shader_objects`。

**3. 9 个代表性 Shader × 6 个目标的三层证据**

测试样本：图形（`GeometryApp.vshader/.pshader`、`ForwardPass.vshader/.pshader`、`GPUSkinForwardPass.vshader`）、计算（`ComputeLinearWrite.cshader`、`ComputeSaxpy.cshader`、`HDRBloomDownsample.cshader`）、几何（提取自 `pointExpandFullscreenGSSource()` 的 `PointExpandFullscreen.gshader`）。

| 目标（后缀） | 层 1：已生成 | 层 2：原生编译与反射核对 | 层 3：实机运行（Windows RTX 5060） | 已知限制与备注 |
| --- | --- | --- | --- | --- |
| `hlsl`（D3D11） | 8/9 生成；GS 按预期拒绝（`GS, HS, and DS has not been supported yet.`） | 8/8 通过 `D3DCompile`（`vs_5_0`/`ps_5_0`/`cs_5_0`，入口 `main`，与 `T3DD3D11ContextBase.cpp:141` 一致）；反射正常 | **通过**：`35-ReadbackApp` `ALL PASS`（61 帧 `pass=308 fail=0`）、`20-ComputeApp` `42/42 PASS`、`05-GeometryApp`/`12-ShadowApp`/`13-SkeletalAnimationApp`/`23-HDRApp`（Compute Bloom）均正常 | `ComputeSaxpy` 中 `StructuredBuffer` 被 SPIRV-Cross 降级为 `ByteAddressBuffer`；GS 暂不支持跨编译到 HLSL |
| `glsl`（OpenGL 4） | 9/9 生成（默认图形 `#version 400`、计算 `#version 450`、GS `#version 400`；`-m 430` 生成 `#version 430`） | 9/9 通过 `glslangValidator`（含 GS 及 `-m 430`）；`T3DGL4Context` 通过解析 `T3D_Buffer_<kind>l<len><name>` + `glShaderStorageBlockBinding` 动态重分配 SSBO binding，无运行期冲突 | **通过**：`35-ReadbackApp` `ALL PASS`（61 帧 `pass=308 fail=0`）、`20-ComputeApp` `42/42 PASS`、`05-GeometryApp`/`12-ShadowApp`/`13-SkeletalAnimationApp`/`23-HDRApp`（Compute Bloom）均正常 | `[[vk::image_format("rgba16f"/"rgba8")]]` 可正确输出 GLSL image format；`r11f_g11f_b10f` 产出无限定符 `writeonly image2D`，P5.2 需确认 |
| `essl`（GLES 3） | 9/9 生成（默认图形 `#version 310 es`、计算 `#version 320 es`、GS `#version 310 es` + `GL_EXT_geometry_shader`；`-m 300`/`-m 310` 可按需降级） | 9/9 通过 `glslangValidator`（含 GS 及 `-m 300`）；**注意**：GLES 3.1/3.2 无 `glShaderStorageBlockBinding`，`ComputeSaxpy` 双 SSBO 同为 `binding = 0` 在 GLES3 存在静态绑定冲突风险，迁移多 SSBO 计算着色器时须显式避免 | **未验证**（当前无 Android/GLES3 设备） | 图形 Shader 须通过 `-m 300` 保持 ESSL 300 最低要求；计算 Shader 通过 `-m 310` 保持 ESSL 310 |
| `spirv`（Vulkan） | 9/9 生成（含 GS） | 9/9 通过 `spirv-val`；`T3DVKContext.cpp:3105,3261` 使用 `spirv-reflect` 动态读取入口名；`PS_BINDING_OFFSET = 16`（要求 VS bindings 在 `0..15`）。**重要**：未写 `: register(...)` 的图形 Shader 由 DXC 自动递增分配无冲突（`s0b0..s0b7`）；但显式写 `: register(b0/t0/u0)` 的 `ComputeSaxpy`、`HDRBloomDownsample` 在无 `-fvk-*-shift` 时全落 `set=0, binding=0` 造成 Descriptor 冲突 | **部分通过 / 能力受限**：`05-GeometryApp`/`12-ShadowApp`/`23-HDRApp` 可启动渲染无错；`35-ReadbackApp` 无 Vulkan 内嵌源（跳过）；`20-ComputeApp` 因 Vulkan `compute=0` 全部 `42 skipped`；`13-SkeletalAnimationApp` 存在迁移前既有 Vulkan Validation 错误（`RenderTarget::getColorSubresource` 越界 + `vkCreateGraphicsPipelines`） | `T3DVKContext.cpp:3490,3504` 的 `createGeometryShader` / `createComputeShader` 当前为空桩，Vulkan 不支持 GS/CS；后续迁移带显式 register 的 Shader 至 Vulkan 需统一规划 DXC `-fvk-*-shift` 或去除冲突寄存器绑定 |
| `msl_macos`（Metal macOS） | 8/9 生成（默认 MSL 2.1）；GS 按预期拒绝（`MSL doesn't have GS.`） | 静态校验 8/8 入口均为 `main0`（匹配 `T3DMetalContext.mm:3028` 与 `T3DMetalMSLReflect.cpp:1587` 首选入口），`[[buffer]]`/`[[texture]]`/`[[sampler]]` 零重复且 buffer 槽均 `< 23`（避开 VB 槽 23..30）；未跑 `xcrun metal` 原生编译（无 macOS 环境） | **未验证**（当前无 macOS 设备） | `T3DMetalMSLReflect.cpp` 当前仅完整支持图形 VS/PS 反射，尚不支持 `kernel` / `device` / `access::write` Compute UAV（参见 Metal 文档 12） |
| `msl_ios`（Metal iOS） | 8/9 生成（默认 MSL 2.1）；GS 按预期拒绝 | 同 `msl_macos`（入口 `main0`、零槽位冲突）；未跑 `xcrun metal` 原生编译（无 iOS/macOS 环境） | **未验证**（当前无 iOS 设备） | 同 `msl_macos` |

**4. Windows（RTX 5060）迁移前实机基线汇总**

- **Direct3D11**：`35-ReadbackApp --frames=60` `ALL PASS`（`exit=0`, `pass=308 fail=0`, `Full=1 ROI=1 Snap=1 MSAA=1 Linear=1 Neg=1`, PPM 导出正常）；`20-ComputeApp` `42 passed, 0 failed, 0 skipped`；`05-GeometryApp` / `12-ShadowApp` / `23-HDRApp`（`6 bloom mips, downsample / upsample run as compute`）均 0 ERROR；`13-SkeletalAnimationApp` 仅含预期负例日志 `Animation clip [NonExistentClip] not found`。
- **OpenGL 4**：`35-ReadbackApp --frames=60` `ALL PASS`（`exit=0`, `pass=308 fail=0`）；`20-ComputeApp` `42 passed, 0 failed, 0 skipped`；`05-GeometryApp` / `12-ShadowApp` / `23-HDRApp`（Compute Bloom，有 8 条既有 NVIDIA GL shadow sampler 状态告警 `id=131222`）均 0 ERROR；`13-SkeletalAnimationApp` 仅含预期负例日志。
- **Vulkan**：`05-GeometryApp` / `12-ShadowApp` / `23-HDRApp` 0 ERROR；`35-ReadbackApp` 提示 `renderer [Vulkan] has no embedded shader sources yet` 后退出；`20-ComputeApp` `compute=0` 全部 `0 passed, 0 failed, 42 skipped`；`13-SkeletalAnimationApp` 存在迁移前既有的无颜色附件 `getColorSubresource` 越界与 `vkCreateGraphicsPipelines` Validation 错误。

### P1：落地生成器和公共接口

- [x] 用已有公共 Shader 建立首批清单，比较新旧产物，解释版本、宏或语义差异后再替换。
- [x] 实现 §3 的生成与选择能力，验证文本、SPIR-V、两类 MSL 的处理和缺失目标报错。
- [x] 验证重复生成无差异、修改公共 include 能触发更新、失败不会污染已有文件、`--verify` 能识别过期结果。

**通过条件**：干净工作区能够再生成首批产物；不安装生成工具也能正常构建使用已提交产物的 Sample。

#### P1 验收记录（2026-12-28）

**1. 落地产物与公共接口**

- **Samples 层公共接口**：新增 [`source/Samples/Common/SampleShaderSource.h`](../../../source/Samples/Common/SampleShaderSource.h) / [`.cpp`](../../../source/Samples/Common/SampleShaderSource.cpp)（仅包含 `<Tiny3D.h>`），提供 `SampleShaderTarget`（`kUnknown`/`kHLSL`/`kGLSL`/`kESSL`/`kSPIRV`/`kMslMacOS`/`kMslIOS`，严格区分 macOS/iOS Metal）、`SampleShaderBlob` / `SampleShaderSourceSet` / `SampleShaderSource`、`makeTextShaderBlob`（不含末尾 `\0`）与 `makeBinaryShaderBlob`（绝不使用 `strlen`）、`resolveSampleShaderTargetForPlatform` / `resolveSampleShaderTarget` / `getActiveSampleShaderTarget`（未知后端明确返回 `kUnknown`，绝不回退 HLSL）、`selectSampleShaderSource`（SPIR-V 额外校验 >=20 字节头、4 字节长度与指针对齐、魔数 `0x07230203`，缺失或非法时以 `T3D_LOG_ERROR` 输出 Sample/Shader/Stage/Target）及 `createSampleShaderVariant`。
- **离线跨编译与嵌入生成器**：新增 [`generate_sample_shaders.py`](../../../source/Tools/SampleShaderEmbedder/generate_sample_shaders.py)（纯 Python 3 标准库）、[`shaders.json`](../../../source/Tools/SampleShaderEmbedder/shaders.json) 与 [`README.md`](../../../source/Tools/SampleShaderEmbedder/README.md)；[`embed-sample-shaders.ps1`](../../../source/Tools/SampleShaderEmbedder/embed-sample-shaders.ps1) 收敛为转发至 Python 生成器的薄封装。
  - 单次 `scc -N` 调用仅传单个 `-t`，运行在独立临时子目录与独立 `-n` 基础名，隔离同源文件多宏变体。
  - 交叉校验源文件 `#pragma <stage> <entry>`；校验文本编码/无 `\0`/方言头及 SPIR-V 完整 5-word 头部、指令流、`ExecutionModel` 与 `OpEntryPoint`。
  - 增量缓存落盘至被忽略目录 `assets/samples/shaders/output/.embedder_cache/`，缓存键覆盖生成器版本、`scc` 与核心库指纹、编译参数/宏、源文件及递归 `#include`（`.cginc`）内容哈希；不可解析 include 自动强制重编。
  - 全部任务成功后才按字节比对原子替换变化文件；失败不改写工作区；局部生成不删除其他目标。
  - `--verify` 禁用缓存从权威源重编到临时目录比对，报告 `MATCH`/`MISSING`/`STALE`/`EXTRA` 并明确区分 `[UNSUPPORTED]`、`[UNVERIFIED]`、`[LEGACY-REGISTERED]`。
- **可选 CMake 目标**：在 [`source/CMakeLists.txt`](../../../source/CMakeLists.txt) 的 `TINY3D_BUILD_TOOLS` 分支中新增可选手工目标 `GenerateSampleShaders`、`VerifySampleShaders`（未找到 Python3 时跳过注册；普通 Sample 构建不依赖 Python 或 `scc`）。

**2. 首批公共清单覆盖与新旧产物差异说明**

- 清单纳入 `Common` 输出组共 24 个公共 Shader、134 个编译任务（`hlsl` 24、`glsl` 24、`essl` 16、`spirv` 24、`msl_macos` 23、`msl_ios` 23），生成 6 个头文件：`SampleShaders_{hlsl,gl4,gles3,vk,msl_osx,msl_ios}.h`。
- 差异核对结论：
  1. `PostProcessFullscreen.vshader` 的 `#if defined(TINY3D_OPENGL) || defined(TINY3D_OPENGLES)` 通过清单 `targetDefaults` 统一传入各平台宏（`TINY3D_OPENGL=1`、`TINY3D_OPENGLES=1`、`TINY3D_DIRECT3D11=1`、`TINY3D_VULKAN=1`、`TINY3D_METAL=1` + 平台子宏）后，GLSL/ESSL 与旧产物一致。
  2. `InvertEffect` / `TintEffect` / `GrayscaleEffect` 的旧 HLSL/SPIR-V 过期（旧脚本漏登记，仍使用旧采样代码）；新生成已与源文件 `_MainTex.Load(...)` 同步，四后端统一。
  3. SPIRV-Cross 升级至 `vulkan-sdk-1.4.370.0` 带来等价语义改进（如 `gl_FragCoord.w = 1.0 / gl_FragCoord.w`、`SPIRV_CROSS_UNROLL`、去掉循环尾冗余 `continue`）。
  4. `COMPUTE_LINEAR_WRITE` 在旧 `hlsl`/`vk` 中为占位符（`"// placeholder\n"` / `{ 0x00 }`）、旧 `gles3` 缺失 `T3D_Buffer_rwsbl7gOutput` 命名，现全部替换为真实编译产物。
  5. 旧手写 `SampleShaders_msl.h`（23 项）按 P6 规划暂保留不改，在清单 `ignoredLegacyFiles` 中显式登记；同时已生成 `SampleShaders_msl_osx.h`（`*_MSL_OSX`）和 `SampleShaders_msl_ios.h`（`*_MSL_IOS`）以验证双 Metal 目标链路。
- 清单显式登记 10 项 `[UNSUPPORTED]`（桌面专用 HDR/SRGB 的 `essl` 8 项；Metal Compute UAV 未实现的 `ComputeLinearWrite` 的 `msl_macos`/`msl_ios` 2 项）及 63 项 `[UNVERIFIED]`（无 Android/macOS/iOS 实机设备的 62 项；Vulkan `createComputeShader` 为空桩的 `ComputeLinearWrite` 1 项）。

**3. 验收测试结果**

- **全量生成与幂等性**：`generate_sample_shaders.py --all` 二次运行 `compiled=0 | cached=134 | updated=0 | unchanged=6`；局部 `--sample Common --target glsl` 仅处理 1 个目标，不修改其余 5 个头文件。
- **全量校验**：`embed-sample-shaders.ps1 -Verify` 与 CMake 目标 `VerifySampleShaders` 均返回 `exit=0`（`compiled=134 | matched=6 | missing=0 | stale=0 | extra=0`）。
- **生成器 10 项集成测试（独立临时目录）**：验证公共 `.cginc` + 2 个隔离宏变体生成、二次生成 100% 缓存命中且 mtime 不变、修改 `.cginc` 触发重编与更新、局部生成不删其他目标、编译失败返回非零且零污染原文件、`--verify` 准确识别 `STALE`/`MISSING`/`EXTRA` 且不改动工作区、`#pragma` 入口不匹配报错，10/10 PASS。
- **C++ `SampleShaderSource` 单元测试（MSVC `/W3 /std:c++17`，链接 `T3DCore`）**：同时包含全部 6 个新生成头文件零警告编译通过；验证文本长度不含 `\0`、SPIR-V `alignas(4)` 与完整头/对齐/魔数校验（拒绝假占位 `{0x00}`）、macOS/iOS 双 MSL 独立选择、未知后端返回 `kUnknown` 绝不回退 HLSL、缺失目标与无活动 Renderer 报错日志、以及 `createSampleShaderVariant` 正确传递阶段/语言/显式长度，6/6 PASS。
- **Sample 构建与实机回归（Windows RTX 5060）**：增量构建 `05-GeometryApp`、`19-PostProcessingApp`、`35-ReadbackApp`、`23-HDRApp`、`24-SRGBApp`、`12-ShadowApp`、`13-SkeletalAnimationApp` 均 0 警告 0 错误；`05-GeometryApp`、`19-PostProcessingApp`、`23-HDRApp`、`24-SRGBApp`、`12-ShadowApp` 在 `Direct3D11`、`OpenGL 4`、`Vulkan` 三个后端共 15/15 启动运行 0 ERROR。


### P2：以 `35-ReadbackApp` 完成首个端到端迁移

- [x] 1. 提取 Solid VS、Spin VS、Solid PS、Sample2D PS，核对 `ReadbackDemoCB`、顶点语义、UV 方向和采样器。
- [x] 2. 生成专用头文件，改用公共数据接口，保留 `createReadbackShaders()` 的调用方式及原有反射、编译检查。
- [x] 3. 对比迁移前后的回读结果、负例检查、`ALL PASS` 状态和退出码。`UNSUPPORTED` 不能算通过。
- [x] 4. 试点通过后依次迁移 `34-ResizeWindowApp`、`36-GPUQueryApp`、`26-OcclusionCullingApp`，验证窗口缩放、查询工作负载及遮挡结果。

**通过条件**：原有可运行后端无新增失败。确认测试有效后删除对应手写字符串，再将试点流程用于其他 Sample。

#### P2 验收记录（2026-12-28）

**1. 发现并独立修复的工具链与生成器缺陷**

1. **ESSL 300 跨阶段 varying 命名不匹配（阻断 OpenGL ES 3.0 链接）**：审阅 `35-ReadbackApp` 生成的 `essl -m 300` 产物发现，ESSL 300 不允许在 VS output / PS input 上使用 `layout(location = N)`，只能按变量名链接；而 DXC 默认将 VS 输出命名为 `out_var_*`、PS 输入命名为 `in_var_*`，直接链接会导致 PS 读取未定义输入。已在 [`T3DSpirvCrossDriver.cpp`](../../../source/Tools/HLSLCross/Source/T3DSpirvCrossDriver.cpp) 中修复：当目标为 `HLSLTarget::kEssl` 且 `opts.version < 310` 时，按 SPIR-V `DecorationLocation` 将跨阶段接口（非 FS 的 `stage_outputs` 与非 VS 的 `stage_inputs`）统一重命名为 `t3d_loc<N>`，同时保留 VS 顶点输入（`layout(location = N) in in_var_*`）与 FS 输出（`layout(location = 0) out out_var_SV_Target`）不变。修复后全部 4 个 Sample 共 10 对 ESSL 300 VS/PS varying 100% 一致并通过 `glslangValidator -l` 校验，且 `Common`（ESSL 310+）产物零变化。
2. **生成器缓存键遗漏 `HLSLCross` 动态库**：修改 `HLSLCross` 并重建后，因 `scc.exe` 二进制哈希不变导致旧缓存命中。已在 [`generate_sample_shaders.py`](../../../source/Tools/SampleShaderEmbedder/generate_sample_shaders.py) 的 `compute_tool_fingerprint()` 中补入 `HLSLCross.dll` / `libHLSLCross.dylib` / `libHLSLCross.so`。
3. **显式绑定槽位契约**：`35-ReadbackApp`、`34-ResizeWindowApp`、`36-GPUQueryApp` 均以手动 RHI `setPSSamplers(0, ...)` 绑定槽位 0；未写 `: register(...)` 时 DXC 会将 `SamplerState` 自动分配到 `s1` 导致槽位偏移。上述三个 Sample 的 Sample2D PS 均在权威 HLSL 源中显式声明 `Texture2D<float4> uTex : register(t0);` 与 `SamplerState sampleruTex : register(s0);`（这批 Sample 不含 Vulkan 目标，无 binding 冲突）。

**2. `34-ResizeWindowApp` 与 `35-ReadbackApp` 核对结论（不共用源码）**

- 常量缓冲名称不同：`ReadbackDemoCB` vs `ResizeDemoCB`（GL4/GLES3 运行时按 `ConstantBuffer::getName()` 与 uniform block 名匹配绑定）。
- `Sample2D PS` 的 V 坐标翻转策略不同：`35-ReadbackApp` 在 VB 层面仅对 Q1 翻转 V（Q2/Q3/Q4 为 CPU 上传 top-down），因此 `ReadbackSample2D.pshader` 全后端均不翻转 V；`34-ResizeWindowApp` 与 `36-GPUQueryApp` 的 VB 不翻转 V，在 `ResizeSample2D.pshader` / `GPUQuerySample2D.pshader` 中通过 `#if defined(TINY3D_OPENGL) || defined(TINY3D_OPENGLES)` 翻转 `1.0f - input.uv.y`。

**3. 迁移产物清单（14 个权威 HLSL 源、20 个专用生成头文件）**

- **`35-ReadbackApp`**：`assets/samples/shaders/ReadbackApp/Readback{Solid,Spin}.vshader`、`Readback{Solid,Sample2D}.pshader` → `source/Samples/35-ReadbackApp/Generated/ReadbackShaders_{hlsl,gl4,gles3,msl_osx,msl_ios}.h`（`namespace Tiny3D::ReadbackGenerated`）；重构 [`ReadbackShaders.cpp`](../../../source/Samples/35-ReadbackApp/ReadbackShaders.cpp)，删除全部手写多后端字符串。
- **`34-ResizeWindowApp`**：`assets/samples/shaders/ResizeWindowApp/Resize{Solid,Spin}.vshader`、`Resize{Solid,Sample2D}.pshader` → `source/Samples/34-ResizeWindowApp/Generated/ResizeWindowShaders_{hlsl,gl4,gles3,msl_osx,msl_ios}.h`（`namespace Tiny3D::ResizeWindowGenerated`）；重构 [`ResizeWindowShaders.cpp`](../../../source/Samples/34-ResizeWindowApp/ResizeWindowShaders.cpp)，删除全部手写多后端字符串。
- **`36-GPUQueryApp`**：`assets/samples/shaders/GPUQueryApp/GPUQuerySolid.vshader`、`GPUQuery{Solid,Sample2D,Workload}.pshader`（保留 `[loop]` 防止工作负载循环被消除）→ `source/Samples/36-GPUQueryApp/Generated/GPUQueryShaders_{hlsl,gl4,gles3,msl_osx,msl_ios}.h`（`namespace Tiny3D::GPUQueryGenerated`）；重构 [`GPUQueryShaders.cpp`](../../../source/Samples/36-GPUQueryApp/GPUQueryShaders.cpp)，删除全部手写多后端字符串。
- **`26-OcclusionCullingApp`**：`assets/samples/shaders/OcclusionCullingApp/City.{vshader,pshader}`（`row_major float4x4` 对接 `Tiny3DPerDraw` / `Tiny3DPerFrame` / `tiny3d_CameraParams` / `CityParams`）→ `source/Samples/26-OcclusionCullingApp/Generated/OcclusionCullingShaders_{hlsl,gl4,gles3,msl_osx,msl_ios}.h`（`namespace Tiny3D::OcclusionCullingGenerated`）；重构 [`OcclusionCullingShaders.cpp`](../../../source/Samples/26-OcclusionCullingApp/OcclusionCullingShaders.cpp)，删除全部手写多后端字符串并清理原文件顶部零散的 `Core/Include/` 子头文件 include，确认 `tiny3d_enable_reflection`（`rpp.exe`）零错误通过。
- 四个 Sample 的 `essl` 均配置 `targetOverrides: { "essl": { "version": "300" } }` 维持 OpenGL ES 3.0 最低要求；`spirv` 在清单 `exceptions` 中显式登记为 `unsupported`（原 Sample 均无 Vulkan 路径），`essl` / `msl_macos` / `msl_ios` 显式登记为 `unverified`（无对应硬件设备）。

**4. Windows x64（RTX 5060）迁移前后实机对照与校验结果**

| Sample（测试命令） | 后端 | 迁移前基线 | 迁移后实测 | 结论 |
| --- | --- | --- | --- | --- |
| `35-ReadbackApp --frames=60` | Direct3D11 | `exit=0`, `ALL PASS (frames=61, pass=308, fail=0 \| Full=1 ROI=1 Snap=1 MSAA=1 Linear=1 Neg=1)` | `exit=0`, `ALL PASS (frames=61, pass=308, fail=0 \| Full=1 ROI=1 Snap=1 MSAA=1 Linear=1 Neg=1)` | 通过，反射 `ReadbackDemoCB` / `uTex(t0,s0)` 一致 |
| `35-ReadbackApp --frames=60` | OpenGL 4 | `exit=0`, `ALL PASS (frames=61, pass=308, fail=0 \| Full=1 ROI=1 Snap=1 MSAA=1 Linear=1 Neg=1)` | `exit=0`, `ALL PASS (frames=61, pass=308, fail=0 \| Full=1 ROI=1 Snap=1 MSAA=1 Linear=1 Neg=1)` | 通过，UBO/Combined Sampler 绑定 `t0 s0` 一致 |
| `35-ReadbackApp --frames=60` | Vulkan（负例） | 提示无内嵌源并退出 | `SampleShaderSource: missing embedded shader source ... target=[spirv]`, `exit=1` | 通过，缺失目标清晰报错、不回退 HLSL |
| `34-ResizeWindowApp --frames=40` | Direct3D11 | `exit=0`, `offscreen RT resized -> 641x359 (total resizes=1)`, 0 ERROR | `exit=0`, `offscreen RT resized -> 641x359 (total resizes=1)`, 0 ERROR | 通过，反射 `ResizeDemoCB` / `uTex(t0,s0)` 一致 |
| `34-ResizeWindowApp --frames=40` | OpenGL 4 | `exit=0`, `offscreen RT resized -> 641x359 (total resizes=1)`, 0 ERROR | `exit=0`, `offscreen RT resized -> 641x359 (total resizes=1)`, 0 ERROR | 通过，反射与 `t0 s0` 绑定一致 |
| `36-GPUQueryApp --frames=80` | Direct3D11 | `exit=0`, `ALL PASS (frames=81, pass=310, fail=0 \| OCC=1 BIN=1 DYN=1[0..2304] RNG=1 TS=1[light=0.008ms heavy=1.718ms heavy>light:77/77] NEG=1)` | `exit=0`, `ALL PASS (frames=81, pass=310, fail=0 \| OCC=1 BIN=1 DYN=1[0..2304] RNG=1 TS=1[light=0.008ms heavy=1.717ms heavy>light:77/77] NEG=1)` | 通过，Workload 循环保留、`heavy>light` 77/77 |
| `36-GPUQueryApp --frames=80` | OpenGL 4 | `exit=0`, `ALL PASS (frames=81, pass=314, fail=0 \| OCC=1 BIN=1 DYN=1[0..2304] RNG=1 TS=1[light=0.003ms heavy=2.264ms heavy>light:78/78] NEG=1)` | `exit=0`, `ALL PASS (frames=81, pass=314, fail=0 \| OCC=1 BIN=1 DYN=1[0..2304] RNG=1 TS=1[light=0.003ms heavy=1.713ms heavy>light:78/78] NEG=1)` | 通过，Workload 循环保留、`heavy>light` 78/78 |
| `26-OcclusionCullingApp --check-culling` | Direct3D11 | 1521 objects, OC visible `106.6 / 685.9`, `0 / 41 frames bad`, 0 ERROR | 1521 objects, OC visible `106.9 / 687.5`, `42 frames checked, 0 / 42 frames bad`, 0 ERROR | 通过，4 个 CB 反射与遮挡剔除一致 |
| `26-OcclusionCullingApp --check-culling` | OpenGL 4 | 1521 objects, OC visible `106.4 / 684.1`, `0 / 41 frames bad`, 0 ERROR | 1521 objects, OC visible `118.2 / 746.6`, `since start 0 / 65 frames bad`, 0 ERROR | 通过，4 个 UBO 反射与遮挡剔除一致 |

- **全量离线校验**：`python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py --verify` 返回 `exit=0`（`compiled=204 | matched=26 | missing=0 | stale=0 | extra=0`）。
- **未验证目标说明**：Android（`essl` 300）、macOS（`msl_macos`）与 iOS（`msl_ios`）因当前环境无对应实机设备标为 `unverified`（其中 ESSL 300 已完成 `glslangValidator -l` 与 `t3d_loc*` 跨阶段接口静态验证，MSL 已完成 `main0` 入口与 `[[buffer]]`/`[[texture]]`/`[[sampler]]` 槽位人工审阅）；Vulkan（`spirv`）维持原 Sample 不支持状态，登记为 `unsupported`。

### P3：常规图形 Sample

按 §2.2 顺序逐个迁移。验证阴影距离与 CubeMap 朝向、动态纹理各维度和层、反射探针更新、软粒子与深度交界、混合和最终输出。只提取已确认等价的公共代码，不为复用改变顶点格式或常量布局。

#### P3 验收记录（2026-12-28）

**1. 迁移产物清单（21 个权威 HLSL 源、16 个专用生成头文件）**

- **`25-PointLightShadowApp`**（5 源 / 4 头文件）：`assets/samples/shaders/PointLightShadowApp/PointLightShadow{Common.vshader,Distance.pshader,LitRoom.pshader,Marker.pshader,Fallback.pshader}` → `source/Samples/25-PointLightShadowApp/Generated/PointLightShadowShaders_{hlsl,gl4,msl_osx,msl_ios}.h`（`namespace Tiny3D::PointLightShadowGenerated`）；重构 [`PointLightShadowShaders.cpp`](../../../source/Samples/25-PointLightShadowApp/PointLightShadowShaders.cpp)，删除全部手写多后端字符串。`LitRoom.pshader` 显式声明 `TextureCube<float4> gDistanceCube : register(t0);` 与 `SamplerState samplergDistanceCube : register(s0);`，产出 `T3D_Combined_t0s0l13gDistanceCubesamplergDistanceCube` 与 Metal `[[texture(0)]]`/`[[sampler(0)]]`。
- **`29-TextureUpdateApp`**（6 源 / 4 头文件）：`assets/samples/shaders/TextureUpdateApp/TextureUpdate{Common.vshader,SolidLit.pshader,Tex2D.pshader,Tex2DArray.pshader,Tex3D.pshader,TexCube.pshader}` → `source/Samples/29-TextureUpdateApp/Generated/TextureUpdateShaders_{hlsl,gl4,msl_osx,msl_ios}.h`（`namespace Tiny3D::TextureUpdateGenerated`）；清理 [`TextureUpdateShaders.h`](../../../source/Samples/29-TextureUpdateApp/TextureUpdateShaders.h) 统一 `#include <Tiny3D.h>` 并重构 [`TextureUpdateShaders.cpp`](../../../source/Samples/29-TextureUpdateApp/TextureUpdateShaders.cpp)。四个采样 Shader 均使用 `gTex : register(t0)` + `samplergTex : register(s0)`，覆盖 2D / 2DArray / 3D / Cube 反射类型（GL4 反射 `type: 1/2/3/4`）；以权威 HLSL/GLSL 为准编写 `TextureUpdateSolidLit.pshader`，顺带消除了原手写 MSL 中光照方向和网格线公式的漂移。
- **`31-ReflectionProbeApp`**（4 源 / 4 头文件）：`assets/samples/shaders/ReflectionProbeApp/ReflectionProbe{Common.vshader,Showroom.pshader,Exhibit.pshader,Fallback.pshader}` → `source/Samples/31-ReflectionProbeApp/Generated/ReflectionProbeShaders_{hlsl,gl4,msl_osx,msl_ios}.h`（`namespace Tiny3D::ReflectionProbeGenerated`）；清理 [`ReflectionProbeShaders.h`](../../../source/Samples/31-ReflectionProbeApp/ReflectionProbeShaders.h) 统一 `#include <Tiny3D.h>` 并重构 [`ReflectionProbeShaders.cpp`](../../../source/Samples/31-ReflectionProbeApp/ReflectionProbeShaders.cpp)。`Exhibit.pshader` 三组纹理/采样器 `gEnvCube(t0,s0)`、`gIrradCube(t1,s1)`、`gAlbedoTex(t2,s2)` 在 GL4（`T3D_Combined_t0s0...`/`t1s1...`/`t2s2...`）与 MSL（`[[texture(0..2)]]`/`[[sampler(0..2)]]`）均连续且零冲突。
- **`27-SoftParticleApp`**（6 源 / 4 头文件）：`assets/samples/shaders/SoftParticleApp/SoftParticle{Camp.vshader,Camp.pshader,Particle.vshader,Particle.pshader,Present.vshader,Present.pshader}` → `source/Samples/27-SoftParticleApp/Generated/SoftParticleShaders_{hlsl,gl4,msl_osx,msl_ios}.h`（`namespace Tiny3D::SoftParticleGenerated`）；重构 [`SoftParticleShaders.cpp`](../../../source/Samples/27-SoftParticleApp/SoftParticleShaders.cpp)。
  - **无采样器深度逐像素读取核对**：`SoftParticleParticle.pshader` 使用 `Texture2D<float> gSceneDepth : register(t0);` + `gSceneDepth.Load(int3(int2(input.position.xy), 0))`，`scc` 生成的 GL4 代码为 `uniform sampler2D T3D_Combined_t0sxl11gSceneDepth;` + `texelFetch(..., ivec2(_input.position.xy), 0).x`（`T3DGL4ContextBase` 反射为 `texture 'gSceneDepth' t0, sampler '' s-1, type: 1`，`setupSamplerBindings` 正常绑定 `texUnit=0`），MSL 为 `texture2d<float> gSceneDepth [[texture(0)]]` + `gSceneDepth.read(uint2(_100.xy), _100.z).x`。
  - **离屏 RT 纹理原点分化**：`SoftParticlePresent.vshader` 通过 `#if defined(TINY3D_OPENGL) || defined(TINY3D_OPENGLES)` 在 GL 产出 `y * 0.5 + 0.5`，在 D3D11/Metal 产出 `0.5 - y * 0.5`。
- 四个 Sample 均使用 `#pragma target 4.0`（生成 GLSL `#version 400`，未提高原最低设备要求；其中 `27-SoftParticleApp` 由原手写 `#version 430` 降回 `#version 400`）；均在 `shaders.json` 中显式登记 `essl`（桌面专用）与 `spirv`（原无 Vulkan 路径）为 `unsupported`，`msl_macos`/`msl_ios` 为 `unverified`。

**2. Windows x64（RTX 5060）迁移前后实机对照与校验结果**

| Sample（测试场景） | 后端 | 迁移前基线 | 迁移后实测 | 结论 |
| --- | --- | --- | --- | --- |
| `25-PointLightShadowApp` | Direct3D11 | 0 ERROR；`+X mip 0 (512x512) valid=262144/262144 avg(d=0.1934, d2=0.0499, var=0.000000)`；`mip 2 (128x128) valid=16384/16384 avg(d=0.1934, d2=0.0499, var=0.000080)` | 0 ERROR；`+X mip 0 valid=262144/262144 avg(d=0.1934, d2=0.0499, var=0.000000)`；`mip 2 valid=16384/16384 avg(d=0.1934, d2=0.0499, var=0.000080)` | 通过，与基线逐位一致 |
| `25-PointLightShadowApp` | OpenGL 4 | 0 ERROR；`+X mip 0 avg(d=0.1937, d2=0.0500)`；`mip 2 avg(d=0.1937, d2=0.0500, var=0.000119)` | 0 ERROR；`+X mip 0 avg(d=0.1944, d2=0.0501)`；`mip 2 avg(d=0.1944, d2=0.0501)`，`gDistanceCube(t0,s0)` 反射正确 | 通过（采样时刻光源摆动微小差异） |
| `25-PointLightShadowApp` | Vulkan（负例） | 无内嵌源降级 | `SampleShaderSource: missing embedded shader source ... target=[spirv]` 后安全降级 | 通过，缺失目标清晰报错 |
| `29-TextureUpdateApp` | Direct3D11 | `self-check summary -> PASS=18, FAIL=0, SKIP=0`（9 条预期负向契约拒绝日志） | `self-check summary -> PASS=18, FAIL=0, SKIP=0`（9 条预期负向契约拒绝日志） | 通过 |
| `29-TextureUpdateApp` | OpenGL 4 | `self-check summary -> PASS=17, FAIL=0, SKIP=0`（8 条预期负向契约拒绝日志） | `self-check summary -> PASS=17, FAIL=0, SKIP=0`（8 条预期负向契约拒绝日志）；2D/2DArray/3D/Cube 反射 `type=1/2/3/4` 正确 | 通过 |
| `31-ReflectionProbeApp` | Direct3D11 | `G-14 self-check summary -> PASS=8, FAIL=0, SKIP=0`（6 条预期负向 blit 拒绝日志）；`live probe irrad avg RGB -> +X(101,119,138) -X(131,110,111) +Y(147,151,157) -Y(101,104,113) +Z(127,125,111) -Z(102,124,128)` | `G-14 self-check summary -> PASS=8, FAIL=0, SKIP=0`（6 条预期负向日志）；`live probe irrad avg RGB` 6 面与基线逐位一致 | 通过 |
| `31-ReflectionProbeApp` | OpenGL 4 | `G-14 self-check summary -> PASS=8, FAIL=0, SKIP=0`；`live probe irrad avg RGB` 同上 | `G-14 self-check summary -> PASS=8, FAIL=0, SKIP=0`；`live probe irrad avg RGB` 6 面与基线逐位一致；3 组纹理 `t0/t1/t2` 绑定正确 | 通过 |
| `27-SoftParticleApp`（Standard-Z / `--reversed-z` / `--simulate-no-ro-depth`） | Direct3D11 | 3 种模式均 0 ERROR，3-camera setup 正常 | 3 种模式均 0 ERROR，3-camera setup（含只读深度软粒子与硬粒子回退）正常 | 通过 |
| `27-SoftParticleApp`（Standard-Z / `--reversed-z` / `--simulate-no-ro-depth`） | OpenGL 4 | 3 种模式均 0 ERROR，3-camera setup 正常 | 3 种模式均 0 ERROR；`gSceneDepth(t0,s-1)` 与 `gSceneColor(t0,s0)` 反射及绑定正确 | 通过 |

- **构建与反射**：4 个 Sample 在 `source/vs2019-x64`（VS 2019 x64 Debug）均 0 警告 0 错误，`rpp.exe` 均 `ERROR [0]`，4 个 Sample 的手写源码残留扫描 0 命中。
- **全量离线校验**：`python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py --verify` 返回 `exit=0`（`compiled=288 | matched=42 | missing=0 | stale=0 | extra=0`）。
- **未验证目标说明**：macOS（`msl_macos`）与 iOS（`msl_ios`）因当前环境无对应实机设备标为 `unverified`（均已完成 `main0` 入口、`[[buffer]]`/`[[texture]]`/`[[sampler]]` 槽位及 `read()`/UV Y 方向人工审阅）；GLES3（`essl`）与 Vulkan（`spirv`）维持原 Sample 不支持状态，登记为 `unsupported`。

### P4：复杂渲染管线 Sample

- `33-ReversedZApp`、`32-HiZOcclusionApp`：检查 NDC 深度范围、深度方向、纹理原点、阴影比较及深度金字塔各级结果。分别验收软硬件归约和降级路径。
- `30-ClearColorMRTApp`、`28-OITApp`：将 `Header + Body` 拼接拆成公共 `.cginc` 与独立阶段入口，使用编译期变体。验证 MRT 各附件、混合、透明累积与合成、UAV 和原子操作，不能只检查最终画面。

#### P4 验收记录（2026-12-28）

**1. 发现并独立修复的底层工具链缺陷（`HLSLCross` StorageBuffer / UAV Counter HLSL 回译）**

- **问题现象**：将 `OITGlassBuild.pshader`（使用 `RWStructuredBuffer<OITNode> gNodes : register(u2);` + `gNodes.IncrementCounter()` + `globallycoherent RWTexture2D<uint> gHeads : register(u1);` + `[earlydepthstencil]`）经 `scc -t hlsl` 走 `DXC (-spirv) → SPIR-V → SPIRV-Cross (CompilerHLSL) → HLSL` 回译时，因 SPIR-V 无 D3D11 隐藏 UAV 计数器抽象，SPIRV-Cross 会把 `RWStructuredBuffer<OITNode>` 退化为 `RWByteAddressBuffer gNodes : register(u2)`，并拆出一个未绑定的 `RWByteAddressBuffer counter_var_gNodes : register(u3)`；同一问题也已波及公共 `SampleShaders_hlsl.h` 中的 `COMPUTE_LINEAR_WRITE`（此前被静默降级为 `RWByteAddressBuffer`）。在 D3D11 中 `u3` 未绑定且 `RWStructuredBuffer` 与 `RWByteAddressBuffer` 视图不匹配，会直接破坏 PPLL 链表构建与后续 P5 20-ComputeApp 的全部结构化缓冲 / 计数器反射测试。
- **底层修复**：在 [`T3DSpirvCrossDriver.h`](../../../source/Tools/HLSLCross/Source/T3DSpirvCrossDriver.h) / [`.cpp`](../../../source/Tools/HLSLCross/Source/T3DSpirvCrossDriver.cpp) 新增 `hasStorageBuffers()` 探测，在 [`T3DDxcDriver.h`](../../../source/Tools/HLSLCross/Source/T3DDxcDriver.h) / [`.cpp`](../../../source/Tools/HLSLCross/Source/T3DDxcDriver.cpp) 新增 `preprocessToHlsl()`（调用 `IDxcCompiler::Preprocess` 展开所有 `#include`/宏分支、剥离含本机路径的 `#line`、剥离 Tiny3D 自定义 `#pragma` 与 FXC 不识别的 `[[vk::...]]` 属性、保留 `[earlydepthstencil]`/`[numthreads(...)]` 并将顶层入口函数重命名为 `main`），并在 [`T3DHLSLCrossCompiler.cpp`](../../../source/Tools/HLSLCross/Source/T3DHLSLCrossCompiler.cpp) 中于通过 `DXC` 完整语义校验后，仅当 `target == kHlsl` 且 SPIR-V 含 `storage_buffers` 时改走预处理直出。
  - 影响核对：全部 23 个非 StorageBuffer 图形着色器（含 `Common`、P2、P3 及 P4 其余 Shader）产物逐字节零变更；`Common/SampleShaders_hlsl.h` 仅 `COMPUTE_LINEAR_WRITE` 修复回真实 `RWStructuredBuffer<uint>`；`OITGlassBuild.pshader` 在 D3D11 上由 `D3DReflect` 精确反射为 `gHeads (kind=6, u1)`、`gNodes (kind=3 kStructuredUAV, u2, stride=16, counter=1)`、`Tiny3DOITParams (b2)`。
  - 跨阶段寄存器对齐：D3D11 Debug Layer 捕获到 `OIT_COMMON_VS`（SPIRV-Cross 输出顺序 `TEXCOORD0..2` 在前、`SV_Position` 在后）与直出 `OIT_GLASS_BUILD_PS` 的硬件寄存器序差异；在公共 [`BarSceneCommon.cginc`](../../../assets/samples/shaders/Include/BarSceneCommon.cginc) 的 `BarPSInput` 中将 `float4 position : SV_POSITION` 置于 `TEXCOORD0..2` 之后，VS/PS 寄存器严格对齐后 D3D11 Debug Layer 降为 0 ERROR 0 WARNING。

**2. 迁移产物清单（1 个公共 `.cginc` + 32 个权威 HLSL 源、14 个专用生成头文件）**

- **公共包含文件**：新增 [`assets/samples/shaders/Include/BarSceneCommon.cginc`](../../../assets/samples/shaders/Include/BarSceneCommon.cginc)，承载 `30-ClearColorMRTApp` 与 `28-OITApp` 共用的 `Tiny3DCameraParams (b0)`、`Tiny3DLighting (b1)`、`BarPSInput`、`barShade`、`barFacing`、`barTransmittance`、`barReflection`、`barComputeGlassColor`，彻底消除原 `Header + Body` 运行时字符串拼接。
- **`33-ReversedZApp`**（9 源 / 4 头文件）：`assets/samples/shaders/ReversedZApp/ReversedZ{Scene.vshader,Shadow.vshader,Shadow.pshader,StraitSurface.pshader,BeaconEmissive.pshader,Monitor.pshader,Skybox.vshader,Skybox.pshader,FlatVerify.pshader}` → `source/Samples/33-ReversedZApp/Generated/ReversedZShaders_{hlsl,gl4,msl_osx,msl_ios}.h`（`namespace Tiny3D::ReversedZGenerated`）；重构 [`ReversedZShaders.cpp`](../../../source/Samples/33-ReversedZApp/ReversedZShaders.cpp)。全部 `#pragma target 4.0`（GLSL `#version 400`），保留 Reversed-Z / Standard-Z 远平面对齐（`Skybox.vshader` 经 `tiny3d_ProjectionParams.w` 自适应 NDC 深度与 Y 方向）。
- **`32-HiZOcclusionApp`**（9 源 / 4 头文件）：`assets/samples/shaders/HiZOcclusionApp/HiZ{Scene.vshader,Fullscreen.vshader,LinearDepth.pshader,ReduceHW.pshader,ReduceSW.pshader,HarborSurface.pshader,DroneBeacon.pshader,MonitorBoard.pshader,SurfaceFallback.pshader}` → `source/Samples/32-HiZOcclusionApp/Generated/HiZOcclusionShaders_{hlsl,gl4,msl_osx,msl_ios}.h`（`namespace Tiny3D::HiZOcclusionGenerated`）；规范 [`HiZOcclusionShaders.h`](../../../source/Samples/32-HiZOcclusionApp/HiZOcclusionShaders.h) 统一 `#include <Tiny3D.h>` 并重构 [`HiZOcclusionShaders.cpp`](../../../source/Samples/32-HiZOcclusionApp/HiZOcclusionShaders.cpp)。离屏纹理 Y 方向通过 `#if defined(TINY3D_OPENGL) || defined(TINY3D_OPENGLES)` 统一表达；GL4 反射 `gSrcDepth(t0,s0)`、`gHiZMax(t0,s0)/(t1,s1)`、`gHiZMin(t1,s1)/(t2,s2)`、`gBoardTex(t0,s0)` 与 MSL 槽位全部核对通过。在 [`HiZOcclusionApp.h`](../../../source/Samples/32-HiZOcclusionApp/HiZOcclusionApp.h) / [`.cpp`](../../../source/Samples/32-HiZOcclusionApp/HiZOcclusionApp.cpp) 增加不影响默认行为的 `--force-sw-reduce` 与 `--force-fallback` CLI 开关以覆盖软归约与降级路径实机验收。
- **`30-ClearColorMRTApp`**（8 源含 1 编译期双变体 / 4 头文件）：`assets/samples/shaders/ClearColorMRTApp/ClearMRT{Common.vshader,Fullscreen.vshader,Opaque.pshader,WboitAccum.pshader,WboitResolve.pshader,StainedWindow.pshader,CaseGlass.pshader,Present.pshader}` → `source/Samples/30-ClearColorMRTApp/Generated/ClearColorMRTShaders_{hlsl,gl4,msl_osx,msl_ios}.h`（`namespace Tiny3D::ClearColorMRTGenerated`）；重构 [`ClearColorMRTShaders.cpp`](../../../source/Samples/30-ClearColorMRTApp/ClearColorMRTShaders.cpp)。
  - `ClearMRTStainedWindow.pshader` 采用清单 `variants` 编译期变体（`dual` 定义 `BAR_DUAL_SOURCE=1`，使用 `[[vk::location(0), vk::index(0/1)]]` 生成 HLSL `SV_Target0/1`、GLSL `layout(location = 0, index = 0/1)`、MSL `[[color(0), index(0/1)]]`；`fallback` 输出单目标乘法透射）。
  - `ClearMRTWboitResolve.pshader` 无采样器 `.Load(...)` 在 GL4 生成 `T3D_Combined_t0sxl11gWboitAccum` / `T3D_Combined_t1sxl12gWboitReveal` + `texelFetch`，在 MSL 生成 `.read(...)` + `discard_fragment()`。全部采用 `#pragma target 4.0`（GLSL `#version 400`，低于原手写 `#version 430`）。增加 `--no-dual-source` CLI 开关覆盖 Fallback 变体实机验收。
- **`28-OITApp`**（6 源含 1 编译期双变体 / 2 头文件）：`assets/samples/shaders/OITApp/OIT{Common.vshader,Opaque.pshader,StainedWindow.pshader,CaseGlass.pshader,GlassForward.pshader,GlassBuild.pshader}` → `source/Samples/28-OITApp/Generated/OITShaders_{hlsl,gl4}.h`（`namespace Tiny3D::OITGenerated`）；重构 [`OITShaders.cpp`](../../../source/Samples/28-OITApp/OITShaders.cpp) 并移除顶部零散 `Core/Include/` 子头文件。
  - `OITGlassBuild.pshader` 使用 `#pragma target 5.0` 并配置 `targetOverrides: { "glsl": { "version": "430" } }` 维持原 OpenGL 4.3 最低要求；GL4 生成 `layout(early_fragment_tests) in;`、`layout(binding = 1, r32ui) uniform coherent uimage2D gHeads;`、`T3D_Buffer_rwsbl6gNodes`（`binding=2, stride=16`）与 `T3D_Buffer_cntl6gNodes`（SSBO 计数器，由 `GL4Context::setupStorageBlockBindings` 自动关联到 `gNodes` 的 `GLCounterBuffer`），无需手写 `atomic_uint`；增加 `--no-dual-source` CLI 开关覆盖 Fallback 变体。

**3. Windows x64（RTX 5060）迁移前后实机对照与校验结果**

| Sample（测试场景） | 后端 | 迁移前基线 | 迁移后实测 | 结论 |
| --- | --- | --- | --- | --- |
| `33-ReversedZApp` | Direct3D11 | 0 ERROR；`SUMMARY PASS=9, FAIL=0, SKIP=0`（C07 `ReversedZ(green=576, redBleed=0) vs StandardZ-D24(green=0, redBleed=576)`；C08 Skybox `576/576, 4/4`；C09 Shadow 共存） | 0 ERROR；`SUMMARY PASS=9, FAIL=0, SKIP=0`（C01~C09 与基线逐位一致） | 通过 |
| `33-ReversedZApp` | OpenGL 4 | 0 ERROR；`SUMMARY PASS=9, FAIL=0, SKIP=0`（C01~C09 同上） | 0 ERROR；`SUMMARY PASS=9, FAIL=0, SKIP=0`（C01~C09 与基线逐位一致） | 通过 |
| `33-ReversedZApp` | Vulkan（负例） | 无内嵌源降级 | `SampleShaderSource: missing embedded shader source ... target=[spirv]` 安全降级 | 通过 |
| `32-HiZOcclusionApp`（默认 HW / `--force-sw-reduce` / `--force-fallback`） | Direct3D11 | `reduction=HW_MINMAX`，`G-19 self-check summary => PASS=11, FAIL=0, SKIP=11`（含既有帧外 `map()` 读回限制与负向契约日志） | 三种模式（`HW_MINMAX`、`SW_4TAP`、`SurfaceFallback`）均 0 非预期 ERROR，`PASS=11, FAIL=0, SKIP=11` 与基线一致 | 通过 |
| `32-HiZOcclusionApp`（默认 HW / `--force-sw-reduce` / `--force-fallback`） | OpenGL 4 | `reduction=HW_MINMAX`，`G-19 self-check summary => PASS=11, FAIL=0, SKIP=11` | 三种模式均 0 非预期 ERROR，`PASS=11, FAIL=0, SKIP=11`；GL4 反射 `gSrcDepth`/`gHiZMax`/`gHiZMin`/`gBoardTex` 槽位全部正确 | 通过 |
| `32-HiZOcclusionApp` | Vulkan（负例） | 无内嵌源降级 | `SampleShaderSource: missing embedded shader source ... target=[spirv]` 安全降级 | 通过 |
| `30-ClearColorMRTApp`（`--clear-mode=1` Dual / `--no-dual-source --clear-mode=4` Fallback） | Direct3D11 | `G-16 ClearColor Core self-check summary -> PASS=23, FAIL=0, SKIP=0`（5 条预期负向越界拒绝日志） | Dual 与 Fallback 两种变体均 0 非预期 ERROR，`PASS=23, FAIL=0, SKIP=0` | 通过 |
| `30-ClearColorMRTApp`（`--clear-mode=1` Dual / `--no-dual-source --clear-mode=4` Fallback） | OpenGL 4 | `G-16 ClearColor Core self-check summary -> PASS=23, FAIL=0, SKIP=0`（5 条预期负向日志） | Dual 与 Fallback 两种变体均 0 非预期 ERROR，`PASS=23, FAIL=0, SKIP=0`；`gWboitAccum(t0,s-1)`/`gWboitReveal(t1,s-1)`/`gSceneColor(t0,s0)` 反射正确 | 通过 |
| `30-ClearColorMRTApp` | Vulkan（负例） | 无内嵌源降级 | `SampleShaderSource: missing embedded shader source ... target=[spirv]` 安全降级（Core G-16 自检仍运行） | 通过 |
| `28-OITApp`（`--mode=oit` / `--mode=sorted --no-dual-source` / `--mode=oit --dynamic-batch`） | Direct3D11 | 默认与 `--mode=sorted` 均 0 ERROR，`dualSource=yes, psUAV=yes` | 三种模式全部 0 ERROR（PPLL 与 DynamicBatch 0 WARNING）；D3D11 Debug Layer 零报错；反射 `gHeads(kind=6,u1)`、`gNodes(kind=3,u2,stride=16,counter=1)`、`Tiny3DOITParams(b2)` 完整一致 | 通过 |
| `28-OITApp`（`--mode=oit` / `--mode=sorted --no-dual-source` / `--mode=oit --dynamic-batch`） | OpenGL 4 | 默认与 `--mode=sorted` 均 0 ERROR，`dualSource=yes, psUAV=yes` | 三种模式全部 0 ERROR（PPLL 与 DynamicBatch 0 WARNING）；反射 `gHeads(kind=6,binding=1)`、`T3D_Buffer_rwsbl6gNodes -> gNodes(kind=3,binding=2,stride=16,counter=1)` 与 `Tiny3DOITParams` 完整一致 | 通过 |
| `28-OITApp` | Vulkan（负例） | 不支持并退出 | `SampleShaderSource: missing embedded shader source ... target=[spirv]` 后报错退出 | 通过 |

- **构建与反射**：`HLSLCross` 及 4 个 Sample 在 `source/vs2019-x64`（VS 2019 x64 Debug）均 0 警告 0 错误，`rpp.exe` 均 `ERROR [0]`；4 个 Sample 手写源码、运行时字符串拼接与零散 `Core/Include/` 头文件扫描 0 命中。
- **全量离线校验**：`python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py --verify` 返回 `exit=0`（`compiled=410 | matched=56 | missing=0 | stale=0 | extra=0`）。
- **未验证目标说明**：`33-ReversedZApp`、`32-HiZOcclusionApp`、`30-ClearColorMRTApp` 的 macOS（`msl_macos`）与 iOS（`msl_ios`）因当前环境无对应实机设备登记为 `unverified`（均已完成 `main0` 入口、`[[buffer]]`/`[[texture]]`/`[[sampler]]`、Dual-Source `[[color(0), index(0/1)]]` 与 RT Y 方向人工审阅）；GLES3（`essl`）、Vulkan（`spirv`）以及 `28-OITApp` 的 Metal 目标维持原 Sample 不支持状态，登记为 `unsupported`。

### P5：计算、粒子与 RHI 测试

#### P5.1 `20-ComputeApp`

- [x] 逐项建立 44 个获取函数与调用用例、阶段、源文件、后端、绑定及预期结果的对应关系。先对比已有 13 个源文件与实际内联逻辑，再决定复用或补齐。
- [x] 第一批：LinearWrite、Saxpy、RawTyped、ReducePass0/1、TextureWrite、ReflectProbe、MakeArgs、FilterCount。核对公共 `COMPUTE_LINEAR_WRITE*` 的占位和未引用状态，迁移后清理重复定义。
- [x] 第二批：粒子更新、裁剪、GPU / CPU 绘制及粒子 PS。检查间接绘制和 CPU 回退。
- [x] 第三批：其余 CS / VS / PS / GS，覆盖常量槽位、组合采样器、纹理数组、计数器、MRT、MSAA、UAV 和动态常量缓冲等测试。
- [x] 核对 [`ComputeCases.cpp`](../../../source/Samples/20-ComputeApp/ComputeCases.cpp) 和 [`ParticleSystem.cpp`](../../../source/Samples/20-ComputeApp/ParticleSystem.cpp) 的 `uavSlot()`。旧路径在 GL 上按 SRV 数量偏移 UAV，而 K31 等用例按 HLSL 原始寄存器编号绑定。逐项核实反射与绑定，不能统一加偏移或统一去掉偏移。
- [x] 删除 `kDummyVK` 的假数据。没有真实 SPIR-V 或缺少运行能力时显式报告不支持。

**测试特例**：K26～K28、K30～K32 等用例有意验证 `scc` 的命名、寄存器、计数器或语义。能够从源文件复现的必须改为生成；必须保留特定后端输入的，单独存放测试数据并登记用例、理由和预期结果。不得为了通过迁移而放宽断言或扩大跳过范围。

**通过条件**：按后端逐项比较 PASS / FAIL / SKIP 和跳过原因，不只比较总数；粒子显示与回退路径单独验收。

##### P5.1 验收记录（2026-12-29）

**1. 发现并独立修复的底层工具链缺陷（`HLSLCross`）**

- **Geometry / Hull / Domain 阶段的 HLSL 输出保留**（[`T3DHLSLCrossCompiler.cpp`](../../../source/Tools/HLSLCross/Source/T3DHLSLCrossCompiler.cpp)）：`SPIRV-Cross (CompilerHLSL)` 不支持从 SPIR-V 回译 `Geometry` / `Hull` / `Domain` 阶段（K28 `ComputePointExpandFullscreen.gshader` 触发 `Unsupported execution model for HLSL`）。修复为：当 `target == kHlsl` 且为 `kGeometry` / `kHull` / `kDomain`（与 P4 的 `hasStorageBuffers` 共用逻辑）时，先完成 `DXC (-spirv)` 完整语义校验，再走 `DxcDriver::preprocessToHlsl()` 直出展开后 HLSL。
- **ESSL 310 多 SSBO 静态 binding 冲突重排**（[`T3DSpirvCrossDriver.cpp`](../../../source/Tools/HLSLCross/Source/T3DSpirvCrossDriver.cpp) `remapEsslStorageBufferBindings()`）：OpenGL ES 3.1/3.2 缺乏桌面 GL4 的 `glShaderStorageBlockBinding`，且 SPIRV-Cross 在 ESSL 下默认把 HLSL `t0` 和 `u0` 都映射到 `layout(binding = 0, std430)` 造成多 SSBO 绑定点碰撞（如 `ComputeSaxpy`、`ComputeRawTyped`、`ComputeReflectProbe`、`ComputeFilterCount`、`ComputeParticleCull`）。新增 `remapEsslStorageBufferBindings()` 仅对 `HLSLTarget::kEssl` 在 SRV/UAV SSBO 共存时，将 UAV SSBO 的 `binding` 按 `srvCount + origBinding` 偏移（并处理 counter buffer 避让），与 `T3DGLES3Context` 直接 `glBindBufferBase(..., slot, ssbo)` 及客户端 `uavSlot()` 严格对齐；对 GL4 / HLSL / MSL / SPIR-V 产物零变更。
- **`SV_InstanceID` 跨后端语义对齐与 `glslang` 解析兼容**（[`T3DSpirvCrossDriver.cpp`](../../../source/Tools/HLSLCross/Source/T3DSpirvCrossDriver.cpp)）：将 `opts.vertex.support_nonzero_base_instance` 设为 `false`。HLSL `SV_InstanceID` 与 OpenGL / GLES `gl_InstanceID` 均从 `0` 起算、不含 `baseInstance`；关闭后不再生成 `GL_ARB_shader_draw_parameters` / `gl_BaseInstanceARB`（修复 `ParticleDraw.vshader` 在 `T3DGL4ContextBase` 的 `glslang` `#version 430` 反射解析报错 `'gl_BaseInstanceARB' : undeclared identifier`），也避免了 ESSL 310 生成多余的 `uniform int SPIRV_Cross_BaseInstance;`。

**2. 迁移产物清单（41 个权威 HLSL 源 / 44 个逻辑 Shader、3 个专用生成头文件、1 个登记测试特例头文件）**

- **复用已有 13 个候选源文件**（[`assets/samples/shaders/`](../../../assets/samples/shaders/)）：
  - 原样复用 8 个：`ComputeLinearWrite.cshader`、`ComputeSaxpy.cshader`、`ComputeReducePass0.cshader`、`ComputeReducePass1.cshader`、`ComputeFilterCount.cshader`、`ComputeParticleUpdate.cshader`、`ComputeParticleCull.cshader`、`ParticleDraw.pshader`。
  - 对齐微调 5 个：`ComputeRawTyped.cshader` 与 `ComputeTextureWrite.cshader`（为 `RWBuffer`/`RWTexture2D` 补充 `[[vk::image_format("rgba8")]]`）、`ComputeReflectProbe.cshader`（增加 `if (id.x == 0 && id.y == 0)` 避免 FXC `X3694` 错误并标注 `rgba8`）、`ComputeMakeArgs.cshader`（修正为 `RWByteAddressBuffer gArgs` + `.Store` 匹配 K7 原始字节间接参数）、`ParticleDraw.vshader`（将 `COLOR0` 置于 `SV_POSITION` 前，与 `ParticleDraw.pshader` D3D11 跨阶段寄存器对齐）。
- **新增 28 个权威 HLSL 源文件**（[`assets/samples/shaders/ComputeApp/`](../../../assets/samples/shaders/ComputeApp/)）：
  - 含 `ComputeSolidColor.pshader`（通过清单 `variants` 生成 `green` / `white` / `red` / `blue` 4 个编译期宏变体）、`ComputePointExpandFullscreen.gshader`（首个 `.gshader` 纳入 `SampleShaderEmbedder` 离线跨编译）、`ComputeVertexBufferRead.cshader`、`ComputeStructuredRead.cshader`、`ParticleDrawCpu.vshader`、`ComputeFullscreen.vshader`、`ComputeSampleOutside.pshader`、`ComputeSampleCenter.pshader`、`ComputeSampleTexture.vshader`、`ComputeCombineStageTextures.pshader`、`ComputeMsaaTextureInfo.pshader`、`ComputeMsaaArrayTextureInfo.pshader`、`ComputeCBSlots.cshader`、`ComputeCBSlotColor.pshader`、`ComputeTwoSamplers.pshader`、`ComputeInlineSampler.pshader`、`ComputeRegisterOrder.pshader`、`ComputeTextureArray.pshader`、`ComputeBufferKinds.cshader`、`ComputeBufferCounters.cshader`、`ComputeSemanticPositionColor.vshader`、`ComputeSemanticPositionOnly.vshader`、`ComputeVertexColor.pshader`、`ComputeMrtCBColors.pshader`、`ComputeCombineHighSlotSRV.pshader`、`ComputePsUavWrite.pshader`、`ComputeCsUavWriteTex.cshader`、`ComputeVertexColorTwoCB.pshader`。
- **生成文件与公共清理**：
  - 生成 `source/Samples/20-ComputeApp/Generated/ComputeShaders_{hlsl,gl4,gles3}.h`（`namespace Tiny3D::ComputeGenerated`，`linkage: internal`，包含 44 个 HLSL、43 个 GL4 GLSL、21 个 GLES3 ESSL）。
  - 从 `shaders.json` 的 `Common` 组移除未引用的重复定义 `compute_linear_write`，同步清理 `source/Samples/Common/SampleShaders_{hlsl,gl4,gles3,vk}.h` 中的 `COMPUTE_LINEAR_WRITE*`。
  - 重构 [`ComputeKernel.h`](../../../source/Samples/20-ComputeApp/ComputeKernel.h) / [`.cpp`](../../../source/Samples/20-ComputeApp/ComputeKernel.cpp) 与 [`ComputeShaderSources.cpp`](../../../source/Samples/20-ComputeApp/ComputeShaderSources.cpp)：统一使用 `SampleShaderSourceSet` / `selectSampleShaderSource` / `createSampleShaderVariant`，删除全部手写多后端源码和 `kDummyVK`；在 [`Tiny3D.h`](../../../source/Core/Include/Tiny3D.h) 补齐 `<Material/T3DShaderVariantInstance.h>` 并清理 `ComputeCases.cpp` 顶部零散的 `Core/Include/` include。
- **已登记的测试特例（1 项）**：
  - **K25（`CaseTwoSamplersOneTexture`）GLSL 输入**（[`ComputeLegacyTestShaders.h`](../../../source/Samples/20-ComputeApp/ComputeLegacyTestShaders.h)，已在 `shaders.json` 的 `exceptions.glsl` 登记）：K25 的 GL 侧专门验证旧版不带 `t#s#` 寄存器号的 `SPIRV_Cross_Combined<tex><samp>` 命名在 `GL4ContextBase::parseCombinedSamplerName` 中的向后兼容路径（`scc` 现产出新版 `T3D_Combined_t#s#l...`）；其 D3D11 HLSL 侧仍由 `ComputeTwoSamplers.pshader` 经 `scc` 生成，仅 GL4 输入保留独立测试数据文件。K26～K28、K30～K32 已全部由权威 HLSL 经 `scc` 生成并通过全部断言。

**3. `uavSlot()`、反射与矩阵布局核对结果**

- **`uavSlot(srvCount, uRegister)`**（[`ComputeCases.cpp`](../../../source/Samples/20-ComputeApp/ComputeCases.cpp)、[`ParticleSystem.cpp`](../../../source/Samples/20-ComputeApp/ParticleSystem.cpp)）：GL4 下所有 `scc` 生成的 SSBO 均带 `T3D_Buffer_*` 命名，`GL4Context::setupStorageBlockBindings` 自动动态重排 GL binding 并按 HLSL 原始 `t#` / `u#` 查槽（同时自动关联 `T3D_Buffer_cnt*` 到 `GLCounterBuffer`），因此 **D3D11 与 GL4 均直接传 `uRegister`**；仅 **GLES3**（无 `glShaderStorageBlockBinding`）按 `srvCount + uRegister` 偏移，与 `remapEsslStorageBufferBindings()` 一一对应。
- **K6（`CaseReflect`）反射统一**：移除旧手写 GLSL 妥协分支 `if (isGLFamily())`，D3D11 与 GL4 走同一严格路径校验 5 个资源名称、种类（区分 `kStructured*` 与 `kByteAddress*`）和原始 HLSL 绑定号（`0, 1, 0, 1, 2`），两端全部 PASS。
- **粒子系统 VS 反射与矩阵打包**（[`ParticleSystem.cpp`](../../../source/Samples/20-ComputeApp/ParticleSystem.cpp)）：`ParticleSystem::compileGraphics()` 改为复用 `ComputeKernel::compileGraphics()` 补齐 `variant->reflect()`（保证 GL4 `setupStorageBlockBindings` 准确识别 `gParticles`/`gVisible` 归属 VS 阶段）；移除 `ParticleSystem::packMatrix()` 中的 `isGLFamily() ? m.transpose() : m`，与 `scc` 为 `row_major float4x4` 生成的行向量右乘 GLSL 布局一致。

**4. Windows x64（RTX 5060）迁移前后实机对照与校验结果**

| 后端 | 迁移前基线（42 用例 + 可视轨） | 迁移后实测（42 用例 + 可视轨） | 逐项差异与结论 |
| --- | --- | --- | --- |
| Direct3D11 | `42 passed, 0 failed, 0 skipped`（K1～K9, K11～K43 全 PASS）；`[particles] ready=1 cpuFallback=0 cullReady=1 count=65536` | `42 passed, 0 failed, 0 skipped`（K1～K9, K11～K43 全 PASS）；`[particles] ready=1 cpuFallback=0 cullReady=1 count=65536`；D3D11 Debug Layer 0 Shader/Linkage 错误或警告 | 逐项完全一致，通过 |
| OpenGL 4 | `42 passed, 0 failed, 0 skipped`（K1～K9, K11～K43 全 PASS，其中 K6 走 GL 宽松分支）；`[particles] ready=1 cpuFallback=0 cullReady=1 count=65536` | `42 passed, 0 failed, 0 skipped`（K1～K9, K11～K43 全 PASS，K6 升级为与 D3D11 相同严格反射校验）；`[particles] ready=1 cpuFallback=0 cullReady=1 count=65536`；0 `glslang` 错误，0 `setupStorageBlockBindings` 警告 | 逐项完全一致且 K6 校验更严格，通过 |
| Vulkan | `0 passed, 0 failed, 42 skipped`（全因 `backend not in case's backendMask`）；因 `kDummyVK` 触发 4 条 `Failed to parse SPIR-V bytecode ! Error code : 9` | `0 passed, 0 failed, 42 skipped`（逐项跳过原因完全一致）；`Failed to parse SPIR-V bytecode` 降为 0，改为 `SampleShaderSource` 明确记录缺失 `target=[spirv]` 后安全退出 | 消除假字节码错误，跳过原因逐项一致，通过 |

- **粒子可视轨三条路径单独验收（Windows x64 Direct3D11 & OpenGL 4）**：
  - **默认 GPU 积分 + Vertex Pulling（65536 粒子）**：D3D11（~2768 Avg FPS）与 OpenGL 4（~2325 Avg FPS）实机截图对比，粒子分布、颜色与相机投影一致，无矩阵转置错位或塌陷。
  - **GPU Cull + Indirect（按键 `V`）**：D3D11 与 OpenGL 4 均记录 `[ComputeApp] GPU cull+indirect -> ON` 及连续 `[K10] visible=65428..65536 / 65536 (clipScale=0.6)` 计数回读，画面绘制正常，无 RHI 报错。
  - **CPU 回退路径（按键 `C`）**：D3D11 与 OpenGL 4 均记录 `[ComputeApp] particle mode -> CPU`，动态 VB 上传与 `ParticleDrawCpuVS` 绘制正常（D3D11 ~650 FPS），退出码均为 `0`。
- **静态与全量校验**：
  - `glslangValidator.exe`（Vulkan SDK 1.4.341.1）对 `ComputeShaders_gl4.h`（43 个 GLSL 430）与 `ComputeShaders_gles3.h`（21 个 ESSL 310）全部 64 个产物静态编译校验：`total=64, failed=0`（无语法或静态 binding 冲突）。
  - `python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py --verify` 返回 `exit=0`（`compiled=514 | matched=59 | missing=0 | stale=0 | extra=0`）。
  - `HLSLCross` 与 `20-ComputeApp` 在 `source/vs2019-x64`（VS 2019 x64 Debug）均 0 警告 0 错误；源码残留扫描确认无未登记手写多后端源码、无 `kDummyVK`、无零散 `Core/Include/` include、`Common/SampleShaders_*.h` 中无 `COMPUTE_LINEAR_WRITE` 残留。
- **未验证目标说明**：Android（`essl` 310）因当前环境无 Android 真机设备登记为 `unverified`（已完成 21 个 ESSL 310 产物的 `glslangValidator` 静态编译与 binding 排布审阅）；Vulkan（`spirv`）与 Metal（`msl_macos` / `msl_ios`）维持原 `20-ComputeApp` 不支持状态，登记为 `unsupported`。

#### P5.2 `23-HDRApp` Compute Bloom

- [x] 以 `HDRBloomDownsample.cshader`、`HDRBloomUpsample.cshader` 为候选权威源，核对线程组、边界条件和逐 Mip 读写。
- [x] 核对现有 `%FORMAT%` 替换涉及的 `rgba16f`、`rgba32f`、`r11f_g11f_b10f`、`rgba8`。优先生成按格式区分的变体，运行时仅选择。若 `scc` 无法正确表达格式，先登记工具链缺口。
- [x] 保留现有 Core 调度和 Pixel Shader 降级路径。使用至少两级 Bloom，核对 `downsample / upsample run as compute` 日志、实际派发、子资源绑定和结果；另测能力不足时的像素路径。

**通过条件**：原有 D3D11 和 GL4 计算路径分别通过，像素路径回退不代替计算验收。参见 [23-HDRApp 回归引擎接口整改方案](HDRApp-Core-Migration-todo.md)。

##### P5.2 验收记录（2026-12-29）

**1. 权威源与 4 种格式变体核对结论（解决 P0 留存的 `r11f_g11f_b10f` 疑问）**

- **DXC `[[vk::image_format(...)]]` 拼写核对**：P0 阶段使用 `[[vk::image_format("r11f_g11f_b10f")]]` 触发 DXC `-Wignored-attributes` 告警并退化为无格式限定符 `image2D`。经实测验证，DXC 接受的属性参数拼写为 **`[[vk::image_format("r11g11b10f")]]`**（零警告、编码为 SPIR-V `spv::ImageFormatR11fG11fB10f`），SPIRV-Cross 随后可无损生成 GLSL `layout(binding = 0, r11f_g11f_b10f) uniform writeonly image2D _Output;` 与 HLSL `RWTexture2D<float3> _Output : register(u0);`。无需修改底层工具链，`scc` 已完整支持全部 4 种 UAV 像素格式。
- **权威源文件**：复用 [`assets/samples/shaders/HDRBloomDownsample.cshader`](../../../assets/samples/shaders/HDRBloomDownsample.cshader) 与 [`assets/samples/shaders/HDRBloomUpsample.cshader`](../../../assets/samples/shaders/HDRBloomUpsample.cshader)，核对线程组 `[numthreads(8, 8, 1)]`、越界保护（`_Output.GetDimensions(w, h)`）、逐 Mip 2x2 Box 降采样与 4-tap 双线性 Tent 升采样与原内联 HLSL/GLSL 逐项等价；通过 `HDR_BLOOM_FMT_{RGBA16F,RGBA32F,R11G11B10F,RGBA8}` 编译期宏切换 `[[vk::image_format("...")]]`（未定义宏时默认 `rgba16f`）。
- **生成产物与运行时改造**：
  - 在 [`shaders.json`](../../../source/Tools/SampleShaderEmbedder/shaders.json) 新增 `23-HDRApp` 输出组（`namespace Tiny3D::HDRBloomComputeGenerated`，`linkage: internal`），登记 `hdr_bloom_downsample_cs` 与 `hdr_bloom_upsample_cs` 各 4 个格式变体、目标 `["hlsl", "glsl"]`（`glsl` 指定 `version: "430"` 维持 OpenGL 4.3 最低要求），共 16 项编译任务生成 `source/Samples/23-HDRApp/Generated/HDRBloomComputeShaders_{hlsl,gl4}.h`。
  - 重构 [`HDRBloomComputeSources.cpp`](../../../source/Samples/23-HDRApp/HDRBloomComputeSources.cpp)：彻底删除手写 HLSL/GLSL 字符串及运行时 `%FORMAT%` 替换逻辑，改为按 `(HDRBloomKernel, PixelFormat)` 选择对应编译期 `SampleShaderSourceSet` 并经 `createSampleShaderVariant()` 创建未编译 `ShaderVariant`（不支持的格式明确记录警告并返回 `nullptr`，未知后端绝不回退 HLSL），保持 Core `Pass -> Technique -> Shader` 组装与 `T3D_GRAPHICS.dispatchCompute` 调度及像素路径回退不变。
  - 在 [`HDRApp.h`](../../../source/Samples/23-HDRApp/HDRApp.h) / [`.cpp`](../../../source/Samples/23-HDRApp/HDRApp.cpp) 与 [`HDRBloomTonemapBehaviour.h`](../../../source/Samples/23-HDRApp/HDRBloomTonemapBehaviour.h) / [`.cpp`](../../../source/Samples/23-HDRApp/HDRBloomTonemapBehaviour.cpp) 补充不影响默认行为的 `--no-compute-bloom`、`--bloom-format=<rgba16f|rgba32f|r11g11b10f|rgba8>`、`--frames=<N>` 测试开关与退出统计日志，覆盖全部 4 种格式变体与像素降级路径实机验收。

**2. 静态编译与全量离线校验**

- `glslangValidator.exe`（Vulkan SDK 1.4.341.1）对 `HDRBloomComputeShaders_gl4.h` 全部 8 个 GLSL 430 变体静态校验：`total=8, failed=0`。
- `d3dcompiler_47.dll`（`D3DCompile`, `cs_5_0`, 入口 `main`）对 `HDRBloomComputeShaders_hlsl.h` 全部 8 个 HLSL 变体静态校验：`total=8, failed=0`（覆盖 `RWTexture2D<float4>`、`RWTexture2D<float3>`、`RWTexture2D<unorm float4>`）。
- 重复生成幂等性：`python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py --sample HDRApp` 二次运行 `compiled=0 | cached=16 | updated=0 | unchanged=2`。
- 全量离线校验：`python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py --verify` 返回 `exit=0`（`compiled=530 | matched=61 | missing=0 | stale=0 | extra=0`）。
- 构建与反射：`23-HDRApp` 在 `source/vs2019-x64`（VS 2019 x64 Debug）0 警告 0 错误，`rpp.exe` `ERROR [0]`；源码残留扫描确认无手写多后端计算源码、无 `%FORMAT%`、无零散 `Core/Include/` include。

**3. Windows x64（RTX 5060）迁移前后实机对照与校验结果**

| 测试场景（`23-HDRApp --frames=10 ...`） | 后端 | 迁移前基线 / 迁移后实测 | 反射、派发与结论 |
| --- | --- | --- | --- |
| 默认 Compute Bloom（`rgba16f`, 6 mips） | Direct3D11 | 迁移前 `0 ERROR, 0 WARNING` → 迁移后 `rc=0, 0 ERROR, 0 WARNING` | `HDRBloomTonemap : 6 bloom mips in E_PF_R16G16B16A16_FLOAT ... downsample / upsample run as compute.`；`computeFrames=11, computeDispatches=110`（10 dispatches/帧）；`_MainTex(t0)`/`_BloomTex(t1)`/`_Output(kind=6, u0)` 一致，通过 |
| `--bloom-format=rgba32f`（6 mips） | Direct3D11 | `rc=0, 0 ERROR, 0 WARNING` | `6 bloom mips in E_PF_R32G32B32A32_FLOAT ... run as compute`；`computeFrames=11, computeDispatches=110`，通过 |
| `--bloom-format=r11g11b10f`（6 mips） | Direct3D11 | `rc=0, 0 ERROR, 0 WARNING` | `6 bloom mips in E_PF_R11G11B10_FLOAT ... run as compute`（`RWTexture2D<float3>`）；`computeFrames=11, computeDispatches=110`，通过 |
| `--bloom-format=rgba8`（6 mips） | Direct3D11 | `rc=0, 0 ERROR, 0 WARNING` | `6 bloom mips in E_PF_R8G8B8A8 ... run as compute`（`RWTexture2D<unorm float4>`）；`computeFrames=11, computeDispatches=110`，通过 |
| `--no-compute-bloom`（Pixel 降级路径） | Direct3D11 | `rc=0, 0 ERROR, 0 WARNING` | `6 bloom levels in E_PF_R16G16B16A16_FLOAT`；`computeFrames=0, computeDispatches=0, pixelFallbackFrames=11`，通过 |
| 默认 Compute Bloom（`rgba16f`, 6 mips） | OpenGL 4 | 迁移前 `0 ERROR` → 迁移后 `rc=0, 0 ERROR`（仅含 P0 已记录的 8 条既有 NVIDIA GL shadow sampler 状态告警 `id=131222`） | `6 bloom mips in E_PF_R16G16B16A16_FLOAT ... run as compute`；`computeFrames=11, computeDispatches=110`；GL4 反射 `T3D_Combined_t0sxl8_MainTex(t0)`、`T3D_Combined_t1sxl9_BloomTex(t1)`、`_Output(kind=6, binding=0)` 及 `stage 5 texUnit=160/161` 一致，通过 |
| `--bloom-format=rgba32f`（6 mips） | OpenGL 4 | `rc=0, 0 ERROR`（同上既有 shadow 告警） | `6 bloom mips in E_PF_R32G32B32A32_FLOAT ... run as compute`；`computeFrames=11, computeDispatches=110`，通过 |
| `--bloom-format=r11g11b10f`（6 mips） | OpenGL 4 | `rc=0, 0 ERROR`（同上既有 shadow 告警） | `6 bloom mips in E_PF_R11G11B10_FLOAT ... run as compute`（`layout(binding = 0, r11f_g11f_b10f)`）；`computeFrames=11, computeDispatches=110`，通过 |
| `--bloom-format=rgba8`（6 mips） | OpenGL 4 | `rc=0, 0 ERROR, 0 WARNING` | `6 bloom mips in E_PF_R8G8B8A8 ... run as compute`（`layout(binding = 0, rgba8)`）；`computeFrames=11, computeDispatches=110`，通过 |
| `--no-compute-bloom`（Pixel 降级路径） | OpenGL 4 | `rc=0, 0 ERROR, 0 WARNING` | `6 bloom levels in E_PF_R16G16B16A16_FLOAT`；`computeFrames=0, computeDispatches=0, pixelFallbackFrames=11`，通过 |

- **未支持目标与备注**：GLES3（`essl`，`23-HDRApp` 为桌面专用）、Vulkan（`spirv`，`createComputeShader` 未实现 `compute=0`）与 Metal（`msl_macos`/`msl_ios`，Metal Compute UAV 反射未实现）均在 `shaders.json` 中显式登记为 `unsupported`。另记录迁移前基线与迁移后一致的既有现象：Vulkan 下 `23-HDRApp` 在编译 `HDR-Emissive-Shader` 图形管线阶段发生既有访问冲突（`0xC0000005`，尚未进入 Bloom 阶段），随 P6 `23-HDRApp` 图形路径一并核查。

### P6：公共 Shader 与 Metal 收尾

- [x] 将现有公共 VS / PS 及 PostProcessing、HDR 图形、SRGB 的所有常量纳入清单，核对 23 个 MSL 常量，分别验证 macOS 和 iOS 选择路径。
- [x] 回归 `05-GeometryApp`、`07-SceneApp`、`06-TextureApp`、`08-DirectionalLightApp`、`09-PointLightApp`、`10-SpotLightApp`、`11-LightApp`、`12-ShadowApp`、`22-DynamicBatchApp`、`15-BehaviourApp`、`18-InputApp`、`19-PostProcessingApp`、`13-SkeletalAnimationApp`、`16-SkyboxApp`、`24-SRGBApp` 和 `23-HDRApp` 图形路径。
- [x] 逐步移除重复的 Renderer 选择、无引用常量及旧映射。先确认所有调用方已迁移，再移除旧头文件或调整 CMake 平台过滤。
- [x] 更新工具使用说明与新增 Sample 的检查流程，接入全量 `--verify`。

#### P6 验收记录（2026-12-29）

**1. 23 个公共逻辑 Shader 清单核对、Metal MSL 反射对拍与旧头文件移除**

- **全量引用核对**：确认 `shaders.json` 的 `Common` 组包含全部 23 个公共逻辑 Shader（`SAMPLE_VERTEX_SHADER`、`SAMPLE_PIXEL_SHADER`、`SAMPLE_LIT_VERTEX_SHADER`、`SAMPLE_LIT_PIXEL_SHADER`、`SHADOW_VERTEX_SHADER`、`FORWARD_VERTEX_SHADER`、`FORWARD_PIXEL_SHADER`、`SKIN_SHADOW_VERTEX_SHADER`、`SKIN_FORWARD_VERTEX_SHADER`、`GPU_SKIN_SHADOW_VERTEX_SHADER`、`GPU_SKIN_FORWARD_VERTEX_SHADER`、`POST_PROCESS_VERTEX_SHADER`、`INVERT_PIXEL_SHADER`、`TINT_PIXEL_SHADER`、`GRAYSCALE_PIXEL_SHADER`、`HDR_EMISSIVE_VERTEX_SHADER`、`HDR_EMISSIVE_PIXEL_SHADER`、`HDR_BLOOM_PREFILTER_PIXEL_SHADER`、`HDR_BLOOM_DOWNSAMPLE_PIXEL_SHADER`、`HDR_BLOOM_UPSAMPLE_PIXEL_SHADER`、`HDR_TONEMAP_PIXEL_SHADER`、`SRGB_PATTERN_PIXEL_SHADER`、`SRGB_COMPOSITE_PIXEL_SHADER`，合计 2 + 2 + 3 + 4 + 4 + 6 + 2 = 23 项；无引用常量 `COMPUTE_LINEAR_WRITE` 已于 P5.1 移除），且全部 23 项均在 16 个业务 Sample 中有真实引用（零无引用常量）；全仓其他模块（`Core` / `Plugins` / `Editor` / `Tools`）无旧 `SampleShaders_*` 符号或 `SampleShaders_msl.h` 依赖。
- **真实引擎 `T3DMetalMSLReflect` 对拍**：在 Windows 上使用 MSVC 直接编译引擎原生 [`T3DMetalMSLReflect.cpp`](../../../source/Plugins/Renderer/Metal/Base/Source/T3DMetalMSLReflect.cpp)，将旧手写 `SampleShaders_msl.h`（23 项）与 `scc` 生成的 `SampleShaders_msl_osx.h` / `SampleShaders_msl_ios.h`（23 × 2 = 46 项）逐项执行 `reflectMetalMSLDetail` 对比：
  - **46 / 46 全部反射成功（0 失败）**，入口名统一为 `main0`，`msl_osx` 与 `msl_ios` 反射元数据逐项一致。
  - 6 项差异全部确认无阻断：`POST_PROCESS_{INVERT,TINT,GRAYSCALE}` 权威源已统一为无采样器 `_MainTex.Load(...)`（旧手写 MSL 滞后仍用 `.sample(...)`）；`HDR_BLOOM_UPSAMPLE` / `HDR_TONEMAP` 的 `_BloomTex` 采样器槽位由 `s1` 收紧为 `s0` 且 `pairedName=_BloomTex` 匹配；`FORWARD_PIXEL_SHADER` 使用 `texture2d<float> shadowMap` + `spvDepthCast(shadowMap).sample_compare(...)`，核对 `T3DMetalContext.mm` 仅拒绝 `slotInfo.isDepth && !texIsDepth`，绑定深度纹理完全兼容。
- **切换内部链接并删除旧头文件**：在 [`shaders.json`](../../../source/Tools/SampleShaderEmbedder/shaders.json) 中将 `Common` 输出组切换为 `"linkage": "internal"`、`"namespace": "Tiny3D::CommonShadersGenerated"`，移除 `"ignoredLegacyFiles": ["SampleShaders_msl.h"]`；重生成全部 6 份公共头文件 `SampleShaders_{hlsl,gl4,gles3,vk,msl_osx,msl_ios}.h` 并删除旧手写 `source/Samples/Common/SampleShaders_msl.h`。

**2. 统一公共访问层、16 个 Sample 迁移与 CMake 平台过滤收敛**

- **统一公共访问层**：新增 [`source/Samples/Common/SampleShaders.h`](../../../source/Samples/Common/SampleShaders.h) 并重构 [`source/Samples/Common/SampleShaders.cpp`](../../../source/Samples/Common/SampleShaders.cpp)，以 `enum class CommonSampleShader` 和 `getCommonSampleShaderSourceSet` / `selectCommonSampleShaderSource` / `createCommonSampleShaderVariant` 收敛全部 23 项公共 Shader。按平台仅 `#include` 所需生成头文件（Windows：`hlsl`/`gl4`/`vk`；Android：`gles3`/`vk`；Linux：`gl4`/`vk`；macOS：`msl_osx`；iOS：`msl_ios`），桌面专用 8 项 HDR/SRGB 在 ESSL 槽位显式置空且绝不回退 HLSL。
- **macOS / iOS 选择路径与反射单元测试**：编译运行 MSVC C++17 单元测试（启用 `TINY3D_SAMPLE_SHADERS_INCLUDE_ALL_TARGETS_FOR_TEST` 并链接 `T3DCore` 与 `T3DMetalMSLReflect.cpp`），输出 `CommonSampleShader unit test: shaders=23 mslReflected=46 failures=0`，验证 macOS（`kMslMacOS`）与 iOS（`kMslIOS`）独立目标解析、符号地址隔离、23 项跨 6 目标选择、8 项桌面专用拒绝 ESSL、未知后端与越界枚举拒绝，以及全部 46 份 MSL 通过原生反射。
- **全部 16 个 Sample 完成迁移**（共 17 个源文件：`GeometryApp.cpp`、`SceneApp.cpp`、`TextureApp.cpp`、`DirectionalLightApp.cpp`、`PointLightApp.cpp`、`SpotLightApp.cpp`、`LightApp.cpp`、`ShadowApp.cpp`、`DynamicBatchApp.cpp`、`BehaviourApp.cpp`、`InputApp.cpp`、`PostProcessingApp.cpp`、`PostProcessShaderSources.cpp`、`SkeletalAnimationApp.h/.cpp`、`SkyboxApp.cpp`、`SRGBShaderSources.cpp`、`HDRShaderSources.cpp`）：
  - 彻底移除全部裸 `extern` 声明与重复的 `#if defined(T3D_OS_...)` Renderer 分支；`13-SkeletalAnimationApp` 保留 CPU/GPU Skin（`T3D_GPU_SKIN`）双变体创建逻辑。全仓 `source/Samples/` 扫描确认零旧 `extern` 常量与旧 `_MSL` 残留。
- **CMake 平台过滤统一收敛**：在 [`source/Samples/CMakeLists.txt`](../../../source/Samples/CMakeLists.txt) 新增公共函数 `tiny3d_filter_common_sample_shaders(source_list_var common_dir)`，精确区分 Windows / Android / Linux / macOS（`_msl_osx.h`） / iOS（`_msl_ios.h`）五个平台的 6 份公共生成头文件，并将全部 38 个 Sample `CMakeLists.txt`（含原先漏过滤的 `07-SceneApp` 与 `21-RmlUiApp` 及修复原先 Linux 误删 `gl4`/`vk` 的问题）统一改为调用该函数。抽查生成的 `.vcxproj` 确认 Windows 下精确包含 `SampleShaders.{h,cpp}` 与 `SampleShaders_{hlsl,gl4,vk}.h`。

**3. Windows x64（RTX 5060）全量构建、16 Sample × 3 后端实机回归与 `--verify`**

- **构建**：`source/vs2019-x64` 重新 CMake 配置并编译全部 16 个 Sample（Debug x64），全部 **0 编译警告 0 错误**，`rpp.exe` 全部 `ERROR [0]`。
- **实机回归矩阵（16 Sample × 3 后端 = 48 次实机启动渲染回归，均使用独立文件日志采集避免管道阻塞）**：

| Sample（覆盖的公共 Shader） | Direct3D11 | OpenGL 4 | Vulkan |
| --- | --- | --- | --- |
| `05-GeometryApp`（`kSampleVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `07-SceneApp`（`kSampleVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `06-TextureApp`（`kSampleVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `08-DirectionalLightApp`（`kSampleLitVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `09-PointLightApp`（`kSampleLitVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `10-SpotLightApp`（`kSampleLitVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `11-LightApp`（`kSampleLitVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `12-ShadowApp`（`kShadowVS`, `kForwardVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `22-DynamicBatchApp`（`kShadowVS`, `kForwardVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `15-BehaviourApp`（`kShadowVS`, `kForwardVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；关闭时既有阻塞） |
| `18-InputApp`（`kShadowVS`, `kForwardVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `19-PostProcessingApp`（`kShadowVS`, `kForwardVS/PS`, `kPostProcessVS`, `kInvertPS`, `kTintPS`, `kGrayscalePS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `13-SkeletalAnimationApp`（`kShadowVS`, `kForwardVS/PS`, `kSkin*VS`, `kGpuSkin*VS`） | PASS（`rc=0`, 仅含预期负用例 `NonExistentClip`） | PASS（`rc=0`, 仅含预期负用例 `NonExistentClip`） | 启动/Shader 反射/渲染 1.5s 通过（含既有 ShadowCaster RT 无颜色附件与 `VK_NULL_HANDLE` Validation 及退出析构既有 `0xC0000005`） |
| `16-SkyboxApp`（`kSampleVS/PS`, `kShadowVS`, `kForwardVS/PS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（含既有 ShadowCaster RT 无颜色附件与 `VK_NULL_HANDLE` Validation 及退出析构既有 `0xC0000005`） |
| `24-SRGBApp`（`kPostProcessVS`, `kSrgbPatternPS`, `kSrgbCompositePS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/Shader 反射/渲染 1.5s 通过（0 Shader ERROR；退出析构既有 `0xC0000005`） |
| `23-HDRApp` 图形路径（`kHdrEmissiveVS/PS`, `kPostProcessVS`, `kHdrBloom*PS`, `kHdrTonemapPS`） | PASS（`rc=0`, 0 ERROR） | PASS（`rc=0`, 0 ERROR） | 启动/全部图形 Shader 反射与渲染 1.5s 通过（0 Shader ERROR；证实 P5.2 所记 `0xC0000005` 系 VKRenderer 窗口关闭析构既有缺陷，并非 Shader 引起） |

- **全量离线校验与文档更新**：
  - `python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py --verify` 与 CMake 目标 `VerifySampleShaders` 均返回 `exit=0`：**`compiled=530 | matched=61 | missing=0 | stale=0 | extra=0`**。
  - 更新 [`source/Tools/SampleShaderEmbedder/README.md`](../../../source/Tools/SampleShaderEmbedder/README.md) 与 [`.cursor/rules/sample-shaders-single-source-scc.mdc`](../../../.cursor/rules/sample-shaders-single-source-scc.mdc)，补充 `Common/SampleShaders.h`、`tiny3d_filter_common_sample_shaders`、新增 Sample 检查流程与全量 `--verify` 命令。
- **未验证目标说明**：Android（`essl`）、macOS（`msl_macos`）与 iOS（`msl_ios`）因当前环境无对应实机设备，继续在 `shaders.json` 中显式标记为 `unverified`（公共 23 项 MSL 已全部通过原生 `T3DMetalMSLReflect` 反射与 macOS/iOS 选择路径单元测试）。

## 5. 每个 Sample 的完成标准

每个 Sample 独立提交，保留迁移前基准与迁移后证据。公共工具、底层缺陷修复和 Sample 迁移分别提交，出现回归时可独立回退。未完成的后端保留原有有效路径并明确登记，不能将其标为已迁移。

- [x] 源文件、宏、阶段、变体和目标后端已登记，所有生成结果可复现，`--verify` 通过（`compiled=530 | matched=61 | missing=0 | stale=0 | extra=0`）。
- [x] 没有未登记的多后端手写源码、运行时源码拼接、假字节码或占位数据（全仓仅保留 1 项显式登记的 K25 GL 旧命名兼容测试特例 [`ComputeLegacyTestShaders.h`](../../../source/Samples/20-ComputeApp/ComputeLegacyTestShaders.h)）。
- [x] 反射、原生编译、顶点语义、常量布局及资源槽位与预期相符（含 D3D11 / GL4 / Vulkan 实机反射与 Metal `T3DMetalMSLReflect` 原生反射核对）。
- [x] 原有可运行后端的画面、回读或自测结果无回归，最低设备要求未被悄然提高。
- [x] 记录平台、设备、Renderer、测试场景、结果及未验证原因（Windows x64 RTX 5060 已覆盖全部适用 D3D11 / GL4 / Vulkan；Android GLES3、macOS / iOS Metal 因无对应实机硬件统一登记为 `unverified`）。
- [x] 新增后端支持单独验收（P0～P6 保持各 Sample 原有支持矩阵，未私自启用未经验证的后端路径；`unsupported` 目标均在 `shaders.json` 明确登记原因）。

## 6. 关联文档

- [20-ComputeApp 示例设计](../ComputeApp-Sample-Design-todo.md)
- [GL4 Renderer 后端整改记录](../GL4-Renderer-Backend-todo.md)
- [Metal：MSL 反射与 Console 工具链](../Metal/03-MSL-Reflection-And-Console-Toolchain.md)
- [Metal：StructuredBuffer 与 Compute UAV](../Metal/12-StructuredBuffer-And-Compute-UAV.md)
