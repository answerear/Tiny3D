# macOS Metal 渲染后端：实施总纲与目录

**先做 [01 首帧](./01-ARC-Fix-And-Basic-Pipeline.md)。文件名前缀 `01`～`16` 就是推荐实现优先级**，原 `P0`～`P3` 仅用于追溯任务。按 [§3 实施目录](#3-实施目录) 逐篇推进；`16` 是独立可选的 iOS 分支。

本文记录当前源码基线和后续计划，不是构建或验收报告。每篇在最低前置完成后，都要交付能编译、能运行、能判断结果的增量，不接受“先提交不能编译的接口，等下一篇再接通”。**后端验收与外部集成分别记录**：探针通过不能替代样例、工具、编辑器或真机验收。需要改 Core 时，先提交具体方案，等确认后再做。

## 1. 当前实现与主要缺口

判断依据是 `source/Core/Include/RHI/T3DRHIContext.h` 的接口契约、`T3DRHICapabilities.h` 的能力定义、`source/Plugins/Renderer/Metal/Source/T3DMetalContext.mm` 的实现和上层真实调用。参考 `source/Plugins/Renderer/Direct3D11/` 的 `Base/Source/T3DD3D11ContextBase.cpp` 与 `Window/Source/T3DD3D11Context.cpp`，不照搬 D3D11 的寄存器、线程和资源模型。

- **首帧与稳定性（01～02）**：已有设备、窗口、基础绘制、MRT、实例化、颜色/深度清除和格式映射。须核实 `.mm` 是否实际启用 ARC，消除跨函数返回非持有指针的风险。现有反射入口只返回成功，VB/CB 可能占同槽，绑定跨 encoder、PSO 判等、清屏时机、动态写与在途资源仍需修复。不能从接口存在推断可稳定出图。
- **着色器和图形功能（03～08）**：已有 HLSLCross 的 MSL 输出分支，不等于 `scc` 已选对插件并能生成可加载资产。还缺可靠的无 PS 深度管线、附件保存与多采样一致性、缩放/跨格式 Blit、完整纹理上传与更新、数组/Cube/多 mip 视图、生成 mip 和只读深度模板。
- **窗口和工具（09）**：当前 `Metal/CMakeLists.txt` 只加入 Runtime；窗口已有基础 layer 与 resize，不等于引擎 RT 缩放、动态 DPI、窗口 MSAA、Editor 插件和编辑器宿主均已接通。
- **GPU 功能（10～13）**：读回、查询、结构化缓冲、Compute、UAV、间接执行尚无完整闭环。`createComputeShader` 能尝试编译，不能证明可创建计算管线或派发。OIT 与遮挡剔除另有 Core 前置，见 §4。
- **线程与扩展（14～16）**：Core 已配置 RHI 线程，Metal 仍以调用线程直调为主。先验证命令顺序与生命周期，再对照 Metal 自身基线优化。iOS 还缺平台、签名与资产接入，不能由 macOS 结果推断支持。

进度按“接口行为、能力声明、实际工作负载”分别登记，不以接口数量估算完成百分比。所有子文档初始状态均为**待实施、未验收**。各篇人天为粗估，不含未批准改动、等待设备和环境修复。

## 2. 统一构建、运行与验收

### 2.1 macOS 构建环境

以下命令供实施时使用。在仓库根目录启动 **Bash**，所有 macOS 子文档沿用同一会话。需要完整 Xcode、对应 SDK、CMake、可用的 Metal 图形会话，以及匹配目标架构的依赖。先核实 `dependencies/` 中 SDL2、FreeImage、rttr、反射工具所用 libclang；工具链另验 DXC 等。单架构构建不证明 Universal 可用。

参数参考 `source/Projects/generate-xcode-osx.sh`。**不要直接运行该脚本做增量验证**，它会清理多个现有目录。下列命令使用独立工程目录，但 `source/bin`、`source/lib` 等仍由仓库工程共享；不要和其他架构或工程并发写同一产物。若有须保留的输出，先换到独立的工作副本。

```bash
export METAL_BUILD="$PWD/source/xcode-metal-review"
export METAL_CONFIG=Debug
export METAL_BIN="$PWD/source/bin/OSX/$METAL_CONFIG"
export MTL_DEBUG_LAYER=1 MTL_SHADER_VALIDATION=1 MTL_DEBUG_LAYER_ERROR_MODE=assert

xcodebuild -version &&
xcrun --sdk macosx --show-sdk-path &&
cmake -S source -B "$METAL_BUILD" -G Xcode \
  -DCMAKE_C_COMPILER="$(xcrun -find cc)" \
  -DCMAKE_CXX_COMPILER="$(xcrun -find c++)" \
  -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
  -DTINY3D_BUILD_RTTR_TOOL=OFF -DTINY3D_COPY_RESOURCE=ON \
  -DTINY3D_BUILD_RENDERSYSTEM_METAL=ON -DTINY3D_BUILD_SAMPLES=ON \
  -DTINY3D_BUILD_TOOLS=ON -DTINY3D_BUILD_EDITOR=ON -DTINY3D_BUILD_RMLUI=ON &&
xcodebuild -project "$METAL_BUILD/Tiny3D.xcodeproj" -list
```

检查配置日志中没有 `Skipping Metal rendersystem build`，目标列表应有 `MetalRenderer`。`MetalRHIProbe`、`MetalRendererConsole`、`MetalRendererEditor` 分别到 01、03、09 才计划接入。独立验证 Runtime 时，如无关的外部组件阻断配置，可先关对应开关并记录差异；恢复相关开关、重新配置并通过后才能签收该组件。新增源文件、子目录或改变选项后重新配置。

```bash
metal_build() {
  (( $# > 0 )) || return 2
  cmake --build "$METAL_BUILD" --config "$METAL_CONFIG" --target "$@" -- -jobs 8
}

metal_run() (
  (( $# > 0 )) || exit 2
  local app="$1"
  shift
  cd "$METAL_BIN/$app.app/Contents/MacOS" || exit 1
  test -x "./$app" || exit 1
  exec "./$app" "$@"
)
```

`metal_build` 接受一个或多个 **CMake 目标名**，`metal_run` 接受 **App 产物名**和参数。例如构建 `ShaderCrossCompiler`，运行 `scc`。每一步非零立即停止该组，不运行遗留 App；交互应用观察并正常关闭后再启动下一个。若集成目标被阻塞，单独执行 `metal_build MetalRenderer MetalRHIProbe` 和本篇探针命令。

### 2.2 探针与 Sample 分工

- `MetalRHIProbe.app` 是 [01](./01-ARC-Fix-And-Basic-Pipeline.md) **计划新增**的 macOS 窗口测试程序，位于 `source/Plugins/Renderer/Metal/Tests/`。只在样例构建开启时加入；不在 Core 新增接口，不为测试改变 Sample 业务流程。首次实施须同时交付目标、打包、参数解析、比对和退出状态，后续逐篇注册用例。
- 通过真实插件和活动 RHI 提交工作，输出设备、能力、实际命中数、预期与实测值。`10` 之前可用帧捕获、已知图案或测试私有原生拷贝对照；`10` 起涉及读回的验收须走公开 `map/unmap`。原生观察不能替代被测命令。
- `source/CMake/Utils/ProjectCMakeModule.cmake` 的 `tiny3d_setup_macos_sample` 在 App 的 POST_BUILD 复制 `assets/config/OSX/Tiny3D.cfg`、插件、依赖和样例资源。只重编插件可能仍加载旧副本，须核对实际加载路径与构建标识，必要时重新链接、打包并签名。不能靠手工改已签名包掩盖部署问题。
- 样例验证真实场景。缺 MSL 时按 E-5a/b 补源码和选择；若还需要测试逻辑、掩码、资源或打包改动，先按 §4 报批。`01-HelloApp` 只作启动冒烟，`04-CameraApp` 只作多视口观察，不作首帧材质证明。未列入主线的 `18-InputApp`、`15-BehaviourApp` 等不计覆盖。

### 2.3 每篇的四层通过条件

1. **构建**：记录版本、架构、SDK、配置、实际目标和包内依赖。构建成功不代表程序已运行。
2. **启动**：记录加载的插件、设备、语言、窗口和首帧提交；无头工具改查正确的 Console 插件、输入与输出。验证层须在实际 GPU 进程生效，性能计时见 15。
3. **命中**：为每个必测路径留存非零执行计数或捕获证据，包含非法输入、资源失效、失败恢复等负例。预期无 Draw 的用例要证明清除或拒绝确实执行。回退只能证明回退路径，不能证明请求的功能。
4. **结果**：GPU 完成后比对像素、缓冲、查询结果或状态。探针每次只输出一个终态：`CASE <用例名> PASS` 且退出 0，或 `CASE <用例名> FAIL` 且非零退出。设超时；崩溃、必测项零执行、意外降级、SKIP、断言、Validation 错误或缺少结果均不得通过。

每次记录：`章节 / 构建标识 / 设备与配置 / 命令 / 预期与实际 / 日志或捕获 / 后端结论 / 集成结论 / 阻塞编号`。结论用“未测、通过、失败、阻塞、不适用（说明原因）”。不支持的设备验证拒绝路径后，支持设备上的正例仍须补测。后端通过即可推进依赖它的章节，未通过的集成项保留在清单中，不能一并勾选。

## 3. 实施目录

按编号顺序实施最直接。需要并行时，以“最低前置”列和各篇额外环境为准，前置仅指已验收的后端部分。`01`～`05` 先解决首帧和图形阻塞，`06`～`09` 补纹理与窗口，`10`～`13` 补 GPU 能力，`14`～`15` 做线程迁移与优化。

| 优先级与子文档 | 最低前置 | 后端必测用例 | 集成复测与限制 |
|---|---|---|---|
| [01 首帧、ARC、基础反射、绑定与 PSO](./01-ARC-Fix-And-Basic-Pipeline.md) | 无 | `first-frame` | 05-GeometryApp、07-SceneApp；先完成 `P0-7a`，不等离线工具 |
| [02 清屏、裁剪、帧同步与重置](./02-Clear-Scissor-FrameSync-And-Reset.md) | 01 | `clear-switch`、`dynamic-write` | 01-HelloApp；22-DynamicBatchApp 完整阴影和 HUD 延至 04 及 E-9 就绪 |
| [03 完整反射与 Console 工具链](./03-MSL-Reflection-And-Console-Toolchain.md) | 02 | `reflection`、独立构建 Console | 纹理、光照、蒙皮；`scc`、14-ResourceApp、21-RmlUiApp 分项待批 |
| [04 阴影、深度保存与 MSAA](./04-Shadow-DepthOnly-And-MSAA.md) | 03 | `depth-msaa` | 12-ShadowApp；33-ReversedZApp 打包待 E-10 |
| [05 Blit、纹理与缓冲复制](./05-Blit-CopyTexture-And-CopyBuffer.md) | 04 | `blit-copy` | 19-PostProcessingApp、HDR 图形路径、24-SRGBApp；30-ClearColorMRTApp 需 HUD |
| [06 全维纹理上传与更新](./06-Full-Texture-Upload-And-Update.md) | 05 | `texture-upload` | 16-SkyboxApp、29-TextureUpdateApp，读回复测见 10 |
| [07 数组、Cube、子资源与 mip](./07-Array-Cube-Mip-RT-Subresource-And-Mips.md) | 06 | `subresources` | 25-PointLightShadowApp、31-ReflectionProbeApp；逐面绘制不等于分层渲染 |
| [08 只读深度模板](./08-ReadOnly-DepthStencil.md) | 07 | `readonly-depth` | 27-SoftParticleApp，核对深度交界与实际绑定 |
| [09 RT 缩放、窗口与编辑器](./09-Resize-Window-DPI-And-Editor.md) | 07 | `resize`、独立构建 Editor 插件 | 检查子资源失效、DPI 和真实 MSAA；TinyEditor 待 E-8 |
| [10 GPU 读回](./10-GPU-Readback.md) | 07 | `readback` | 复测纹理、反射探针、反向 Z、MRT；HiZ 打包待 E-10 |
| [11 GPU 查询](./11-GPU-Queries.md) | 05 | `queries` | 26-OcclusionCullingApp 仅回退回归；真实剔除待 E-7 |
| [12 结构化缓冲、Compute 与 UAV](./12-StructuredBuffer-And-Compute-UAV.md) | 10 | `compute-uav` | HDR Compute Bloom；20-ComputeApp 掩码待 E-10 |
| [13 片元 UAV 与间接绘制](./13-PS-UAV-And-Indirect-Draw.md) | 12 | `ps-uav`、`indirect-draw` | 两种绘制均须命中；引擎 PPLL 待 E-6 |
| [14 RHIThread 与资源生命周期](./14-RHIThread-Multithreading.md) | 08、09、11、13 | `thread-order` 及跨章节回归 | 线程、回调、窗口与退出；不依赖未批准的宿主接入 |
| [15 性能、健壮性与可选特性](./15-Performance-Polish-And-Extensions.md) | 14 | `window-blit`、`performance` | Debug 回归与 Release 对照分开；矩形清除及 EDR 可选 |
| [16 iOS 适配（可选）](./16-iOS-Metal-Adaptation.md) | 07、平台前置另批 | 模拟器与真机分别验证，不用 macOS 探针 | 01-HelloApp、05-GeometryApp、06-TextureApp；不阻塞 macOS |

## 4. 改动边界与审批

默认实施范围是 `source/Plugins/Renderer/Metal/`，含其子目录 CMake 和测试。**除已约定的 E-5a/b 着色器接入范围外，不自行修改其他目录。** 以下条目是计划和审批索引，不是执行授权。其他渲染后端、公共 RHI、平台和引擎逻辑保持不变。遇到新的越界需求，先给出触发场景、涉及文件、最小改动、对其他后端的风险及回归方法，确认后再执行。

### 4.1 Core：默认不改

- **E-1（03，不采用）**：不新增 `RHIRenderer::METAL_CONSOLE`。`T3DRHIRenderer.cpp` 已将 `RHIRenderer::METAL` 映射到 `kMSL`。无头工具与 Runtime 分进程，插件名不同，复用 renderer 标识。
- **E-6（13，待确认）**：`T3DForwardRenderPipeline.cpp::compileBuiltinOITShader` 的内置着色器仅有 D3D11/GL4 路径。要让引擎链表透明真正执行，需另审内置 MSL 与绑定，并核实单颜色、1× 及原子操作。仅补 `28-OITApp` 不能解决。
- **E-7（11，待确认）**：`T3DOcclusionCuller.cpp` 同时要求二值查询和 Predication，内置代理缺 MSL。若要在没有 Predication 时做异步可见性判定，须另审延迟结果、安全回退和代理着色器，不得虚报能力或直接放宽公共判断。

### 4.2 样例与资产

- **E-5a（01～06，限已约定范围）**：`source/Samples/Common/SampleShaders.cpp`、拟新增 `SampleShaders_msl.h` 与对应样例的 macOS 源码选择、声明及长度。`22-DynamicBatchApp` 需新增分支，不是假定已有占位。按各篇列出的样例推进，不改变其他平台分支。
- **E-5b（04～08、10～13，限已约定范围）**：独立样例内嵌着色器的 Metal 选择与 MSL 源码。不能顺带改业务逻辑、测试规则、渲染目标、其他语言源码或跳过条件。
- **E-5c（03，待批）**：正式 `.tshader` 及其部署。先完成 E-11，确认原语言、反射、UUID、元数据与加载路径无损；`msl_macos` 与 `msl_ios` 同占 `kMSL`，分包验证。
- **E-9（02～05，待批）**：RmlUi 插件配置、依赖和 UI 资源打包，`T3DRmlUiSystem.cpp::targetHasStencil` 的窗口白名单未含 Metal。不能删除 HUD 规避阻塞。
- **E-10（涉及样例时，待批）**：超出 MSL 接入的样例改动，包括 ReversedZ、HiZ 等运行包，Compute 的后端位、逐例掩码和测试逻辑。任一项获批不自动覆盖其他项。

### 4.3 构建、工具和宿主

- **E-2（03、09，尽量避免）**：先在 Metal 子目录建立目标与依赖；确需改父级 `source/Plugins/Renderer/CMakeLists.txt` 再申请。
- **E-3（03，待批）**：`T3DShaderCrossApp.cpp` 的 MSL 目标预选、Console 插件和依赖部署。支持输出语言不等于加载了正确的 renderer。
- **E-4（03、12，待批）**：`T3DShaderCompiler.cpp` 与 `T3DSpirvCrossDriver.cpp` 的 MSL 版本编码、存储资源/计数器映射与组内尺寸。HLSL Shader Model 不能直接当作 MSL 版本。
- **E-8（09，待批）**：TinyEditor 的 `EditorApp.cpp`、`ImGuiImplTiny3D.cpp`、`ProjectManager.cpp`、启动参数与工具/插件部署；编出 `MetalRendererEditor` 不算编辑器可用。
- **E-11（03，待批）**：`T3DShaderCross.cpp` 当前用 `kReadTruncate` 写新对象，不能当作增量追加；跨语言复制 active 反射也不能保证 MSL 槽位正确。只在全新临时目录验证，重载逐变体比对后再讨论合并。禁止原地覆盖资产或运行 `sync_builtin_to_samples` 代替验证。
- **iOS（16，独立待批）**：平台适配、工程、签名、配置、资产和测试设备另行确认，macOS 的 E-5a/b 不覆盖 iOS。公共压缩格式枚举如需扩展，另报 Core 审批。

## 5. RHICapabilities 基线

`RHICapabilities` 有 27 个布尔能力字段。以默认初始化和 `MetalContext::fillCapabilities` 合看，当前 8 项声明开启，19 项关闭。下表按真实字段分组；**声明开启不等于已验收，目标章节也不代表无条件置为 true**。能力位、格式位、槽位上限、实际资源创建及错误路径须一致。

| 当前值 | 能力字段 | 验证或后续计划 |
|---|---|---|
| true | `supportsInstancing`、`supportsBaseInstance`、`supportsDualSourceBlend` | 复核实例起点、混合与 PSO；15 验零实例 |
| true | `supportsConstantBufferOffset`、`supportsConstantBufferNoOverwrite` | 01～02 验 256 字节对齐、帧内多次写与在途版本 |
| true | `supportsDebugAnnotations`、`supportsDeviceLostDetection`、`supportsReversedZ` | 复核调试组、异步错误、深度投影与比较方向 |
| false | `supportsTextureSubresourceViews`、`supportsReadOnlyDepthStencil` | 07、08 分别验证视图范围与只读语义 |
| false | `supportsReadback` | 10 验帧内排队、帧后消费、行距与失败回收 |
| false | `supportsOcclusionQuery`、`supportsBinaryOcclusionQuery`、`supportsTimestampQuery` | 11 按查询类型和设备采样点独立判定 |
| false | `supportsCompute`、`supportsStructuredBuffer`、`supportsUnorderedAccess` | 12 验内核、资源类型、派发、屏障及逐格式读写 |
| false | `supportsUnorderedAccessClear`、`supportsAppendConsumeBuffer`、`supportsIndirectDispatch` | 12 分别验清除、计数器与 GPU 参数 |
| false | `supportsPixelShaderUnorderedAccess`、`supportsIndirectDraw` | 13 分别验片元写入和两种间接绘制 |
| false | `supportsClearColorRect`、`supportsLayeredRendering` | 前者 15 可选；后者未排期，数组逐层绘制不算 |
| false | `supportsPipelineStatisticsQuery`、`supportsPredication`、`supportsSamplerMinMax` | 本轮不启用；不以其他能力替代，不断言所有设备永久不可实现 |

`supportsOITLinkedList()` 是组合判断，不是第 28 个字段。目前 `R32_UINT` 缺 `kFormatSupportUnorderedAccess`。除片元 UAV、结构化缓冲及 Append/Consume 外，还须核对总槽位 ≥3、Image 槽位 ≥2、Counter 槽位 ≥3。`T3DAgent.cpp` 默认请求窗口 4×，不能从 cfg 或截图推断实际样本数；13 的单采样正例与引擎集成分开测。

## 6. 跨章节约束

1. **坐标与深度**：Metal 屏幕原点在左上，NDC 深度 `[0,1]`。沿用 `setViewProjectionTransform` 对输入深度范围的处理，`mProjectionFlipped` 保持 false，`getDepthRemapMatrix()` 沿用基类单位矩阵，不重复做 GL 式翻转或深度变换。
2. **反射与绑定**：01 建立基础反射，03 完善，12～13 扩展。约定逻辑 VB `0..7` 映射至 `buffer(23..30)`，其他 buffer 用 `0..22` 并受设备限制。HLSLCross 会分别重排纹理和采样器，按最终 MSL 与管线反射核对。未支持的 HS/DS/GS 非空请求必须明确失败。
3. **资源与 Pass**：核对 ARC 真实编译参数，桥接不传递所有权。换 encoder 后重放绑定，区分清除、Store、Resolve 和后续 Load。06 核对 Cube 六面顺序，07～10 共享子资源范围与格式规则，12～13 对照原生间接参数布局。
4. **线程与完成**：AppKit 几何、窗口生命周期和通知留在主线程。入队不是执行，执行不等于 GPU 完成。帧额度、动态数据、读回票据和查询按各自完成条件释放；`resolveQuery` 非阻塞，不能用同步等待伪造就绪。
