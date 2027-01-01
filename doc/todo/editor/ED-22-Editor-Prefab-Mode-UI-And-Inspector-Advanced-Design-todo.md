# ED-22 设计与实现计划：Prefab 独立编辑模式 UI 与 Inspector 进阶（锁定 / 多选 / 逐属性 Override）

> **对应任务**：`ED-22`。阶段 A 先交付 `SelectionManager` 给 ED-12、ED-02/08、ED-09、ED-16 等使用；阶段 B 再做 Prefab 模式与 Inspector 进阶，不让前置选择服务反向依赖这些功能。
>
> **协同**：ED-01 `ImShortcutManager` 统一命令；ED-10 `EditorDocumentManager` 管文档身份、dirty 与恢复；ED-17 `EditorTaskManager` 管互斥、代次和取消。阶段 B 依赖 ED-02 文档 Undo、ED-11 场景挂载/守卫、ED-09 文件事务与 [Core Prefab 生命周期](../core/Core-Prefab-Mode-Lifecycle-todo.md)。
>
> **覆盖缺失菜单项与高阶交互**：
> - `Edit -> Select All`（`ID_MENU_ITEM_SELECT_ALL`，`Ctrl+A`）
> - `Edit -> Deselect All`（`ID_MENU_ITEM_DESELECT_ALL`，`Shift+D`）
> - `Edit -> Select Children`（`ID_MENU_ITEM_SELECT_CHILDREN`，`Shift+C`）
> - `Edit -> Invert Selection`（当前占位名 `ID_MENU_ITEM_INSERT_SELECTION`，`Ctrl+I`，与 ED-03 统一修正名称和文案）
> - `GameObject -> Make Parent`（配合多选体系正式落地）
> - **Prefab 隔离编辑模式 UI**（修正 `PrefabUtility` 进出契约，新增独立保存）
> - **Inspector `Lock` 锁定按钮、多选属性混合编辑、Prefab Override 逐属性 Revert / Apply**
>
> **涉及模块**：`source/Editor/TinyEditor/`、`source/Core/` 的 Editor 构建。
>
> **文档状态**：待实施

---

## 1. 现状分析与引擎底座核验

1. `source/Core/Source/Component/T3DPrefabUtility.cpp` 已有 `enterPrefabMode`、`exitPrefabMode(bool)`、`isInPrefabMode()`、`getPrefabModePrefab()`。进入会丢弃已有模式、创建 `__PrefabMode__`、调用 `instantiateUnlinked()` 后把临时场景设为 `currentScene`；克隆失败未完整清理。当前 `exitPrefabMode(true)` **先把临时根赋给缓存模板，即便保存失败也清空状态并卸载临时场景**，未恢复原 `currentScene`。仅在 UI 检查返回码已来不及保留现场。
2. `TinyEditor/ProjectManager::saveProject()` 在 `isSceneModified()` 分支先保存 `EDITOR_SCENE.getRuntimeScene()`，再调用上述退出且忽略错误，随后发 `kEvtModifyScene(false)`；若场景未脏又可能直接跳过 Prefab。必须先分流文档，不能再以场景 dirty 控制 Prefab 保存。
3. `T3DPrefab.cpp` 中无链接克隆不返回模板映射，`GameObject::cloneSelf` 生成新身份并有注册/启动副作用。`PrefabOverrideUtil` 的 `collectOverrides`、`applyModification`、`writeModificationToObject` 与按模板 UUID 查找只覆盖属性，不负责稳定模板身份、结构合并或整批回滚。
4. 现有 `EditorEventDefine.h` 的 `kEvtGameObjectSelected` 只携带单个 `GameObject*`，`UIInspectorWindow` 保存该对象；缺少多选快照与锁定目标。接入 ED-09 资产选择后，需支持锁定物体同时浏览并拖入资产。

---

## 2. 前置阶段 A：统一选择服务（`SelectionManager`）

新建 `source/Editor/TinyEditor/SelectionManager.h` / `.cpp`（`Singleton<SelectionManager>`，由 `EditorApp::startup()`/`shutdown()` 管理启停，无 `static` 成员变量）：

### 2.1 最小交付：带类型的选集、活动项、范围锚点与事件

先提供稳定值接口、单选适配、生命周期失效处理和测试，不等 Prefab、混合编辑或结构 Undo 完成。以下为拟议接口，`SelectionKey` 含工程代次、文档 ID、种类（场景对象、资产、目录）和 UUID；工程根目录无资产 UUID 时使用规范路径。项目资产按工程域解析，场景对象严格限定当前文档。`SelectionSnapshot` 包含同一作用域的有序去重键、活动项与 Shift 锚点，不能混合场景和资产；浏览目录不是选择。

```cpp
class SelectionManager : public Allocator, public Singleton<SelectionManager>
{
public:
    /// 统一值入口；UI/任务只保存键，不跨帧保存对象或 AssetNode
    void selectSingle(const SelectionKey &key);
    void setSelection(const SelectionSnapshot &selection);
    SelectionSnapshot snapshot() const;

    /// 以下为当前活动场景的同步适配，入参立即转换为键
    void selectSingle(GameObject *go);

    /// Ctrl+点击：切换某对象在选集中的存在
    void toggleSelection(GameObject *go);

    /// Shift+点击：按当前 Hierarchy 可见顺序做连续范围选中
    void selectRange(const TArray<GameObject *> &orderedRange);

    /// 批量替换选集（Select All / Invert / Select Children / Paste 后选中）
    void setSelection(const TArray<GameObject *> &objects);

    void clear();

    /// 主选中对象（最后选中的有效项，供单选旧代码无缝兼容）
    GameObject *getActiveGameObject() const;

    /// 获取全部仍然存活的选中对象（自动过滤已被销毁的失效 UUID）
    TArray<GameObject *> getSelectedGameObjects() const;

    bool isSelected(const UUID &goUUID) const;
    size_t getSelectionCount() const;

private:
    void broadcastSelectionChanged();

    SelectionSnapshot mCurrent {};
};

#define SELECTION_MGR (SelectionManager::getInstance())
```

`EditorApp` 按 ED-10 的活动上下文挂接/恢复快照。Ctrl 切换，Shift 按过滤和折叠后的可见顺序选区间，锚点失效退回单选；活动项被移除时取最后有效项。切文档、删除、Undo/Redo、资产树 GC 和工程重开时按键重解析，剔除失效项；异步旧代次不得覆盖新选集。返回的指针只在当前同步访问内有效。

单次有效变化只发一次拟增的类型化选择通知；旧面板通过适配层同步获得 `kEvtGameObjectSelected(active/nullptr)`，不双向重复派发。Hierarchy、Scene 高亮、Project、Inspector 都消费同一状态。阶段 A 验收包括 ED-09 右键先选中、刷新重定位、选集不污染 dirty、销毁前同步解除 UI 引用；ED-08 仅在执行结构操作时对快照做祖先剪枝。

### 2.2 阶段 A 接线：4 个选择命令与 `Make Parent` 消费方

菜单和按键共用 ED-01 `ImShortcutManager` 的启用条件与执行逻辑，不另建命令系统。以下场景命令限 Hierarchy/Scene 上下文，避开文本输入、模态和资产焦点；遍历活动 runtime 的业务子树，排除宿主、场景根和内部节点。`Make Parent` 由 ED-16/ED-09 复用同一实现，ED-02 结构事务未就绪时禁用，不阻塞阶段 A。

四个选择菜单项依次关联 `ID_CMD_SCENE_SELECT_ALL`、`ID_CMD_SCENE_DESELECT_ALL`、`ID_CMD_SCENE_SELECT_CHILDREN`、`ID_CMD_SCENE_INVERT_SELECTION`。ED-03 将 `INSERT_SELECTION` 更正为 `INVERT_SELECTION` 时只改控件引用。`Make Parent` 引用 ED-16 的 `ID_CMD_SCENE_MAKE_PARENT`，不再注册。

| 菜单项与默认键位 | 启用条件 | 实现细节 |
|-------------|----------|----------|
| **`Edit -> Select All`** (`Ctrl+A`) | 工程已打开且场景非空（非文本输入态） | 递归收集当前场景根下的全部非根 `GameObject` 传入 `SELECTION_MGR.setSelection(...)` |
| **`Edit -> Deselect All`** (`Shift+D`) | `SELECTION_MGR.getSelectionCount() > 0` | 调用 `SELECTION_MGR.clear()` |
| **`Edit -> Select Children`** (`Shift+C`) | `SELECTION_MGR.getSelectionCount() > 0` | 收集所有已选节点自身及其全部子孙节点加入选集 |
| **`Edit -> Invert Selection`** (`Ctrl+I`) | 工程已打开且场景非空 | 收集场景中所有非根 `GameObject`，剔除当前已在选集中的项，将补集设为新选集 |
| **`GameObject -> Make Parent`** | 同一可写文档至少 2 个对象、活动项有效且非 Play | 以活动项为父；对其余对象剪枝，拒绝根、跨域和祖先环，保持世界变换，通过 ED-02 `EditorEditService.setParent` 整批提交或回滚 |

---

## 3. 阶段 B：Prefab 独立隔离编辑模式 UI（`PrefabModeController`）

### 3.1 入口、隔离与挂载

Project 双击 `.tprefab`、Inspector `[Open Prefab]`、Hierarchy 实例根 `[>]` 都提交源资产 UUID。`PrefabModeController` 经 ED-17 排他调度，主线程 `T3D_AGENT.postFrameEndTask` 复核文档/工程代次、可读写资产、插件与构建状态；Play/暂停、重入和嵌套进入拒绝。切到另一 Prefab 须先通过当前退出守卫。

1. 持有主 `ScenePtr` 与原 `currentScene` 宿主；ED-10 挂起主场景文档，保留未命名/dirty、恢复点、ED-02 Undo/Redo 栈与保存点、阶段 A 选集/锚点、Inspector 锁、视口相机。仅同步解绑面板运行时引用，不卸载主场景、不清栈。
2. 按 [Core 契约](../core/Core-Prefab-Mode-Lifecycle-todo.md) 调用修订后的 `PrefabUtility::enterPrefabMode(prefab.get())`。隔离构建成功后，主 runtime 根 `removeFromParent()`，宿主 `EDITOR_SCENE` 仍为 `T3D_SCENE_MGR.getCurrentScene()` 指向的对象；`EDITOR_SCENE.setRuntimeScene(tempScene)`，将临时场景根挂到 `EDITOR_SCENE.getRuntimeRootTransform()`，重新 `bindGameRenderTarget()`。临时场景根下面才是可编辑 Prefab 根。切换和恢复时检查唯一挂根；无业务相机时 Game 显示空态。
3. 验证后才激活独立 Prefab 文档、干净栈和选集；`kEvtOpenScene` 重建 `UIHierarchyView`，Scene 相机 Frame 聚焦编辑根。失败释放候选，按同一协议恢复主场景及 UI，不留下半个模式。挂起场景不得继续更新、渲染或接收结构命令。

### 3.2 保存、返回与失败留场

`UIHierarchyWindow` 顶部蓝条显示 `[< Back to MainScene] Prefab: Enemy.tprefab* [ ] Auto Save [Save]`，`UISceneWindow` 用深蓝边框标识隔离态。禁用场景 New/Open/Recent/Save As、Play、插件替换和当前 Prefab 的删除/移动；外部变化交 ED-10 冲突流程。

- `[Save]`、`Ctrl+S`、自动保存和 `ProjectManager::saveProject()` **先按活动文档分流**。Prefab 只调用拟增 `PrefabUtility::savePrefabMode()`，无论成功失败都不退出。普通场景走 ED-11；未命名不能写入临时路径。保存完成后只标记对应版本的 Prefab 保存点，不发送清理主场景的 `kEvtModifyScene(false)`。自动保存默认关，在完整编辑事务结束后合并，失败暂停并显示重试。
- `< Back`、关闭/切换工程、退出应用统一由 ED-10 守卫。先等待在途保存；仍 dirty 时选择 Save / Don't Save / Cancel。文档干净、Save 成功且版本未变或明确放弃剩余改动，才可调用修订后的 `exitPrefabMode(false)`；Cancel、只读写入失败、版本冲突或其他保存失败保留临时场景、修改、栈与选集，不继续关闭。已成功保存的版本不会因随后 Don't Save 被撤销。关闭工程须在释放任何文档前完成主文档的独立守卫，计入待同步的实例改动。
- 退出前预检主场景可恢复、已提交模板的实例同步计划可用，解除临时 UI 引用；Core 解绑临时根、恢复原 `currentScene` 和主 `runtimeScene`、复挂主根，编辑器重绑 Game RT 并校验。确认成功才释放临时场景，恢复主文档、视口、可解析锁定和选集。失败按 Core 协议留场或从 ED-10 恢复点重建，不得继续清空主场景。

### 3.3 模板与主场景实例同步

`PrefabModeController` 复用 ED-02 `EditorObjectSnapshot` 采集模板基线，在 TinyEditor 会话内维护模板 GameObject/Component UUID 与临时编辑 UUID 的双向映射。进入前规划最终身份和引用，交 Core 延迟初始化并挂载。保存保留源资产和存续模板身份，新增节点/组件只分配一次模板 UUID；重命名、改父或重排不换键。不能把克隆树直接当缓存模板或用名称/索引猜对应关系。

在写盘前基于旧模板捕获主场景中 `getSourcePrefabUUID()` 匹配的各实例差异，预检结构和属性合并；每次成功保存登记最新已提交版本，挂起主场景在恢复前统一同步，即使最后一次退出选的是 Don't Save。处理子树与组件增删、顺序和父级变化，保留存续实例 UUID、外部引用及本地覆盖；重建模板映射和序列化双数组，再重放 `Modifications`。删除命中覆盖、本地新增对象失去父级、类型变化或不支持的嵌套/Variant 时提示冲突并阻断，不静默删改。

在 ED-17 的退出任务内，由 `EditorEditService` 按 ED-10 授权的主文档身份执行一次同步，不另投任务，不开放挂起文档的普通编辑入口。仅当主场景可序列化数据实际变化时发布一条历史，ED-10 依保存点更新 dirty；单纯切换不变脏。Undo 同步不能改写已保存的源资产，恢复旧实例值时保留其相对新模板的差异。成功发 `kEvtPrefabInstanceChanged` 并重建选集/Inspector；同步失败按 ED-02 §6 恢复整组实例，保留已保存版本与待同步记录，不伪报已回到主场景。

---

## 4. 阶段 B：Inspector 进阶能力（`UIInspectorWindow` + `ImPropertyDrawer`）

### 4.1 面板 `Lock` 锁定按钮
- 在 `UIInspectorWindow` 标题栏右侧（或 Header 顶部最右侧）增加锁形开关按钮 `[Unlock / Lock]`；
- 开启 `mIsLocked = true` 时：
  - 保存阶段 A 的 `SelectionKey`，仅忽略后续用户改选，不阻拦 `SelectionManager` 更新；锁定物体后仍可在 Project 浏览贴图、材质、模型并逐个拖入属性槽；
  - 绘制和写入前按工程、文档与 UUID 解析目标。删除、代次失效时解锁清空；切文档先挂起锁，恢复时重新验证。销毁前同步解绑和插件卸载通知不能被 Lock 屏蔽。解锁后显示当前选集。

### 4.2 多选混合编辑（Multi-Object Editing）
当同一活动文档中选中多个有效 GameObject 且 Inspector 未锁定时：
1. **Header**：显示 `"<N> GameObjects Selected"`，Active 复选框呈现三态（全开 / 全关 / 混合 `-`），点击后通过绑定完整选集的 `EditorPropertyHandle` 提交一次，由服务在安全点切换全部选中物体；
2. **公共组件交集展示**：计算所有选中 `GameObject` 都共同拥有的 `Component` 类型交集（如 `Transform3D`、`Geometry`、`PointLight`）；同类型多实例须能唯一对应，歧义时禁用该组编辑，不能按无序表首项写入；
3. **混合值（Mixed Value）渲染**：
   - 对交集组件的每个 RTTR 属性，比对所有选中对象的当前值：
     - 全部相等 → 正常显示该值；
     - 存在差异 → 使用 ImGui `ImGuiItemFlags_MixedValue` 显示 `"—"`（虚线混合态）；
   - 一次字段编辑使用同一个多目标 `EditorPropertyHandle`，由 `EditorEditService` 预检写权限与类型、保存各目标原值及覆盖，确认时提交一次。任一失败、取消或目标失效整批还原。`Transform3D` 拖拽按起始快照计算增量 `delta`，父子同选避免重复变换，保留相对间距。

### 4.3 Prefab Override 逐属性高亮与单属性 `Revert` / `Apply`
1. **覆盖缓存**：从 `PrefabUtility::getPrefabRoot` 解析实例及模板映射；先核对映射完整性，再用 `PrefabOverrideUtil::collectOverrides(sourcePrefab, prefabInst, mCurrentOverrides)` 收集差异。按文档、实例、模板版本隔离缓存；编辑、同步及 Undo 后失效。缺映射不视为“无覆盖”。
2. **视觉高亮**：在 `ImPropertyDrawer::drawProperty` 绘制每个属性前，查询 `(templateUUID, propName)` 是否在 `mCurrentOverrides` 中：
   - 若命中覆盖，在属性行最左侧绘制 **2px 亮蓝色竖条**，属性标签加粗或蓝字高亮。模板键必须定位具体 GameObject 或组件；属性路径按现有反射属性粒度，不承诺能独立覆盖向量分量。
3. **属性右键菜单（逐项精准控制）**：
   - 在带覆盖的属性行上右键，弹出上下文菜单：
     - **`Revert '<PropName>'`**：按模板 UUID 和反射属性查原值，通过 `EditorEditService` 一次提交属性恢复和对应 `Modifications` 清除；属性前后值与覆盖记录一起撤销/重做。现有 `PrefabInstance::revert` 在部分失败路径仍会删记录，不能直接当作事务。
     - **`Apply '<PropName>' to Prefab '<PrefabName>'`**：仅对单个明确可写目标开放。确认会改源资产，校验 ED-10 未有冲突编辑；只在隔离候选中用 `PrefabOverrideUtil::writeModificationToObject` 写该项，复用 Prefab 保存流程、ED-09 文件事务及 §3.3 的实例合并策略，在当前主文档内同步。成功后清来源实例该项，其他实例保留各自覆盖；失败不清覆盖、不污染缓存模板。不能调用全量 `applyToPrefabAsset()` 代替。场景 Undo 不回滚已写盘的 `.tprefab`。

现有 Apply All / Revert All 也需走同一验证与回滚路径，未接入前禁用不安全入口。结构冲突、无损编解码不可用、只读、嵌套边界不明或多选来源不同均禁用逐项操作并提示原因。

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/SelectionManager.h` / `.cpp`、`EditorEventDefine.h` | 新增/修改 | 阶段 A 类型化选择、兼容通知与 `EditorApp` 启停 |
| `source/Editor/TinyEditor/PrefabModeController.h` / `.cpp` | 新增 | 帧末进入、独立保存、退出、文档挂起与实例同步 |
| `source/Editor/TinyEditor/ProjectManager.cpp`、`EditorSceneImpl.cpp` | 修改 | 保存分流、双场景绑定与 RT 校验 |
| `source/Core/{Include,Source}/Component/`、`Resource/` | 配套 | `PrefabUtility`、模板快照、映射与可回滚写回，见 Core 任务 |
| `source/Editor/TinyEditor/UIHierarchyWindow.h` / `.cpp` | 修改 | 支持 Ctrl/Shift 多选高亮、顶部蓝色 Prefab Mode 面包屑与 Auto Save 条 |
| `source/Editor/TinyEditor/UIInspectorWindow.h` / `.cpp` | 修改 | 新增 `Lock` 按钮、多选公共组件混合编辑、`[Open Prefab]` 按钮 |
| `source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.h` / `.cpp` | 修改 | 支持混合态 `"—"` 显示、Prefab Override 蓝条高亮与单属性右键 `Revert` / `Apply` |
| `source/Editor/TinyEditor/UIMainWindow.cpp` & `UIProjectWindow.cpp` | 修改 | 接通 `Select All / Deselect / Select Children / Invert / Make Parent` 与双击 `.tprefab` 进隔离模式 |

---

## 6. 验收测试清单

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorPrefabModeTests`（置于 `source/Tests/EditorPrefabMode/`），覆盖 `SelectionManager` 多选/域切换/失效清理（V1、V9）、多选混合属性编辑单次 Undo（V2）、Prefab Mode 进出/保存/失败留场与实例同步/冲突拦截（V4–V8）；同步回归 Core 前置单测 `CorePrefabModeTests`、`CoreEditorObjectLifecycleTests` 与 `EditorUndoRedoTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreEditorObjectLifecycleTests CorePrefabModeTests EditorUndoRedoTests EditorPrefabModeTests
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CorePrefabModeTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\EditorPrefabModeTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（涉及创建与修改 `.tprefab`，使用副本）**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify`，启动编辑器在 `SimpleScene.tscene` 中选中 `Cube` 或新建层级对象制作至少 1 个 `.tprefab` 并实例化 2 个副本（用于验证 V4–V8），同时在 `SimpleScene.tscene` 中创建 3 个 `PointLight` 实测 V1–V3 多选混合编辑与 Inspector `Lock`：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```

### 6.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | `Ctrl+A` 全选、`Shift+D` 取消、`Shift+C` 选子级、`Ctrl+I` 反选、Hierarchy 中 `Ctrl`/`Shift` 多选 | 选集与 Hierarchy 高亮、Scene 包围盒高亮 100% 同步 |
| **V2** | 多选 3 个不同位置的 `PointLight`，批量改 Intensity，再改 Color | 不同值显示混合态 `"—"`；一次 Undo 只撤销 3 盏灯的 Color，再撤销恢复各自 Intensity |
| **V3** | 锁定 Inspector 的 `Lock` 按钮 → 在 Project 切多个文件夹拖贴图进材质槽 | 面板锁定不跳走，拖放顺畅；若被锁物体被删，面板安全自动解锁无崩溃 |
| **V4** | 双击 `.tprefab` 进入 Prefab Mode → 添加子物体与改色 → 点 `Save` 与 `< Back` 返回主场景 | 顶部蓝条清晰可见；返回主场景后原主场景完好无损，场景中引用该 Prefab 的实例同步更新 |
| **V5** | 分别对 `Color` 点 `Revert`、对 `Position` 点 `Apply to Prefab` | 覆盖蓝条准确；单项还原连同覆盖可撤销；单项 Apply 不写入其他覆盖 |
| **V6** | 主场景未命名或 dirty，进出、取消退出、注入进入失败 | 主栈与保存点、选集、锁和相机正确恢复，宿主不变、业务根唯一、挂起树无更新 |
| **V7** | Ctrl+S、自动保存、返回时保存分别遇到只读、写满或外部冲突 | 保留 Prefab 临时树、选集、dirty 与 Undo，主场景文件不变；重试成功仍可继续编辑 |
| **V8** | 连续保存后再改并放弃，两个实例含不同覆盖、增删组件和子节点 | 同步最后成功版本；存续模板/实例 UUID 稳定，重开后映射和覆盖正确；冲突不半提交 |
| **V9** | 阶段 A 单独接入 ED-09，切换选择域、刷新资产树、删除活动项、切工程 | 无悬空指针、重复事件和跨代次选中，阶段 B 未启用也能使用 |
