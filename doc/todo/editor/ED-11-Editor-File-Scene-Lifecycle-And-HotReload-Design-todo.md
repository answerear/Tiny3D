# ED-11 设计与实现计划：File 场景生命周期、Save Dialog 与资源热重载

> **对应任务**：`ED-11`，待实施。下文区分源码现状与拟议契约。
>
> **依赖**：ED-00 平台对话框、ED-01 `ImShortcutManager`、ED-02 文档 Undo、ED-09 文件事务、ED-22 阶段 A 选择服务、ED-10 `EditorDocumentManager`、ED-17 `EditorTaskManager`。
>
> **恢复分工**：ED-10 管回退点，TinyEditor 复用 [ED-02 快照与恢复计划](ED-02-Editor-Undo-Redo-System-Design-todo.md)。Core 提供[精确对象操作与生命周期](../core/Core-Editor-Object-Lifecycle-todo.md)、[资源热重载](../core/Core-Resource-Hot-Reload-todo.md)和 [Prefab 模式生命周期](../core/Core-Prefab-Mode-Lifecycle-todo.md)。
>
> **覆盖缺失菜单项**：
> - `File -> New Scene`（`ID_MENU_ITEM_NEW_SCENE`，`Ctrl+N`）
> - `File -> Open Scene`（`ID_MENU_ITEM_OPEN_SCENE`，`Ctrl+O`）
> - `File -> Open Recent Scene`（`ID_MENU_ITEM_OPEN_RECENT_SCENE` 动态子菜单）
> - `File -> Save As...`（`ID_MENU_ITEM_SAVE_AS`，`Ctrl+Shift+S`）
> - `Assets -> Create -> Scene`（`ID_MENU_ITEM_SCENE`）
> - 修正 `File -> Save`（`ID_MENU_ITEM_SAVE`，`Ctrl+S`）、Play/Stop、插件热更和工程关闭路径。

---

## 1. 现状分析与源码核验

1. **`ImOpenFileDialog` 缺“另存为”且存在路径编码隐患**（`source/Editor/TinyImGui/Source/ImOpenFileDialog.cpp`）：
   - 仅有 `openExplorerFolderDialog()` 与 `openExplorerFileDialog()`，**缺少 `saveExplorerFileDialog()`**；
   - Windows 分支用 `GetOpenFileName` 与固定 `char szFile[260]`，初始目录由空路径推导；非 ASCII 和长路径存在风险，调用端无法指定 `Assets/Scenes/`。macOS 和 Linux 分支为空。
2. `TinyEditor/ProjectManager.cpp` 的 `createSimpleScene` 会落盘并写 `StartupSceneUUID`，不能直接用于 New 或 Create Asset。`loadStartupScene` 按启动 UUID 加载、挂根、绑 RT；`Scene::onPostInit` 在编辑器构建会设置 runtime 指针。`EditorSceneImpl::update` 遍历宿主树，单改指针不能替代挂根。
3. `UIMainWindow::onMenuItemEnabledSave` 只看 `isProjectModified()`。`ProjectManager::saveProject()` 在场景 dirty 分支先保存 runtime 场景，再尝试退出 Prefab，未传播退出错误；既可能覆写 Play 数据，又可能错存临时场景。`PlayModeController::reloadGamePlugin` 先卸空 runtime，随后 `reloadScene()` 会错误回退到启动场景。
4. `MetaFSMonitor::onFileChanged` 负责文件和映射处理，`ProjectManager::update()` 目前只做 `AssetNode::GC()`；`refreshAssets()` 重建资产树，并不替换已加载资源。`ResourceManager` 只提供缓存查询与常规装卸，热重载需补 Core 能力。

---

## 2. 系统文件对话框接入（直接复用 `ED-00` `T3D_FILE_DIALOG`）

按 [ED-00 平台接口设计](../platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md) 接入，以下为目标调用示例，两个对话框分别由对应命令触发。

`TinyEditor` 无需编写任何平台宏，也不再传递 Windows 专属的双 `\0` 过滤串，直接通过结构化 `FileDialogOptions` 调用 `T3D_FILE_DIALOG`：

```cpp
// 打开场景对话框示例
FileDialogOptions opts;
opts.title      = STR(TXT_OPEN_SCENE);
opts.initialDir = PROJECT_MGR.getAssetsPath() + Dir::getNativeSeparator() + "Scenes";
opts.filters    = { { "Tiny3D Scene", "*.tscene" } };
String selectedPath = T3D_FILE_DIALOG.openFile(opts);

// 另存为场景对话框示例
FileDialogOptions saveOpts;
saveOpts.title       = STR(TXT_SAVE_AS);
saveOpts.initialDir  = PROJECT_MGR.getAssetsPath() + Dir::getNativeSeparator() + "Scenes";
saveOpts.defaultName = "Untitled.tscene";
saveOpts.defaultExt  = "tscene";
saveOpts.filters     = { { "Tiny3D Scene", "*.tscene" } };
String targetPath = T3D_FILE_DIALOG.saveFile(saveOpts);
```

平台负责 UTF-8、默认扩展名、覆盖提示与保持 CWD。空结果中止后续操作；平台确认覆盖不等于编辑器同意替换另一资产。`Scenes/` 尚不存在时初始目录回退到 `Assets/`，只在提交写入时创建目录。

---

## 3. `ProjectManager` 场景生命周期设计与安全红线

### 3.1 文档归属与入口（拟议）

ED-10 `EditorDocumentManager` 唯一维护工程代次、文档 ID/类型、当前编辑场景资产 UUID、Assets 相对路径、未命名标志、dirty/保存点、外部版本与恢复记录。未命名也有稳定的文档 ID，内存场景 UUID 不代表有可读档案。`ProjectManager` 只提供操作与兼容查询，不能再以路径字段、全局 dirty 或 `StartupSceneUUID` 另建真源。Undo 由 ED-02 按文档切栈；标题、`isSceneModified()`、`kEvtModifyScene` 为投影，不反向覆盖其他文档。

```cpp
// ProjectManager.h 拟议；查询代理到主场景文档
String getCurrentScenePath() const;
bool isUntitledScene() const;

/// 新建未命名默认场景（含 SceneRoot、Main Camera、Directional Light）
TResult newScene();

/// 打开工程 Assets/ 下的相对路径场景（如 "Scenes/Level01.tscene"）
TResult openScene(const String &relativeScenePath);

/// 仅保存有落盘身份的编辑场景；未命名由命令层先转 Save As
TResult saveCurrentScene();

/// 创建独立资产，验证后才切换活动文档
TResult saveSceneAs(const String &newRelativeScenePath);

/// Assets -> Create -> Scene：只创建，不切换文档
TResult createSceneAsset(const SelectionKey &parentFolder, const String &name);
```

命令层负责对话框、守卫和投递；上面 `TResult` 表示实际执行结果。ED-17 `EditorTaskManager` 管理排队、互斥、取消及完成通知；后台只传值数据，主线程通过 `T3D_AGENT.postFrameEndTask` 提交。排队成功不代表保存成功，不跨帧捕获 `AssetNode*`、UI 节点或场景裸指针。

### 3.2 先守卫文档，再允许破坏性操作

New/Open/Recent、ED-09 双击、重新载入、关闭/切换工程和退出统一经过 ED-10。`guardUnsavedScene` 仅作为 UI 适配器，记录原操作及文档版本，避免双弹窗或回调重入。目标选择取消或同资产普通 Open 直接结束，显式 Reload 才按重载处理。

- `dirty || untitled` 就提示；新场景自创建起即 `Untitled*`，即使 Undo 为空或退回初始位置也不能丢失首次保存提示。
- Save：按活动文档路由。普通场景保存到原 UUID，未命名必须走 Save As；Prefab 用 ED-22 的 `savePrefabMode()`。成功后重新读取文档身份与版本再继续。取消、写失败、外部冲突未解或期间又编辑都不能继续原操作。
- Don't Save：只授权本次成功切换后丢弃，预检或切换失败仍保留工作副本。Cancel：结束操作。关闭工程涉及多个文档时由 ED-10 逐项决策，任一未通过不能提前销毁另一个。
- Play、插件替换依赖磁盘还原，必须有最新可读保存版本；未命名或 dirty 只允许保存成功或中止，不提供丢弃后继续。

### 3.3 切换事务：预检、帧末提交、失败恢复

1. **预检不动现场**。检查工程/文档代次、模式与锁，校验路径、文件可读、场景类型、文件内 UUID 与 `.meta`、档案双向映射、格式和所需组件类型；New 校验默认模板。只读检查不直接 `loadScene`：缓存可能命中旧对象，`Scene::onPostInit` 和对象注册会影响宿主。同 UUID 不允许两棵活树并存。
2. **准备回退点**。守卫通过后冻结修改，在主线程帧末复核版本和目标指纹。由 ED-10 保存旧文档身份、未保存内容快照（含未命名与选择放弃的修改）、Undo 游标/保存点、选集/锁定 UUID、相机视图、宿主与挂载关系。快照不可恢复则中止；不能只保留 `ScenePtr`，`Scene::onUnload` 会销毁根。此时不清旧栈、不写 Recent。
3. **解除引用与卸载**。确认 `T3D_SCENE_MGR.getCurrentScene()` 是编辑器宿主。同步解除 Inspector、Hierarchy `userData`、Gizmo 和选集引用（兼容 `kEvtGameObjectSelected(nullptr)`、`kEvtOpenScene(nullptr)`）。旧 runtime 根 `getRootTransform()->removeFromParent()`，保留明确的旧 `ScenePtr` 调用 `T3D_SCENE_MGR.unloadScene(oldScene)` 并检查结果，解除 `EDITOR_SCENE.setRuntimeScene(nullptr)`；按 `GameObject::destroyComponents()` → `GameObject::destroyGameObjects()` 排空，确认缓存、UUID 注册已释放再建新对象。不得卸掉宿主。
4. **建立并验证目标**。按核验过的 UUID `T3D_ASSET_MGR.loadScene(uuid)`，或以唯一临时名创建、初始化并注册默认根/相机/方向光。验证场景身份、根和对象表；显式恢复 `currentScene` 为宿主，`EDITOR_SCENE.setRuntimeScene(scene)`，将脱离父节点的目标根通过 `EDITOR_SCENE.getRuntimeRootTransform()->addChild(scene->getRootTransform())` 挂一次；校验唯一父子关系，再 `EDITOR_SCENE.bindGameRenderTarget()`。RT 未就绪期间禁止提交空目标相机；不能只依赖反序列化副作用。
5. **发布**。全部通过才切换 ED-10 文档与 ED-02 栈、更新标题、同步派发 `kEvtOpenScene` 和对应 dirty 投影，重建 Hierarchy/Inspector、Scene/Game。Open 初始化干净基线并更新 Recent；New 无路径、dirty 且无持久保存点，不进 Recent。旧文档按守卫决定关闭；同文档恢复不等于新开空栈。
6. **失败恢复**。预检失败无副作用。提交中失败先撤下并清理失败候选及其缓存、排空销毁；旧树完整时直接复挂，否则从回退快照恢复原身份和内容，重复宿主/根/RT 绑定、恢复文档栈与可解析选集。不得把重新读盘覆盖 dirty 修改当回滚。若卸载部分失败或恢复也失败，停止继续切换，保留快照和诊断，宿主进入无业务树的安全恢复态，提供重试/恢复副本，禁止保存空场景。

### 3.4 Play、Stop 与业务插件重载（与 ED-13 共用）

把 `PlayModeController::reloadScene()` 改为显式接收已捕获的编辑场景 UUID（拟 `reloadScene(const UUID &editSceneUUID)`）。在 `doPlay` 调用可能卸插件的 `applyBuiltAssembly()` **之前**完成保存守卫，并在独立 `reloadGamePlugin()` 路径同样执行。保存成功后、清引用/卸场景/卸 DLL **之前**，从 ED-10 固化 `{工程代次, 文档 ID, editSceneUUID, 路径, 版本, 恢复点}`；验证与当前编辑 runtime 一致。后台构建完成时复核，失效则取消或重新决策。

Stop 丢弃运行期修改，即使脚本换场景也按进入 Play 前的 UUID 恢复；插件替换则先按 §3.3 清理现场、释放旧 DLL 类型相关缓存/回调、排空销毁，再卸 DLL、加载并注册新类型，最后按捕获 UUID 恢复。Undo 只恢复可重放的值记录，类型不兼容时显式隔离并报告。失败保留恢复点，支持重试同一场景；不得使用空 runtime、Play 当前 UUID 或 `StartupSceneUUID` 猜测目标。启动配置只用于打开工程或显式设置启动场景。

---

## 4. 逐个缺失菜单项实现指导

菜单、快捷键、Project 双击共享 ED-01 `ImShortcutManager` 的同一命令、启用判断和执行入口。执行及帧末再次检查工程已打开、非 Play（含暂停）、无构建/模式切换/互斥任务、无模态冲突及文档版本有效；写操作另验目标写权限。Prefab 模式禁用场景切换与场景 Save As，Save 仅保存 Prefab。`ProjectManager::saveProject()` 作为兼容入口也要先判模式与文档类型，再检查对应 dirty；不能隐式退出 Prefab 或把失败上报为成功。

按 ED-01 方式 A，以下 `ID_MENU_ITEM_*` 只作菜单 ID。New Scene、Open Scene、Save、Save As 分别关联 `ID_CMD_FILE_NEW_SCENE`、`ID_CMD_FILE_OPEN_SCENE`、`ID_CMD_FILE_SAVE`、`ID_CMD_FILE_SAVE_AS`。保存复用 ED-10 的文档路由，不再注册场景专用的第二个 Save。`Assets → Create → Scene` 关联 `ID_CMD_ASSET_CREATE_SCENE`，只创建资产，不切换当前文档。

### 4.1 `File -> New Scene`（`ID_MENU_ITEM_NEW_SCENE`, `Ctrl+N`）
- 通过 §3 守卫后帧末执行 `PROJECT_MGR.newScene()`，按实际返回值处理成功或恢复。
- 新建完成后默认状态为未命名场景（标题显示 `Untitled*`），首次按 `Ctrl+S` 自动弹出 `Save As` 对话框定位到 `<Project>/Assets/Scenes/`。

### 4.2 `File -> Open Scene`（`ID_MENU_ITEM_OPEN_SCENE`, `Ctrl+O`）
1. 用 §2 对话框获取目标。Open、Recent、Project 双击、Save As、Create 共用 ED-09 路径检查：解析现有目录真实路径、符号链接/目录联接及平台大小写规则；按路径段检查 `Assets/` 边界，拒绝越界、内置/临时档案、非法名称和错误扩展名。未创建文件先校验最近存在的祖先，提交前复验。
2. 转为 Assets 相对路径（`/` 分隔，不含 `.meta`），通过 §3 的预检与守卫后交 `PROJECT_MGR.openScene(relPath)`。不得按裸文件名在组合档案中猜测同名文件。

### 4.3 `File -> Open Recent Scene`（`ID_MENU_ITEM_OPEN_RECENT_SCENE`）
- **存储位置**：按用户与工程隔离的编辑器偏好（协同 ED-21），条目为 `{场景 UUID, 最近相对路径}`，不写运行时 `ProjectSettings.StartupSceneUUID`。
- **菜单形态**：将 `ID_MENU_ITEM_OPEN_RECENT_SCENE` 设为 `ImMenuItemType::kPopup` 子菜单：
  - `openScene` / `saveSceneAs` 成功才按 UUID 置顶、去重并截断至 10 条；ED-09 移动/重命名同步更新路径；
  - Popup 和分隔线无命令。最多 10 个动态叶子项共用 `ID_CMD_FILE_OPEN_RECENT_SCENE`，由宿主捕获工程会话和场景 UUID，不把菜单 ID 或排序下标当作命令或目标；`Clear Recent Scenes` 关联 `ID_CMD_FILE_CLEAR_RECENT_SCENES`；
  - 打开时按 UUID 重新定位并走 §4.2；确认删除才提示并剔除，不能打开同路径下另一 UUID 的文件；
  - 当列表为空时，`Open Recent Scene` 菜单项自动置灰（不出现空 Popup）。

### 4.4 `File -> Save As...`（`ID_MENU_ITEM_SAVE_AS`, `Ctrl+Shift+S`）
1. 调用 §2 `saveFile`，无扩展名补 `.tscene`，经 §4.2 校验。规范化后等于自身且身份一致走普通 Save（保留 UUID）；不同路径已存在资产、孤立 `.meta`、缓存键冲突或目标被占用，一期拒绝并要求换名。外部版本变化由 ED-10 解决冲突，不能静默覆盖。
2. **另存即新资产**。包括未命名首次保存，分配唯一 `newSceneUUID`，在独立序列化快照中写入新场景身份和目标名称，创建匹配的 `MetaScene`。保留场景内部对象/组件 UUID 与本地引用及 Prefab 模板映射，按 §3.3 串行卸旧载新，禁止两份同对象 UUID 同时注册。只修正语义上指向新场景自身的引用，外部资产引用不改。`Scene::clone()` 当前只创建空场景；不能用它复制内容，也不能原地改已缓存对象的 UUID 或直接 `saveScene(archive, newPath, oldScene)`（仅改文件名/LUT，未分配独立身份）。
3. **ED-09 文件事务**。锁定源版本和目标路径，准备恢复点，登记事务 ID；创建目录及目录 meta，暂存并校验 `.tscene` 和 `.tscene.meta`，以可回滚的两文件发布和日志处理部分写入。同步更新 MetaFS 的 path→meta、UUID→path，核对文件头、类型、UUID 与真实路径；不能等待监控碰巧补齐。普通 Save 同样暂存替换并保留原 meta/UUID 和可回滚旧版本。
4. **切换缓存和文档**。在事务仍可回滚时复用 §3.3 的回退点、卸载与挂载步骤，不再弹守卫，发布延至下一步。`SceneManager` 实现层负责移除旧活动对象的缓存/LUT/反向记录，按新 UUID 装载并验证新文件名和路径查找指向同一新对象。旧路径/UUID 仍能从磁盘独立重开，不得别名到新对象；原资产内容、meta、外部引用和启动配置不变。缓存维护在 Core 内完成，不由 UI 写受保护字段。
5. **提交或补偿**。写入、映射、重载、挂根均成功才结束事务，ED-10 激活新身份，建立 ED-02 新文档干净基线、更新标题与 Recent；合并一次 Project 刷新并按 UUID 恢复选中。失败撤销暂存/新文件和本次映射、缓存变更，恢复旧现场与 dirty，恢复日志保留至确认成功。普通 Save 只标记实际写出的版本为保存点，不吞掉后续编辑。

### 4.5 `Assets -> Create -> Scene`（`ID_MENU_ITEM_SCENE`）
- 目标是可写工程目录；用 ED-22 阶段 A 的 `SelectionKey` 捕获目录 UUID（Assets 根使用规范路径），执行时重新解析。`createSceneAsset` 在隔离上下文构建默认快照，复用 §4.4 的新身份和 ED-09 文件事务，提交后按 UUID 选中新文件。不得切换 runtime、向主场景注册默认对象、重置当前文档/Undo、修改 Recent 或 Startup；隔离构建未就绪时禁用。

---

## 5. 从监控到内存资源热重载

### 5.1 文件事务和通知合并

`MetaFSMonitor::start` 排除 `.meta` 与 `.tmp`，`onFileChanged` 现按 `kAdded/kRemoved/kModifed/kRenamedOld/kRenamedNew` 分派（拼写按源码）。旧名事件可能直接删 meta；必须在 `onFileRemoved` 等破坏性分支**之前**识别 ED-09 事务，不能只在刷新 UI 时防抖。通过档案抽象发布值事件 `{工程代次, 档案, 操作, 旧/新相对路径, UUID, 类型, 指纹, 事务 ID}`；不在监控线程触碰 UI、缓存或 RHI。

1. 事务范围覆盖文件与 meta 搬移、Save/Save As、导入与编译产物。内部事件暂存，提交后按最终映射发布一次，已同步写回的内容不再重载；回滚丢弃本次事件并核对磁盘。按路径和指纹识别迟到回声，不屏蔽同期真正外部写入。单改 meta 通过显式刷新/差异扫描兜底。
2. `ProjectManager::update` 主线程归并监控、手动 Refresh、焦点恢复和 ED-19 Reimport；先按档案与路径配对重命名、覆盖式删除+新增，再按工程代次和 UUID 去重。末次写入静默约 200 ms 后复查大小、时间戳与可读性，半写有限重试。纯移动保 UUID 并更新路径/LUT；真删除保留存量引用、标缺失并提示；身份变化或重复 UUID 报冲突，不热替换旧对象。
3. ED-17 串行协调编译、重载与模式切换；Play、Prefab 隔离、插件切换期间积累最新版本，恢复编辑后复核；关闭工程先撤订阅并使旧代次失效。场景、Prefab 和本地 dirty 资源交给 ED-10 冲突/恢复流程，禁止以自动热更覆盖。

### 5.2 加载状态、顺序和安全点

`.shader` 先读取 `MetaShaderLab::getShaderUUID()`，由 ED-17 调度 `ProjectManager::compileShader` 对应的编译工作到临时产物，核验退出码、产物及目标 UUID 后再发布 `.tshader`。当前读取 meta 失败、非零退出码分支可能只 `break` 而保留成功码，须修正并校验空 meta；编译失败保留旧产物。源和产物合并为一次目标变更。

按类型选择 `T3D_TEXTURE_MGR`、`T3D_SHADER_MGR`、`T3D_MESH_MGR` 或 `T3D_MATERIAL_MGR`；在提交点重新执行 `Resource *res = manager.getResource(uuid)`，仅 `res != nullptr && res->getState() == Resource::State::kLoaded` 才进入拟增的 `ResourceManager::reloadResource(uuid)`。未命中不加载，加载中延后复核，跨帧不缓存裸指针。

按实际依赖拓扑先更新 Shader/Texture 等输入，再更新依赖它们的 Material、实例和管线；Mesh 在使用它的 Geometry/Renderable 之前，最终刷新 Skybox、预览与 Inspector。`postFrameEndTask` 仅是主线程提交点，必须另保留在途命令引用，等后端确认 GPU 完成才回收。候选验证或绑定失败保留旧对象、旧绑定与可用画面，阻断受影响依赖并报告，详见 [Core 契约](../core/Core-Resource-Hot-Reload-todo.md)。

---

## 6. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/PlayModeController.*`、`EditorSceneImpl.*` | 修改 | 显式编辑 UUID 恢复、宿主根与相机绑定 |
| `source/Editor/TinyEditor/ProjectManager.h` / `.cpp` | 修改 | 实现 `newScene`/`openScene`/`saveCurrentScene`/`saveSceneAs`/`createSceneAsset` 与资源热重载防抖调度 |
| `source/Editor/TinyEditor/UIMainWindow.h` / `.cpp` | 修改 | ED-01 命令、ED-00 对话框、ED-10 守卫和 ED-21 Recent 偏好 |
| `source/Editor/TinyEditor/UIProjectWindow.cpp` | 修改 | 接通 `Assets -> Create -> Scene` |
| `source/Plugins/Archive/MetaFileSystem/Include/T3DMetaFSMonitor.h` & `Source/T3DMetaFSMonitor.cpp` | 修改 | 增加资源变更事件回调/线程安全通知队列 |

> **注**：系统文件对话框 `T3D_FILE_DIALOG` 及 `ImOpenFileDialog` 去平台化重构归属前置任务 `ED-00`（`source/Platform/`）。

---

## 7. 验收测试清单

### 7.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测 `EditorSceneLifecycleTests`（置于 `source/Tests/EditorSceneLifecycle/`），覆盖场景切换预检与回退点恢复、Save As 独立 UUID 分配与缓存切换、Play/Stop 按捕获编辑 UUID 恢复、事件合并防抖与故障注入（V6–V9）；并回归 Core 生命周期、Core 资源热重载与 Undo 单测：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreEditorObjectLifecycleTests CoreResourceHotReloadTests EditorUndoRedoTests EditorSceneLifecycleTests
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreResourceHotReloadTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\EditorSceneLifecycleTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（涉及新建/另存/损坏场景/外部覆盖，使用副本）**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify`，启动编辑器逐项验证 V1–V9（包含中文路径另存 `Assets/Scenes/测试关卡.tscene`、在 `SimpleScene.tscene` 与新场景间反复切换、Play 态菜单禁用及外部覆盖贴图/材质/Shader 热重载）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```

### 7.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 修改后 New，选择 Don't Save；未做编辑立即退出 | 默认 `Untitled*` 有独立空栈且仍需守卫；取消首次另存不退出、不进入 Play |
| **V2** | 在未命名新场景按 `Ctrl+S` 或点击 `File -> Save As...` 存到含中文路径的 `Assets/Scenes/测试关卡.tscene` | 弹出另存为对话框且默认定位在 `Assets/Scenes/`，不篡改进程 CWD；生成 `.tscene` 与 `.meta`，标题栏更新且 `*` 消失 |
| **V3** | 通过 `File -> Open Scene` 与 `File -> Open Recent Scene` 在两个场景间来回切换 5 次 | Hierarchy、Inspector、Scene、Game 四面板完全同步，无悬空指针与 GPU 资源泄漏；`Recent Scenes` 顺序自动置顶去重 |
| **V4** | 进入 Play Mode 后观察 `File -> Save` / `New Scene` / `Open Scene` / `Save As` | 全部自动置灰禁用，防止误覆写工程场景 |
| **V5** | 连写贴图/材质、Shader 编译失败、未加载网格变化 | 稳定后每版本一次，Scene/Game 同步；失败继续显示旧资源，未加载者不进缓存 |
| **V6** | dirty 场景打开损坏目标；注入卸载后加载失败、RT 绑定失败 | 预检不动旧树，提交失败恢复内容、选集、Undo、标题与唯一挂根；二次失败有恢复入口 |
| **V7** | A 另存 B、继续 Save、分别重开；注入第二文件发布或缓存注册失败 | A/B UUID 不同且各自匹配 meta、路径和缓存；A 未被覆写；失败无孤儿或假 clean |
| **V8** | 启动 A，编辑 B，Play 中切 C 再 Stop；独立热更插件、构建后 Play | 均恢复 B；取消保存不卸载；恢复失败不打开 A |
| **V9** | Create Scene、ED-09 重命名、内部写回与外部覆盖同时发生、切换工程 | 创建不切场景；移动不丢 meta；事件不漏不重；旧工程任务不回写 |
