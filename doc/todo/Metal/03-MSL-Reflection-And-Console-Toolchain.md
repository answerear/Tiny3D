# 03 — 纯 C++ MSL 反射、Console 无头工具链与 `.tshader` 烘焙

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **前置依赖**：[02-Clear-Scissor-FrameSync-And-Reset.md](./02-Clear-Scissor-FrameSync-And-Reset.md)
> **状态**：实施计划，未实施。**覆盖编号**：`P0-7`（本篇 `P0-7b`）、`P3-2`、`P0-13b`。
> **粗估**：4～6 人天（反射与探针 2～3、Console 1、样例 1～2；不含待批外部工作）。

## 1. 目标与边界

先让同一份最终 MSL 在无头解析、运行时绑定和 Debug 管线反射中得到一致的布局；再单独验证 `scc` 和资产集成。后两项受审批约束，不能用内嵌样例代替。

- **可改**：`source/Plugins/Renderer/Metal/` 内的 Base、Runtime、Console、Tests 和本级 CMake；E-5a 仅补 `source/Samples/Common/SampleShaders_msl.h` 及下列六个样例的 macOS MSL 选择、源码与长度。E-5b 同样只授权 MSL 分支与源码，本篇不扩大样例范围。
- **不改 Core**：禁用 E-1。`T3DRHIRenderer.cpp` 已将 `RHIRenderer::METAL` 映射到 `kMSL`。Console 用独立插件名、相同 renderer 名，与 Runtime 分进程加载。依赖在 Metal 子目录声明；确需改父级 `Plugins/Renderer/CMakeLists.txt` 才另报 E-2。
- **待批**：E-3（`scc` 选插件及部署）、E-4（MSL 版本，Compute 绑定留给 12）、E-11（工具变体合并、反射与 Bundle 安全）、E-5c（资产）、E-9（RmlUi 注册、模板白名单及打包）、E-10（其他 Sample 改包）。未获批不动对应文件，关联验收记阻塞。

## 2. 后端实现

### 2.1 `P0-7b`：完善基础反射

沿用 [01](./01-ARC-Fix-And-Basic-Pipeline.md) 计划建立的 `Metal/Base/Include/T3DMetalMSLReflect.h`、`Base/Source/T3DMetalMSLReflect.cpp`，不再建第二个解析器。当前 `Source/T3DMetalContext.mm` 两个反射入口只是返回 `T3D_OK`。

1. 按源码长度、阶段、实际入口（如 `main0`）定位 `vertex` / `fragment`，跳过注释、区分嵌套括号和属性。解析顶层 `struct`、嵌套成员、定长数组、矩阵及显式填充；区分大小/对齐：`half` 2/2、`float`/`int`/`uint` 4/4、`float2` 8/8、`float3`/`float4` 16/16、`packed_float3` 12/4、`float4x4` 64/16。核算数组步长和结构尾部对齐，检查溢出、递归和未知类型。
2. `constant T& [[buffer(N)]]` 写 `ShaderConstantParams` 的 `BindingPoint`、成员名、`DataOffset`、`DataSize`、`DataType`；资源 buffer 必须 `< 23`，保留 `23..30` 给 VB。`T3DSpirvCrossDriver.cpp` 分别压紧 `separate_images` 和 `separate_samplers`，原 `t0,t3` 可能变为 `texture(0),texture(1)`。按最终属性及可验证的名称/采样关系分别写 `TexBinding`、`SamplerBinding`，不按序号强配；覆盖共享 sampler 和无采样器读取。
3. `reflectShaderAllBindings` 完整解析后一次提交；`reflectSamplerBindings` 仅重定位现有项，保留材质状态。空指针/空源码、无匹配入口、重复槽、配对歧义、不可表达布局均报阶段、名称与位置并返回失败，不留下半表。合法无资源入口可空，不能作为正例。`kernel`、`device` 缓冲和可写纹理留给 12，本篇不宣称支持。
4. Debug 首次建 PSO 请求 `MTLPipelineOptionArgumentInfo | MTLPipelineOptionBufferTypeInfo`，按 SDK 使用等价反射接口。逐阶段对照活跃资源的类型、index、`bufferDataSize`、成员偏移与数组步长；区分优化裁掉的声明。正例必须实际使用所有待测项。反射为空、创建错误或不一致时记录 `NSError`/差异并使测试失败，不缓存错误 PSO。

### 2.2 `P3-2`：无头插件

在 `Metal/CMakeLists.txt` 按 macOS、工具与 `T3DCoreEditor` 可用性挂接 `Console/`。参考 D3D11/Vulkan，新增 Plugin、Renderer、ConsoleContext 和 CMake；按 Runtime/Editor 各自宏编译共享纯 C++ Base，必要时在 `Base/Include`、`Base/Source` 提取 `T3DMetalContextBase` 共享反射与投影逻辑，保留 Runtime 的 ObjC++ 编译和 PSO。Console 链 `T3DCoreEditor`，不引入 Cocoa、Metal.framework、窗口或 `MTLDevice`。

`ShaderVariant::reflect()` 未编译时先调 `compileShader`，反射成功后可能 `invalidateRHI()`；Console 只做源码、语言、阶段与入口校验，保留源码供反射，不伪造 GPU 字节码或设备能力。其余 GPU 操作显式返回不支持。`ShaderVariant::compile()` 仅在已有采样器表且创建了 RHIShader 时重定位，不能指望它生成缺失的离线表。

## 3. `P0-13b`：样例与待批工具链

- **E-5a**：`06-TextureApp`、`08-DirectionalLightApp`、`09-PointLightApp`、`10-SpotLightApp`、`11-LightApp`、`13-SkeletalAnimationApp` 补齐 VS/PS、关键字、蒙皮常量与实际绑定。优先复用现有 MSL；需跨编译时用真实 `.vshader`/`.pshader` 或把内嵌 HLSL 及其 pragma、宏和 include 提取到临时输入，走 `-N`。`scc` 不直接解析 `.cpp`。
- **E-3**：`Tools/ShaderCrossCompiler/Source/T3DShaderCrossApp.cpp` 目前预扫 `-t`，MSL 落入 D3D11。单目标 `msl_macos` / `msl_ios` 应只加载 `MetalRendererConsole` + `FileSystemArchiveEditor`，选择 `RHIRenderer::METAL`；拒绝裸 `msl`、歧义混合目标及错误回退。CMake 目标 `ShaderCrossCompiler` 产物为 `scc.app`；现有 POST_BUILD 只显式带上 HLSLCross 与 DXC，还须部署插件、CoreEditor 及传递依赖，核验架构、rpath、签名和实际加载路径。
- **E-4**：`T3DShaderCompiler.cpp` 现把 `snippet.model` 传入 `tgt.version`，经 `T3DSpirvCrossDriver.cpp` 写入 `mslOpts.msl_version`。`#pragma target 4.0` 的 `40` 不是 MSL 版本。独立选择设备/SDK 支持的 MSL 版本，按 SPIRV-Cross `make_msl_version` 编码（如 2.1 为 `20100`）或明确留空使用已核实的默认值；记录平台、最终版本和入口，非法值失败，不改其他语言。
- **E-11 → E-5c**：`T3DShaderCross.cpp` 用 `kReadTruncate` 保存新对象，不会增量追加；当前只反射 active 变体并 `copyReflectionParamsFrom` 给其他语言，缺 active 还会跳过。先在全新临时目录单目标生成、反序列化并逐 Pass/阶段/关键字核验 MSL 自身反射；检查打开、保存、退出码及产物，不能只看进程返回。合并须从只读原包构造新副本，保留 UUID、元数据、原语言源码及反射，按键比对后再验加载；同键冲突即停。两个平台同为 `kMSL`，分包。禁止直接写 `assets/`、覆盖已有 `.tshader`、运行原地同步目标或向已签名 App 手工塞库。内置、Editor、`assets/samples/meshes` 与 `assets/samples/ui` 分别确认来源及部署。
- **E-9 / E-10**：`tiny3d_setup_macos_sample` 不会自动部署 RmlUi 全部依赖；确认配置注册 `T3DRmlUi`、部署 `rmlui_core` 与 UI 资源，`T3DRmlUiSystem.cpp` 的窗口模板白名单须按 Metal 实际 stencil 能力放行。其他样例缺资源或部署规则另报 E-10，不借 E-5a 改包。

## 4. 独立构建与四层验收

实施后在仓库根沿用总纲 §2 同一 Bash 会话和验证环境。`MetalRHIProbe.app` 是 01 计划新增的 `Metal/Tests` 目标，本篇增加 `reflection` 直调 RHI 用例。先执行不依赖外部烘焙的部分：

```bash
(
  set -e
  metal_build MetalRenderer MetalRHIProbe
  metal_run MetalRHIProbe reflection
  for app in TextureApp DirectionalLightApp PointLightApp SpotLightApp LightApp SkeletalAnimationApp; do
    metal_build "$app"
    metal_run "$app"
  done
)
```

单独构建 Console。`Core/CMakeLists.txt` 在桌面平台添加 `T3DCoreEditor`，顶层 CMake 则按 Editor 开关为其挂接反射生成任务，故这里同时开启 Tools 和 Editor。若配置被外部工程阻断，单列阻塞。

```bash
cmake -S source -B "$METAL_BUILD" -DTINY3D_BUILD_TOOLS=ON -DTINY3D_BUILD_EDITOR=ON &&
metal_build MetalRendererConsole
```

仅在 E-3、E-4、E-11 落实后再运行 `scc`；输入用绝对路径，输出目录每次新建：

```bash
(
  set -e
  metal_build MetalRendererConsole FileSystemArchiveEditor ShaderCrossCompiler
  out="$(mktemp -d "${TMPDIR:-/tmp}/tiny3d-msl.XXXXXX")"
  printf '临时产物：%s\n' "$out"
  src="$out/input"
  mkdir "$src"
  cp "$PWD"/assets/editor/builtin/shaders/*.{shader,cginc} "$src/"
  test -x "$METAL_BIN/scc.app/Contents/MacOS/scc"
  for name in Tiny3DStandard RmlUI-Color RmlUI-Texture; do
    mkdir "$out/$name"
    metal_run scc "$src/$name.shader" -i "$src" -t msl_macos -o "$out/$name"
    test -s "$out/$name/$name.tshader"
  done
)
```

E-5c、E-9 及必要的 E-10 获批并将验证副本打入测试包后，再复测 02 的 UI 路径：

```bash
cmake -S source -B "$METAL_BUILD" -DTINY3D_BUILD_RMLUI=ON &&
metal_build ResourceApp T3DRmlUi RmlUiApp &&
metal_run ResourceApp &&
metal_run RmlUiApp
```

1. **构建**：分组记录目标、Bundle 与依赖；确认 Console 无 Metal 链接，实际运行的是本次产物。
2. **启动**：Runtime 为 Metal、工具为 MetalRendererConsole，日志含真实设备或无头上下文、`kMSL`、输入与输出路径；UI 需出现 `UISystem` 注册成功。
3. **功能命中**：探针直调两种反射入口和真实 VS/PS 绘制，覆盖错位纹理/采样器槽、嵌套数组、矩阵、packed 与非法槽/坏入口。记录成功比较数、预期拒绝数及 draw 数。工具产物回载后逐项与运行时交叉校验，确认资源样例加载新包而非旧缓存。
4. **结果**：正负例均命中、比较数与绘制数非零且无差异，输出 `CASE reflection PASS`；否则 `CASE reflection FAIL` 并非零退出。核对单/多贴图、光照、蒙皮动画，以及 `RmlUI-Color`/`RmlUI-Texture` 的 Stencil、Scissor、点击响应。保存日志与帧捕获；无 Validation 错误。零执行、回退、SKIP 均不能 PASS，外部阻塞不能由探针代签。

## 5. 执行勾选清单

- [ ] `P0-7b`：基础反射扩展、运行时重定位、Debug PSO 对照和 `reflection` 正负例通过。
- [ ] `P3-2`：无头插件独立构建、加载与反射，无 Core 修改。
- [ ] `P0-13b`：E-5a 六个样例真实绘制并核对输出。
- [ ] 待批工具链：版本、插件、临时产物回载、变体与原包无损比对通过。
- [ ] 待批部署：14-ResourceApp、21-RmlUiApp 四层复测通过，留存审批与验收证据。
