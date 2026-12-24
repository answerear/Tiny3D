# ED-04 设计与实现计划：File 场景生命周期、Save Dialog 与资源热重载

> **对应任务**：`ED-04`（深化并扩展旧草案 `doc/todo/T5-7-Editor-Scene-FileMenu-And-HotReload-Plan-todo.md`）  
> **前置依赖**：`ED-00`（`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`，`T3D_FILE_DIALOG` 跨平台系统文件对话框）  
> **关联文档**：`doc/todo/MetaFS-Monitor-Fixes-todo.md`、`doc/todo/editor/ED-03-Editor-Undo-Redo-System-Design-todo.md`  
> **覆盖缺失菜单项**：
> - `File -> New Scene`（`ID_MENU_ITEM_NEW_SCENE`，`Ctrl+N`）
> - `File -> Open Scene`（`ID_MENU_ITEM_OPEN_SCENE`，`Ctrl+O`）
> - `File -> Open Recent Scene`（`ID_MENU_ITEM_OPEN_RECENT_SCENE` 动态子菜单）
> - `File -> Save As...`（`ID_MENU_ITEM_SAVE_AS`，`Ctrl+Shift+S`）
> - 顺带接通：`Assets -> Create -> Scene`（`ID_MENU_ITEM_SCENE`）  
> **涉及模块**：`source/Editor/TinyEditor/`、`source/Plugins/Archive/MetaFileSystem/`（系统文件对话框已下沉至 `source/Platform/` 的 `ED-00`）  
> **预估工作量**：2.5 人日（不含 `ED-00`）  
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **`ImOpenFileDialog` 缺“另存为”且存在路径编码隐患**（`source/Editor/TinyImGui/Source/ImOpenFileDialog.cpp:83-130`）：
   - 仅有 `openExplorerFolderDialog()` 与 `openExplorerFileDialog()`，**缺少 `saveExplorerFileDialog()`**；
   - 现有 `openExplorerFileDialog` 使用 ANSI 版 `GetOpenFileNameA` + 固定 `char szFile[260]` 且 `lpstrInitialDir = nullptr`，遇到中文工程路径会乱码，也无法将默认目录定位到工程 `Assets/Scenes/`。
2. **`ProjectManager` 尚无运行时场景切换公开 API**（`source/Editor/TinyEditor/ProjectManager.h`）：
   - 已有 `createSimpleScene`、`loadStartupScene`、`saveProject`，但缺少独立于工程启停的 `newScene()`、`openScene(relativePath)`、`saveSceneAs(relativePath)` 及当前活动场景路径记录 `mCurrentScenePath`；
   - Play 态未禁用 `File -> Save`（风险：Play 态按 `Ctrl+S` 会把运行期脏场景直接写回工程 `.tscene`）。
3. **文件监控到内存热重载存在最后 1 公里断点**（`source/Plugins/Archive/MetaFileSystem/Source/T3DMetaFSMonitor.cpp`）：
   - `MetaFSMonitor` 已能在磁盘变更时同步更新 `.meta` 与 `UUID <-> Path` 映射表，但未通知编辑器对内存中 `kLoaded` 状态的 `Texture` / `Material` / `Mesh` / `Shader` 调用 `reload()`。

---

## 2. 系统文件对话框接入（直接复用 `ED-00` `T3D_FILE_DIALOG`）

为保证 `TinyEditor` 与 `TinyImGui` 完全平台无关，系统打开/保存文件对话框能力已统一沉淀在 `source/Platform/` 中（接口设计见 `doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`，各桌面平台实现分别见 `doc/todo/{windows,osx,linux}/`）。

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
saveOpts.title       = STR(TXT_SAVE_SCENE_AS);
saveOpts.initialDir  = PROJECT_MGR.getAssetsPath() + Dir::getNativeSeparator() + "Scenes";
saveOpts.defaultName = "Untitled.tscene";
saveOpts.defaultExt  = "tscene";
saveOpts.filters     = { { "Tiny3D Scene", "*.tscene" } };
String targetPath = T3D_FILE_DIALOG.saveFile(saveOpts);
```

底层 `T3DPlatform` 适配器负责跨平台保证：全链路 UTF-8 中文路径支持、自动补全默认扩展名、覆盖提示、以及不篡改进程当前工作目录（`CWD`）。

---

## 3. `ProjectManager` 场景生命周期设计与安全红线

### 3.1 新增成员与 API（`source/Editor/TinyEditor/ProjectManager.h/.cpp`）

```cpp
// 新增成员
String mCurrentScenePath {}; ///< 相对于 Assets/ 的路径，如 "Scenes/Main.tscene"；未落盘的新场景为空串

// 新增接口
const String &getCurrentScenePath() const { return mCurrentScenePath; }
bool isUntitledScene() const { return mCurrentScenePath.empty(); }

/// 新建未命名默认场景（含 SceneRoot、Main Camera、Directional Light）
TResult newScene();

/// 打开工程 Assets/ 下的相对路径场景（如 "Scenes/Level01.tscene"）
TResult openScene(const String &relativeScenePath);

/// 保存当前场景；若是未落盘的新场景则返回特殊码/由 UI 转入 Save As
TResult saveCurrentScene();

/// 另存当前场景到 Assets/ 下指定相对路径，并更新 mCurrentScenePath
TResult saveSceneAs(const String &newRelativeScenePath);

/// 在指定文件夹创建一份默认 .tscene 资产文件（供 Assets -> Create -> Scene 复用）
TResult createSceneAsset(AssetNode *parentFolder, const String &name, AssetNode *&outNode);
```

### 3.2 场景切换帧末安全流（红线）

`newScene()` 与 `openScene()` **严禁**在 ImGui 菜单回调帧内直接销毁旧场景，必须统一投递至 `T3D_AGENT.postFrameEndTask` 执行固定 8 步安全序：

1. **清空 Undo 栈**：`UNDO_MGR.clear();`（防止旧场景 UUID 残留）；
2. **清空编辑器悬空引用**：通知 `UIInspectorWindow` 取消选中（派发 `kEvtGameObjectSelected(nullptr)`）、清空 `UIHierarchyWindow` 树节点缓存（复用 `PlayModeController` 已有清理逻辑）；
3. **排空旧场景延迟销毁队列**：卸载旧运行时场景 `mRuntimeScene`，立刻执行 `GameObject::destroyComponents(); GameObject::destroyGameObjects();`；
4. **加载/构建新场景**：
   - `newScene()`：在内存中创建默认 `Scene`（含根节点、`Main Camera`、`Directional Light`），`mCurrentScenePath.clear()`；
   - `openScene(relPath)`：调用 `T3D_ASSET_MGR.loadScene(relPath)`，更新 `mCurrentScenePath = relPath` 并记录至 Recent Scenes 列表；
5. **挂载到 `EditorSceneImpl`**：`EDITOR_SCENE.setRuntimeScene(newScene)`；
6. **重绑 Game 视口渲染目标**：`EDITOR_SCENE.bindGameRenderTarget()`（否则 Game 视口首帧渲染会因相机无 RT 而崩溃！）；
7. **同步脏标记与标题栏**：`setSceneModified(false)`、`UNDO_MGR.markClean()`、更新主窗口标题为 `TinyEditor - <ProjectName> - <SceneName>`；
8. **广播事件**：派发 `kEvtOpenScene`，通知 `UIHierarchyWindow` 重建场景树、`UISceneWindow` 重置或适配视角。

### 3.3 统一“脏场景保护弹窗”机制

在 `UIMainWindow` 中封装通用守卫方法 `guardUnsavedScene(std::function<void()> onProceed)`：
- 若 `!PROJECT_MGR.isSceneModified()`：直接执行 `onProceed()`；
- 若 `PROJECT_MGR.isSceneModified()`：弹出三按钮模态框（`ImMessageBox` 或专用 `UnsavedSceneModal`）：
  - **Save（保存并继续）**：先执行保存（若是未命名场景则走 `Save As` 流程），保存成功后执行 `onProceed()`；
  - **Don't Save（放弃修改并继续）**：直接执行 `onProceed()`；
  - **Cancel（取消）**：中止本次 `New Scene` / `Open Scene` / `Open Recent` / `Exit`。

---

## 4. 逐个缺失菜单项实现指导

所有场景操作菜单统一启用条件：
```cpp
bool canOperateScene = PROJECT_MGR.isProjectOpened()
                    && !PLAY_MODE_CTRL.isPlaying()
                    && !PLAY_MODE_CTRL.isBuildInFlight();
```
> 顺带加固已有 `File -> Save`：在 `onMenuItemEnabledSave` 中补充 `!PLAY_MODE_CTRL.isPlaying()`，彻底堵住 Play 态误保存覆写 `.tscene` 的漏洞；且若当前为 `isUntitledScene()`，点击 `Save` 自动转调 `onMenuItemSaveAs`。

### 4.1 `File -> New Scene`（`ID_MENU_ITEM_NEW_SCENE`, `Ctrl+N`）
- 触发 `guardUnsavedScene([]() { PROJECT_MGR.newScene(); })`。
- 新建完成后默认状态为未命名场景（标题显示 `Untitled*`），首次按 `Ctrl+S` 自动弹出 `Save As` 对话框定位到 `<Project>/Assets/Scenes/`。

### 4.2 `File -> Open Scene`（`ID_MENU_ITEM_OPEN_SCENE`, `Ctrl+O`）
1. 触发 `guardUnsavedScene(...)`；
2. 构造 `FileDialogOptions`（初始目录定位在工程 `Assets/Scenes/`，过滤 `*.tscene`），调用 `T3D_FILE_DIALOG.openFile(opts)`；
3. **路径边界校验**：校验所选文件是否位于 `PROJECT_MGR.getAssetsPath()` 目录树内；
   - 若不在工程 `Assets/` 下，弹出 `ImMessageBox` 提示“只能打开当前工程 Assets 目录内的场景文件”；
   - 若在 `Assets/` 下，将其规范化为相对路径（正斜杠 `/` 分隔），调用 `PROJECT_MGR.openScene(relPath)`。

### 4.3 `File -> Open Recent Scene`（`ID_MENU_ITEM_OPEN_RECENT_SCENE`）
- **存储位置**：在 `ProjectSettings`（`source/Editor/TinyEditor/ProjectSettings.h`，工程级配置，不跨工程串场）中新增字段：
  ```cpp
  TPROPERTY()
  TArray<String> recentScenes {}; ///< 最多保留最近 10 个相对于 Assets/ 的 .tscene 路径
  ```
- **菜单形态**：将 `ID_MENU_ITEM_OPEN_RECENT_SCENE` 设为 `ImMenuItemType::kPopup` 子菜单：
  - 每次 `openScene` / `saveSceneAs` 成功时，把路径置顶去重、截断至 10 条并写回 `ProjectSettings`；
  - 动态填充子菜单项（最多 10 项）+ 分隔线 + `Clear Recent Scenes`；
  - 若某条历史路径对应的 `.tscene` 在磁盘上已被删，点击时提示“文件不存在”并自动从列表剔除；
  - 当列表为空时，`Open Recent Scene` 菜单项自动置灰（不出现空 Popup）。

### 4.4 `File -> Save As...`（`ID_MENU_ITEM_SAVE_AS`, `Ctrl+Shift+S`）
1. 构造 `FileDialogOptions`（`defaultExt = "tscene"`、`filters = {{"Tiny3D Scene", "*.tscene"}}`），调用 `T3D_FILE_DIALOG.saveFile(saveOpts)`；
2. 校验目标路径位于工程 `Assets/` 目录下（若超出则弹窗提示）；
3. 若目标文件无 `.tscene` 后缀自动补全；
4. 调用 `PROJECT_MGR.saveSceneAs(relPath)`：
   - 调用 `ensureAssetFolder(parentRelDir)` 确保目录及其 `.meta` 同步就绪；
   - 通过 `T3D_SERIALIZER_MGR` 将当前 `RuntimeScene` 序列化写入目标 `.tscene`；
   - 确保目标 `.tscene.meta` 存在；
   - 更新 `mCurrentScenePath`、写入 `recentScenes`、调用 `UNDO_MGR.markClean()`、广播 `kEvtModifyScene(false)`、`PROJECT_MGR.refreshAssets()` 与 `kEvtRefreshAssets`。

### 4.5 `Assets -> Create -> Scene`（`ID_MENU_ITEM_SCENE`）
- 启用条件与 `Create Folder` 一致（选中有效文件夹 `AssetNode` 且非 Play 态）；
- 调用 `PROJECT_MGR.createSceneAsset(parentFolder, uniqueName, outNode)` 写出默认 `.tscene` + `.meta`，刷新 Project 视图并自动选中新场景文件。

---

## 5. 外部资产修改 → 内存 `Resource` 自动热重载管线

### 5.1 触发链路（不破坏 `T3DCore` 与插件解耦）

```
[外部工具覆盖 .ttex/.tmat/.tmesh/.tshader]
        │
        ▼
[MetaFSMonitor::onModified(path)] (后台/轮询文件监控)
        │  1) 刷新 UUID <-> Path 映射（已有）
        │  2) 记录变更条目 { uuid, metaType, relPath } 到线程安全队列
        ▼
[ProjectManager::update()] (主线程每帧检查，带 200ms 防抖合并同一文件多次写盘事件)
        │  非 Play 态（或 Play 结束回到编辑态后统一补刷）
        ▼
[T3D_AGENT.postFrameEndTask] (帧末安全点：RHI 当帧命令已提交完)
        │
        ▼
按 metaType 查对应 ResourceManager 是否已加载该 UUID：
  • kTexture  → T3D_TEXTURE_MGR.findByUUID(uuid)  → res->reload()
  • kMaterial → T3D_MATERIAL_MGR.findByUUID(uuid) → res->reload()
  • kMesh     → T3D_MESH_MGR.findByUUID(uuid)     → res->reload()
  • kShader   → T3D_SHADER_MGR.findByUUID(uuid)   → res->reload()
        │
        ▼
若当前场景中有引用该材质/网格的 Geometry / Skybox：
  刷新必要的渲染绑定（如重建 Renderable 材质实例或通知 Inspector 重绘）
```

### 5.2 关键安全细节
1. **写盘防抖（Debounce 200ms）**：Photoshop / `imgconv` / 文本编辑器保存文件往往会在 10~50ms 内连续触发 2~3 次 `kModified` 事件（截断 + 写入 + 关句柄）。若不做防抖立刻 `reload()`，极易读到半截损坏文件！在 `ProjectManager` 中对每个 `UUID` 延迟 200ms 后再合并触发一次 `reload()`。
2. **仅重载已加载资源**：绝不因为磁盘上改了一个场景没用到的贴图就强行 `load()` 进显存；仅当 `ResourceManager` 中能查到且 `res->isLoaded() == true` 时才调 `reload()`。
3. **Shader 编译联动**：若修改的是 `.shader` 源文件（而非产物 `.tshader`），先触发单文件 `compileShader()` 编译到 `Temp/Shaders/`，再重载对应的 `Shader` 资源。

---

## 6. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/ProjectSettings.h` / `.cpp` | 修改 | 增加 `recentScenes` 反射属性 |
| `source/Editor/TinyEditor/ProjectManager.h` / `.cpp` | 修改 | 实现 `newScene`/`openScene`/`saveCurrentScene`/`saveSceneAs`/`createSceneAsset` 与资源热重载防抖调度 |
| `source/Editor/TinyEditor/UIMainWindow.h` / `.cpp` | 修改 | 接通 `New Scene` / `Open Scene` / `Open Recent Scene` / `Save As`（调用 `T3D_FILE_DIALOG`）、`guardUnsavedScene` 弹窗、Play 态 `Save` 禁守 |
| `source/Editor/TinyEditor/UIProjectWindow.cpp` | 修改 | 接通 `Assets -> Create -> Scene` |
| `source/Plugins/Archive/MetaFileSystem/Include/T3DMetaFSMonitor.h` & `Source/T3DMetaFSMonitor.cpp` | 修改 | 增加资源变更事件回调/线程安全通知队列 |

> **注**：系统文件对话框 `T3D_FILE_DIALOG` 及 `ImOpenFileDialog` 去平台化重构归属前置任务 `ED-00`（`source/Platform/`）。

---

## 7. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 修改当前场景后点击 `File -> New Scene` | 弹出 Save / Don't Save / Cancel 弹窗；选 Don't Save 后切换到干净默认场景，Undo 栈清空，Game 与 Scene 视口正常渲染无崩溃 |
| **V2** | 在未命名新场景按 `Ctrl+S` 或点击 `File -> Save As...` 存到含中文路径的 `Assets/Scenes/测试关卡.tscene` | 弹出另存为对话框且默认定位在 `Assets/Scenes/`，不篡改进程 CWD；生成 `.tscene` 与 `.meta`，标题栏更新且 `*` 消失 |
| **V3** | 通过 `File -> Open Scene` 与 `File -> Open Recent Scene` 在两个场景间来回切换 5 次 | Hierarchy、Inspector、Scene、Game 四面板完全同步，无悬空指针与 GPU 资源泄漏；`Recent Scenes` 顺序自动置顶去重 |
| **V4** | 进入 Play Mode 后观察 `File -> Save` / `New Scene` / `Open Scene` / `Save As` | 全部自动置灰禁用，防止误覆写工程场景 |
| **V5** | 编辑器运行中在外部用 `imgconv` 或文本编辑器修改当前场景物体正在使用的 `.ttex` / `.tmat` | 约 0.2 秒后 Scene 与 Game 视口自动刷新为新贴图/新材质颜色，控制台输出热重载日志，无 RHI 报错 |
