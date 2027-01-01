# ED-24 设计与实现计划：专业诊断与资产治理面板（引用查找 / Lighting / Profiler / Animation）

> **对应任务**：`ED-24`（P2 专业级引擎诊断与内容治理工具集，按需分阶段独立落地）  
> **覆盖缺失菜单项**：
> - `Assets -> Find References In Scene`（`ID_MENU_ITEM_FIND_REFERENCES_IN_SCENE`）
> - `Assets -> Find References In Project`（`ID_MENU_ITEM_FIND_REFERENCES_IN_PROJECT`）
> - `Assets -> Select Dependencies`（`ID_MENU_ITEM_SELECT_DEPENDENCIES`）
> - `Window -> Rendering -> Lighting`（`ID_MENU_ITEM_RENDERING_LIGHTING`）
> - `Window -> Analysis -> Profiler`（`ID_MENU_ITEM_ANALYSIS_PROFILER`）
> - `Window -> Animation -> Animation`（`ID_MENU_ITEM_ANIMATION_ANIMATION`）  
> **前置与协同**：ED-22 `SelectionManager` 先于场景定位和动画绑定交付；ED-13 提供共享统计快照与 Play 时钟；ED-10 `EditorDocumentManager` 管理文档生命周期，ED-17 `EditorTaskManager` 调度后台扫描。六个入口通过 ED-01 唯一的 `ImShortcutManager` 统一命令。
> **涉及模块**：`source/Editor/TinyEditor/`（主体）、`source/Core/`（按需补充细项计时与动画预览接口，编辑器专用声明及实现使用 `T3D_EDITOR` 隔离）
> **预估工作量**：5.0 ~ 6.0 人日为基础面板估算；各格式精确解析器、细项埋点与动画状态恢复另行估算，可按依赖分阶段交付
> **文档状态**：待实施

---

按 ED-01 方式 A，上述 ID 只标识菜单控件。三个资产入口依次关联 `ID_CMD_ASSET_FIND_REFERENCES_IN_SCENE`、`ID_CMD_ASSET_FIND_REFERENCES_IN_PROJECT`、`ID_CMD_ASSET_SELECT_DEPENDENCIES`。三个窗口叶子项在相应面板实现时新增，分别关联 `ID_CMD_WINDOW_LIGHTING`、`ID_CMD_WINDOW_PROFILER`、`ID_CMD_WINDOW_ANIMATION`；父级 Popup 不分配命令。

## 1. 子模块一：资产引用与依赖分析（1.5 d）

对应菜单：`Assets -> Find References In Scene`、`Find References In Project`、`Select Dependencies`。  
资产既有 UUID 引用，也有路径引用。对象自身 UUID、组件 ID、层级或 Prefab 映射、普通文本和二进制载荷都可能包含相同值。**字节或字符串命中只产生候选，只有按字段语义解析并核对目标身份后才能生成引用边。**

### 1.1 核心服务：`AssetReferenceScanner`（`source/Editor/TinyEditor/AssetReferenceScanner.h/.cpp`）

1. **统一资产身份与字段规则**：
   - 主线程从 `PROJECT_MGR.getAssetRoot()` 与 `getBuiltinAssetRoot()` 建立只读索引，保留来源、有效 UUID、规范路径和类型。路径按对应加载器的基准目录、搜索根及大小写规则解析，处理相对路径、分隔符和别名；无 UUID 的文档使用来源与规范路径作为键。重名、歧义或丢失单列，不按文件名猜测。
   - 按类型与属性路径识别依赖，如 `Geometry.MeshUUID`、`Skybox.MaterialUUID`、`PrefabInstance.SourcePrefabUUID`、材质的 Shader 与纹理槽，以及画布 `Documents` 的字符串路径数组。支持嵌套结构和容器，保留索引/字段路径。排除资产及 `.meta` 自身标识、`GameObject` / `Component` 身份、`Children`、模板实例映射、无效 UUID 和解析后指向自身的边。普通 UUID 或字符串属性不能自动认定为资产槽。
2. **`Find References In Scene(target)`**：
   - 在主线程遍历当前打开的运行场景树，包含未激活物体和禁用组件，不扫描编辑器辅助节点。读取实际 RTTR 值，覆盖未保存的更改，不依赖磁盘场景内容。
   - 直接命中记录文档、物体和组件 UUID、类型及属性路径；间接引用沿已验证的依赖边展示完整链（如物体 → 材质 → 纹理），与直接命中分列。点击 `References` 条目时重新校验文档及对象，通过 ED-22 `SelectionManager` 定位并聚焦 Inspector。
3. **`Find References In Project(target)`**：
   - 明确范围为已保存的工程资产。经 ED-17 提交可取消任务，仅传索引、格式描述与文件路径快照，不在工作线程访问活动场景、插件 RTTR 对象或 UI。结果带工程/文档代次，主线程合并前检查版本；切工程、文件变更、取消或卸载后丢弃过期结果。
   - 对 `.tscene`、`.tprefab`、`.tmat`、`.tmesh`、`.tshader` 等按真实格式处理。JSON UUID 文本与 `T3DB` UUID 字节匹配只用于加速；路径引用或编码不同不能因未命中 UUID 而跳过。按格式版本及序列化字段解析 JSON 或二进制归档，再核对目标键与类型。需要引擎对象的验证移至主线程安全点，不为扫描实例化业务场景。
   - 将已验证的 `来源 → 目标` 边建立反向索引，展示来源文件、字段和链路，双击在 Project 定位。未支持格式、解析失败、缺失目标及未验证候选单列并标注覆盖不完整；不能把无结果当作可安全删除的证明。
4. **`Select Dependencies(assetNode)`**：
   - 沿正向边查找所选资产的直接或递归依赖，含可解析的内置资源。按规范资产键去重，起点预先加入 `visited`；用当前递归栈识别回边并标注循环，保留不同来源的边但不重复展开，不把起点列为自己的依赖。反查间接引用同样防环。
   - 在 `References / Dependencies` 面板按 Scenes / Prefabs / Materials / Textures / Meshes / Shaders / UI 文档等分组，区分直接、间接、循环和未解析条目；只允许对可解析目标跳转。

---

## 2. 子模块二：`Window -> Rendering -> Lighting` 环境光照面板（1.0 d）

对应菜单：`Window -> Rendering -> Lighting`（新增窗口 `UILightingWindow : public UIDockingWindow`）。

### 2.1 设计思路（零新资产格式，直接聚合场景真实光照组件）
`UILightingWindow` 聚合已存在的 `Skybox`、`AmbientLight`、`DirectionalLight` 和 `Camera`。多相机、多灯时明确当前编辑对象，选择不改变管线的光源顺序或主光规则。

- **Environment 区**：
  - **Skybox Material**：区分根节点全局槽与所选相机覆盖槽；仅 `kSkybox` 时使用，相机有效材质优先，否则回退根，再回退纯色。拖入 `.tmat` 后调用 `setMaterial()` 同步资源与 UUID；缺失时调用 ED-16 创建命令，禁止独立子节点。
  - **Ambient Light**：选择环境光并调整颜色、强度；不存在时提供 `[Create Ambient Light]`，多盏时提示当前前向管线后写覆盖前写。
  - **Sun Source**：选择 `DirectionalLight`，编辑颜色、漫反射与镜面强度。当前组件未暴露独立的主光指定或阴影开关，不提供无效控件。
- **Camera / Background 区**：调整所选相机的 `ClearColor` 与 `ClearFlags`。
- **Real-time Graphics Tier / Quality 快捷区**：
  - 展示 `RenderSettings` 的 `maxShaderLOD`、`enableDynamicBatch`、`useReversedZ`、`defaultTransparentMode`，修改跳转 ED-20 工程设置。区分启动配置、新相机默认值与当前相机实际状态，不把修改默认值描述成现有相机实时生效。
- 遵循 ED-13 编辑守卫，场景属性经 ED-02 `EditorPropertyHandle` 委托 `EditorEditService` 提交，由 ED-02 统一记录并报告 ED-10；工程配置不入场景 Undo。

---

## 3. 子模块三：`Window -> Analysis -> Profiler` 性能分析面板（1.5 d）

对应菜单：`Window -> Analysis -> Profiler`（新增窗口 `UIProfilerWindow : public UIDockingWindow`）。

### 3.1 数据采集架构：`EditorProfiler`（环形 300 帧采样历史）
- `EditorProfiler` 由 `EditorApp` 启停，复用 ED-13 Stats 的采样层。下帧开始、下一次 `cull` 前，按值复制 `Agent::getFrameTimingStats()`（`endFrame()` 才发布上一完整帧）和 `Agent::getRenderPipeline()->getFrameStats()`，按同一渲染帧号配对，不保存可变引用、不把上帧计时与当前绘制混合。仅在面板打开且 Record 时追加至 300 帧环形历史（约 5 秒 @ 60 FPS）：
  ```cpp
  struct FrameSample
  {
      uint64_t frameId {};
      FrameTimingStats timing {};
      RenderPipeline::FrameStats rendering {};
      bool hasRendering {false};  ///< 无有效管线样本时不显示陈旧计数
  };
  ```
- **原生口径**：`cpuFrameMs` 是 beginFrame 到 endFrame 的墙钟耗时；`beginFrameClearMs`、`mainUpdateMs`、`mainRecordMs`、`waitRHIMs` 是清理、更新、渲染录制和等待。更新含事件及 UI 系统，录制含剔除、回调和提交等。`rhiExecuteMs`、`rhiCommandCount` 是上一批 RHI 线程执行数据，不是 GPU 耗时或 DrawCall，可能与主线程重叠。
- **细项另计**：场景固定步/更新、`AnimationPlayerMgr` 蒙皮、管线 `render`、编辑器 ImGui 等独立时长需在对应实际调用边界增加可关闭的计时点，按帧和线程归档。不能从 `EditorApp` 外围时间戳拆出这些值，也不能把嵌套区间与父区间相加。GPU 时间仅在管线有可用 `getGPUProfiler()` 样本时单列，并标注延迟。
- **低开销**：Record 关闭后停止历史写入与可选细项采集，不关闭 ED-13 Stats 或伪造缺失指标。首帧、无有效管线、未启用 RHI 线程或未埋点的数据标 `N/A`，不参与统计。

### 3.2 界面布局
- **顶部工具栏**：`[Record]`（红点开关）、`[Pause / Resume]`、`[Clear]`、目标帧率参考线切换（`60 FPS / 16.67ms`、`30 FPS / 33.33ms`）；
- **上部折线/柱状图**（基于 `ImGui::GetWindowDrawList()` 自绘，无第三方绘图库依赖）：
  - X 轴 300 帧时间线，Y 轴毫秒耗时。主线程与 RHI 分轨，只有已证明互斥的同线程区间才堆叠；Pause 只冻结记录，不改变 ED-13 游戏暂停状态；
  - 鼠标点击任意一帧可冻结选中该帧查看详情；
- **下部选项卡详情区**：
  - **CPU Breakdown**：列出选中帧有效阶段耗时及窗口内 `Min / Avg / Max / P99`，标明有效样本数；
  - **Rendering**：展示自最近一次 `cull` 起的 `totalDrawCalls`、`shadowDrawCalls`、`forwardDrawCalls`、`dynamicBatchCount`、`batchedObjects`、`batchedVertices`、`batchedIndices`、`unbatchedObjects` 和 RHI 后端名。不是 Game 单相机数据；合批计数不能推算总三角形数或节省的 DrawCall；
  - **Resources / Memory**：资源数、场景对象数及内存摘要按可用接口低频采样，标明采样帧；无来源时隐藏或显示 `N/A`，不把当前值填入历史帧。

---

## 4. 子模块四：`Window -> Animation -> Animation` 骨骼动画预览与调试面板（1.5 d）

对应菜单：`Window -> Animation -> Animation`（新增窗口 `UIAnimationWindow : public UIDockingWindow`）。

### 4.1 引擎动画底座核验（`T3DAnimationPlayer.h` & `T3DAnimationPlayerMgr.h`）
- `SkinnedGeometry` 的 UUID 构造路径已创建绑定自身的 `AnimationPlayer`，默认构造路径可能为空。`onUpdate()` 调用 `updateAnimation()`，`Agent::endFrame()` 中 `AnimationPlayerMgr::update()` 对已登记播放器蒙皮并处理延迟移除。窗口不能再创建一个播放器写同一套骨骼，也不能自行重复调用上述更新。
- `getPrimaryClipState()` / `getTargetClipState()` 返回常量引用，可读 `elapsedMS`、`speed`、`weight`、`isLoop` 和 `getNormalizedTime()`。`ClipState::setNormalizedTime()` 不等于播放器已有可写 seek / 立即重采样 API；禁止 `const_cast` 或仅改界面副本。

### 4.2 面板核心功能（面向美术与程序的动画检视与 CrossFade 调试器）
1. **自动绑定选中目标**：
   - 依赖 ED-22 `SelectionManager` 的活动对象及选择变更通知。以文档和对象/组件 UUID 重取目标，优先自身，再查子孙；多目标明确选择一个。无组件、播放器、骨骼或片段时说明原因并禁用预览。Play（含暂停）只读观察，不能绕过 ED-13 单步。
2. **编辑态离线预览播放（无需进 Play 态！）**：
   - 预览会话只借用 `getAnimationPlayer()`。开始前记录骨骼局部 TRS、混合时长、蒙皮模式等原状态，若已有非预览播放（含暂停）或无法完整恢复，首版只读，不能停止或接管原播放。由组件统一发起和跟踪播放 ID，窗口仅提交控制请求，编辑态使用未缩放时间。
   - **控制条**：Play / Pause / Stop、Loop、Speed（`0.1x ~ 3.0x`）。速度、定位与暂停定格需新增受控预览接口：在组件原更新点消费请求，按片段时长夹取，回拖时重置游标，在 `dt=0` 下重采样一次并重设时间基线，仍由帧末统一蒙皮。接口就绪前禁用对应控件。
   - **恢复与清理**：停止、切换选择、关窗、切场景、热重载、ED-10 保存或进入 Play 前，在对象仍有效时结束会话；仅停止本会话的播放 ID，恢复原姿势与配置，刷新蒙皮并确认延迟移除完成后再复用或释放目标。原姿势不一定是 Bind Pose；重置绑定姿势仅为显式预览操作。无法安全恢复时阻止保存/切换并报告，不写 Undo、脏标记或序列化临时姿势。
3. **片段列表与 CrossFade 混合测试**：
   - 按 `AnimationPlayer::findClip` 的实际来源，列出当前 `SkinnedMesh → getSkeletalAnimation() → getAnimationClips()` 的可用片段；不假定工程内任意 `.tani` 可直接播放。
   - 保留 `CrossFade Duration (ms)`（默认 `250ms`）和 `[CrossFade To Selected]`，通过组件预览接口设置 `setBlendDuration()`、调用 `playClip(..., isBlending=true, ...)` 并同步组件及会话播放 ID；已有主轨且目标不同时才混合。以 `getBlendAlpha()` 展示过渡，不把轨道 `weight` 当成混合进度。
4. **骨骼层级只读树**：可选展开查看当前 `Skeleton` 的 `Bone` 列表、骨骼总数（对比 `T3D_MAX_SKIN_BONES`）及每根骨骼当前实时采样局部 `TRS`。

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/AssetReferenceScanner.h` / `.cpp` | 新增 | UUID / 路径索引、字段验证、ED-17 后台扫描与防环依赖树 |
| `source/Editor/TinyEditor/UIReferencesWindow.h` / `.cpp` | 新增 | 引用与依赖结果展示面板 |
| `source/Editor/TinyEditor/UILightingWindow.h` / `.cpp` | 新增 | `Window -> Rendering -> Lighting` 环境光照聚合面板 |
| `source/Editor/TinyEditor/EditorProfiler.h` / `.cpp` & `UIProfilerWindow.h` / `.cpp` | 新增 | 300 帧环形采样器与 `Window -> Analysis -> Profiler` 面板 |
| `source/Editor/TinyEditor/UIAnimationWindow.h` / `.cpp` | 新增 | `Window -> Animation -> Animation` 动画预览、时间轴拖拽与 CrossFade 调试面板 |
| `source/Editor/TinyEditor/UIMainWindow.h` / `.cpp` | 修改 | 接通 3 个 `Assets` 引用菜单与 3 个 `Window` 专业面板入口 |
| `source/Editor/TinyEditor/EditorApp.h` / `.cpp` & `CMakeLists.txt` | 修改 | 管理 `EditorProfiler` 生命周期、ED-13 共享快照与构建列表 |
| `source/Core/{Include,Source}/Component/T3DSkinnedGeometry.*`、`Animation/T3DAnimationPlayer.*` | 配套修改 | 受控预览、定位重采样、播放 ID 同步与恢复 |
| Core 场景调度、动画管理器、管线及 TinyEditor 绘制边界 | 可选修改 | 按需增加独立细项计时，不替换现有帧统计 |

---

## 6. 验收测试清单

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorDiagnosticsTests`（置于 `source/Tests/EditorDiagnostics/`），覆盖 `AssetReferenceScanner` 的 JSON/T3DB/路径解析、排除 `.meta` 与伪 UUID、循环引用（A→B→A、A→A）防环终止（V1、V1a、V2）、`EditorProfiler` 300 帧环形缓冲与分轨统计（V4），以及 `SkinnedGeometry`/`AnimationPlayer` 受控预览防双更新与非 Bind Pose 恢复（V5、V5a）；同步回归 `EditorUndoRedoTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorDiagnosticsTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\EditorDiagnosticsTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 打开 `D:\private\TestProj` 直接实测 V1–V4（`SimpleScene.tscene` 已有 `Camera`+`Skybox`、`Ambient Light`、`Directional Light`，可直接验收 Lighting、Profiler 与未保存引用反查）；
   - 验证 V5 / V5a（骨骼动画预览与 CrossFade）时，可在 `D:\private\TestProj_Verify` 副本 `Assets/` 中放入含骨骼与多动画片段的样本（如仓库 FBX/骨骼测试样本经 `mconv` 转换的 `.tmesh`/`.tskel`/`.tani`）进行实机验收：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 6.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 修改尚未保存的材质引用，分别执行场景与工程反查；测试 JSON、T3DB、禁用组件、相对路径 `Documents` | 场景按内存、工程按磁盘；已验证的直接/间接引用可定位到字段，路径引用不依赖 UUID 命中 |
| **V1a** | 在自身 `.meta`、实例映射、普通字符串和二进制载荷中放同一 UUID，另设损坏文件、歧义路径 | 不生成伪引用；列明未解析原因，取消或切工程不回填旧结果 |
| **V2** | 测试 A→B→A、A→A、多条路径共用内置资产及丢失引用 | 正反查均终止，排除自身、共享目标去重且保留来源链，循环与未解析项可辨识 |
| **V3** | Lighting 更换根及相机 Skybox 材质、切清屏模式并调整环境光 | 遵循相机覆盖与回退规则，场景修改可撤销；不修改工程默认值或无关相机 |
| **V4** | 录制超过 300 帧并与 ED-13 同帧快照对照，暂停 Record，切换 RHI 线程与可选计时 | 最近 300 帧按值保留，计时与管线字段一致；不叠加跨线程时间，缺失项为 `N/A`，停止记录不暂停游戏或 Stats |
| **V5** | 编辑态预览、暂停回拖、调速、CrossFade，统计单个目标的更新和蒙皮次数 | 同一组件只使用原播放器，每帧最多一次推进及一次蒙皮，回拖准确且恢复无跳帧，播放 ID 一致 |
| **V5a** | 从非 Bind Pose 开始预览，依次测试换选、关窗、保存、重载、进入 Play；再选已有播放或空播放器的对象 | 原姿势与配置恢复，无滞留播放器、脏标记或撤销记录；已有播放不受干扰，空目标安全禁用，Play 只读 |
