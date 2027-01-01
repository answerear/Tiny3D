# ED-18 设计与实现计划：核心资产创建与资产 Inspector

> 状态：待实施。首期交付 Material、Shader、UI Document 创建，以及材质编辑、纹理导入设置、网格和文本预览。Render Texture 尚无本任务验证过的读写方案，保留禁用并说明原因。
> 协同：ED-01 命令、ED-09 资产选择与文件操作、ED-10 脏文档、ED-17 后台任务；[ED-19](ED-19-Editor-Asset-Import-And-Reimport-Pipeline-Design-todo.md) 负责导入、编译与产物提交。

## 1. 现有能力和改动边界

- `source/Editor/TinyEditor/UIMainWindow.cpp` 中 Material、Render Texture、Properties 仍是禁用项，`ID_MENU_ITEM_SHADER` 是子菜单容器。`UIInspectorWindow.cpp` 监听 `kEvtGameObjectSelected`，没有资产编辑会话。需要接线和文档生命周期管理，不能只加绘制控件。
- `source/Core/Source/Resource/T3DMaterialManager.cpp` 已有 `createMaterial`、`loadMaterial` 和 `saveMaterial`。`T3DMaterial.h` 的 Shader、ConstantValues、SamplerValues、BlendConstant 有反射访问器，但切换关键字、改变运行时参数并不代表这些值会完整写回。先做第 4 节的保存验证，再开放对应编辑项。
- `source/Plugins/Archive/MetaFileSystem/Source/T3DMetaFSMonitor.cpp` 自动创建 `.shader.meta` 时调用 `MetaShaderLab::create(UUID::generate(), UUID::INVALID)`。第一项是源资产 UUID，第二项是编译产物 `shaderUUID`，监控器不会为后者分配有效值。

## 2. 入口、选择和文档

按 ED-01 方式 A，Material、Shader、UI Document 三个菜单项分别关联 `ID_CMD_ASSET_CREATE_MATERIAL`、`ID_CMD_ASSET_CREATE_SHADER`、`ID_CMD_ASSET_CREATE_UI_DOCUMENT`，Properties 关联 `ID_CMD_ASSET_PROPERTIES`。下文 `ID_MENU_ITEM_*` 只标识控件。`UIMainWindow`、`UIProjectWindow` 和 Inspector 复用同一命令与启用条件，不为右键菜单、工具栏 `+` 或快捷键另写业务回调：

- `Assets → Create → Material`（`ID_MENU_ITEM_MATERIAL`）、`Shader`（`ID_MENU_ITEM_SHADER`，按 ED-03 将空子菜单改为普通命令）、`UI Document`（新增 `ID_MENU_ITEM_UI_DOCUMENT`）：工程打开、处于编辑态、目标是可写 `Assets/` 文件夹且没有冲突任务时启用。按 ED-09 规则为整组资源及 `.meta` 去重，禁止覆盖已有文件。模板不可用时禁用相应命令。
- `Assets → Properties`（`ID_MENU_ITEM_PROPERTIES`，`Alt+P`）聚焦当前资产。Project 单击和创建成功后的自动选择使用同一选择事件。只读内置资源允许查看，禁止原地修改。
- 复用 ED-22 `SelectionManager` 与 ED-09 的资产选择，`UIInspectorWindow` 订阅其变更，不另建选集。若需在 `EditorEventDefine.h` 增加 `kEvtAssetSelected`，仅作通知，传工程代次、资产 UUID 和工程相对路径；文件夹按路径处理。Inspector 的目标为无、GameObject 或资产，按最新选择切换。资产树重建后重新解析引用，删除或切换工程时清理失效选择，不跨帧或跨线程保留 `AssetNode*`。
- `AssetInspectors/IAssetInspector` 按 Meta 类型分派；通用文件可再按扩展名选择预览器。编辑中的材质、纹理设置草稿交给 ED-10 `EditorDocumentManager`，以工程和资产 UUID 区分，切换选择不丢修改。`Save`、`Revert`、保存当前文档、关闭工程及外部覆盖都走同一脏文档检查；不在 Inspector 截获 `Ctrl+S`，也不在失焦时自动覆盖磁盘。

## 3. 创建与 Shader 标识

### 3.1 Material

`ProjectManager` 拟新增创建入口。解析 `Temp/builtin` 中有效的默认 ShaderLab 及其 `Temp/shaders` 编译结果，确认当前后端可加载，再通过 `T3D_MATERIAL_MGR.createMaterial` 创建独立材质。使用不与缓存冲突的名称和新 UUID，按 Shader 声明初始化实际可保存的默认值，不硬编码不存在的属性。按第 4 节写出 `New Material.tmat` 和 UUID 一致的 `.tmat.meta`；缺少默认 Shader、保存或校验失败时不留下半成品。

### 3.2 Shader

创建、外部导入、监控发现新源、打开旧工程补齐和手动重编译共用一条准备路径。模板至少包含 Properties、SubShader、Pass 和可编译的顶点/片元入口。

1. 以规范化源路径串行处理，读回已有 `.shader.meta`。新源分配独立的源 UUID 和 `shaderUUID`；已有合法值原样复用。若只有 `shaderUUID` 为 `UUID::INVALID`，先查已登记的产物归属，无歧义时恢复原值，否则仅对确认为未分配的源调用 `setShaderUUID(UUID::generate())`。元数据损坏、历史映射不明或重复 UUID 均报冲突，不静默换号。
2. **先持久化并回读 `.shader.meta`，再编译。** 新建事务先在隔离目录写入，随源文件一起提交；已落盘的源补齐后再触发编译。监控事件与显式操作按同一源合并，避免二次分配。重命名时随源移动 `.meta`，重编译不改变任一 UUID。
3. `ProjectManager::compileShader` 当前按编辑器后端拼命令行。改由 ED-19 共享编译任务执行 `scc <源> -t <csv> -o <暂存目录> -u <shaderUUID>`，交给 ED-17 `EditorTaskManager` 和 ED-00 拟新增的 `Process::start(ProcessStartInfo)`（argv、工作目录、输出捕获、取消）。编辑预览至少覆盖当前后端；发布由 [ED-20](ED-20-Editor-Project-Settings-And-Build-Run-Design-todo.md) 按发布后端重新校验语言。
4. 检查 `.tshader` 和 `.tshader.meta` 的 UUID 均为 `shaderUUID`，检查变体与输出归属，再发布到 `Temp/shaders`。失败保留上次可用产物，未编译成功的新源不得作为可用 Shader。选择 `.shader` 时保留其逻辑引用，解析到编译 UUID 验证加载；已有直接引用 `.tshader` 的材质不得因打开和保存被重写。验证 MetaFS 重定向及 BundleBuilder 写出的别名均能解析。

### 3.3 UI Document

用同一去重基名生成 `.rml`、`.rcss` 及各自的 `.meta`，布局相对引用实际生成的样式文件。整组验证成功才刷新和选中布局。创建不改场景，不依赖运行时后端；参见 [ED-16](ED-16-Editor-GameObject-Create-Menu-Design-todo.md) 与 [UI 接口约定](../UI-System-Interface-Design-todo.md)。场景画布经反射配置；业务使用 `UISystem::createCanvas` 和 `UICanvas::loadDocument`，创建器不操作 DOM。

## 4. 材质编辑与保存验证（首期门槛）

`MaterialAssetInspector` 通过有效 Archive 和 UUID 加载材质，显示名称、路径、UUID、Shader 及保存状态。按实际 Properties 绘制 Integer、Float、Range、Color、Vector 和纹理槽，限制采样器维度和允许拖入的资源类型。切换 Shader 时重新初始化技术实例，按名称和类型迁移兼容参数，提示将丢失的值。不能只写 `setShaderUUID`。RenderQueue、Keywords 等未验证可持久化的项先只读。

1. **建立基线。** 记录最近一次成功保存的深拷贝和文件版本。预览可修改活动实例，但不得污染基线；`Revert` 应恢复材质参数、纹理绑定和所有引用处的显示。`Material` 部分 setter 只更新已存在的值表项，需验证新覆盖值也进入可序列化表，不能以视口变化判成功。
2. **验证写入。** 新建使用 `saveMaterial(archive, filename, material)`，已有资源验证 `saveMaterial(archive, material)` 所需的 UUID 映射及 Archive 写权限。`ResourceManager::save` 的文件名重载会改资源文件名和查找表；暂存写入应隔离映射与活动对象，不能把活动实例重定向到临时文件。若当前 API 无法隔离，先补最小写出路径并验证，不直接截断原文件。
3. **独立回读。** 检查返回码、文件及 `.meta`，绕开缓存反序列化并用新加载上下文验证。对比材质 UUID、Shader 引用、常量名称/类型/值、采样器纹理 UUID、混合常量和未编辑字段；实际绑定纹理、加载 Shader 并渲染。任何字段未能往返都阻止提交或禁用对应编辑，不能清脏。
4. **提交与刷新。** 复核磁盘版本；ED-19 管理的伴生材质保存后应标记为用户修改，不能被下次重导无提示覆盖。按组替换文件并保留回滚副本，失败恢复原件并保留草稿。成功才更新基线与 ED-10 状态。由 ED-11 合并自写事件，帧末刷新资产索引；确需刷新已加载资源时走 [Core 热重载计划](../core/Core-Resource-Hot-Reload-todo.md) 拟新增的 `ResourceManager::reloadResource(uuid)`。接口未落地或刷新失败时明确提示需重新加载，不把磁盘保存与内存刷新混为一项结果。

## 5. 其余 Inspector 与接线

- `TextureAssetInspector`：显示通道、尺寸、格式、mip 层数。编辑 `MetaTexture::getImportSettings()` 的副本，按 `TextureImportType::kDefault / kUI / kNormalMap` 和 `GenerateMipmaps`、`PremultipliedAlpha`、`FlipY`、`MaxSize`、`Compression`、`sRGB`、`Sampler` 映射工具实际支持的设置。`Apply & Reimport` 把草稿交给 ED-19，源缺失时重新定位或取消，不能先改正式 `.meta`。模型伴生纹理按归属处理，不冒充独立源图。
- `MeshAssetInspector`：只读展示 SubMesh、顶点布局、三角形、包围盒及能解析的骨骼/动画；重导跳到所属导入记录，实例化走场景命令。
- `ShaderAndTextAssetInspector`：展示源和产物 UUID、实际语言、LOD、属性及诊断，编译按钮定位源文件。`.rml`、`.rcss`、`.h`、`.cpp` 限量预览并经 ED-00 打开外部编辑器；`.tprefab` 显示摘要，实例化与打开交 ED-22。
- 在 `source/Editor/TinyEditor/` 接入上述 `AssetInspectors/`、`UIInspectorWindow`、`UIProjectWindow`、`UIMainWindow`、`EditorEventDefine.h`、`ProjectManager` 和 `CMakeLists.txt`。所有选择、预览及结果应用在主线程执行。

## 6. 验收

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorAssetInspectorTests`（置于 `source/Tests/EditorAssetInspector/`），重点验证 §4 材质保存与独立绕缓存回读往返校验（UUID、Shader、ConstantValues、SamplerValues、BlendConstant）、`.shader.meta` 双 UUID 分配与保号、以及 `.rml`/`.rcss` 成组去重生成；同步回归 `EditorUndoRedoTests`、`CoreResourceHotReloadTests` 与 `UIContractTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorAssetInspectorTests EditorUndoRedoTests UIContractTests
     .\source\bin\Windows\Debug\EditorAssetInspectorTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\UIContractTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（涉及在 `Assets/` 下创建与修改资产，使用副本）**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify`（并在副本 `Assets/` 放 1 张测试贴图和 1 个测试 `.tmesh`/`.tprefab` 样本），启动编辑器逐项验证第 1–5 项（连续创建 Material/Shader/UI Document、双物体共享材质编辑/Revert/Save/重开及只读冲突恢复）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```

### 6.2 验收场景清单

1. 从菜单、右键、`+` 连续创建同名资产，检查整组去重、自动选中和只读限制；切换 Hierarchy/Project、刷新树、删除目标后无悬空引用，脏草稿可找回。
2. 两个物体引用同一材质，修改颜色、数值、纹理和 Shader，分别测试 Revert、保存、清空缓存后重开工程和独立包加载。验证 UUID、值表、引用及画面；注入只读目录、回读不一致、外部修改，原件可恢复且文档仍脏。
3. 新建、外部拷入和已有 `INVALID` 的 Shader 均能持久化两种 UUID；重启、改名、重编译不换号。模拟同名输出、编译失败和缺失语言，不能覆盖其他 Shader 或上次正确产物。
4. 纹理改 Normal Map 后重导，检查 `.ttex`、`.meta`、清单和材质引用一致；取消或源丢失不改变任何正式文件。网格、文本和 Prefab 按类型展示。
5. 连建两组 UI Document，检查样式引用、无后端时的文本预览和场景未被修改。
