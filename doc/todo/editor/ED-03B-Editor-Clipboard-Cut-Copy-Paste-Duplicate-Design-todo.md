# ED-03B 系统设计文档：编辑器剪贴板与 Cut / Copy / Paste / Duplicate 体系

> **对应任务**：`ED-03B`（从 `ED-03` 中抽离并升级为独立系统级设计，服务 `Edit` 菜单、Hierarchy 右键菜单与 Inspector 组件菜单）  
> **前置协同**：
> - `ED-01`（焦点作用域路由：`Ctrl+X` / `Ctrl+C` / `Ctrl+V` / `Ctrl+D` 尊重 `io.WantTextInput` 与当前聚焦窗口）
> - `ED-03`（`UndoManager`、`ScopedUndoTransaction`、`UndoSnapshotStream`、`UndoSubtreeBundle`、`GameObjectLifecycleOp`、`ComponentLifecycleOp`、`ComponentSnapshotOp`）  
> **覆盖缺失菜单项**：
> - `Edit -> Cut`（`ID_MENU_ITEM_CUT`，`Ctrl+X`）
> - `Edit -> Copy`（`ID_MENU_ITEM_COPY`，`Ctrl+C`）
> - `Edit -> Paste`（`ID_MENU_ITEM_PASTE`，`Ctrl+V`）
> - `Edit -> Duplicate`（`ID_MENU_ITEM_DUPLICATE`，`Ctrl+D`）
> - 扩展覆盖（同一剪贴板体系自然承载）：
>   - Hierarchy 右键 `Paste As Child`
>   - Inspector 组件右键 `Copy Component` / `Paste Component Values` / `Paste Component As New`  
> **涉及模块**：`source/Editor/TinyEditor/`（零平台相关代码，复用 `BinSerializer` 与 `RttrArchive`）  
> **预估工作量**：2.0 人日  
> **文档状态**：待实施

---

## 1. 为什么 Cut / Copy / Paste / Duplicate 需要独立做系统设计？

表面上看，复制粘贴似乎只需要调一次 `GameObject::clone()`，但在真实 3D 场景编辑器中，如果只写简单 `clone()`，会立刻暴露出 **7 个经典工程难题**：

1. **原对象已销毁（Cut 后粘贴 / Copy 后删除原物体再粘贴 / 跨场景粘贴）**：若剪贴板只存 `GameObject` 的 `UUID` 或指针，Cut 或切换场景后立刻无法 Paste，更无法连按 5 次 `Ctrl+V` 贴出 5 份。
2. **UUID 冲突与内部引用断裂**：每次 Paste/Duplicate 必须给整棵子树分配全新的 `GameObject` 与 `Component` UUID，**同时**必须重写子树内部所有指向自身节点的 UUID 引用（如 `TransformNode::mChildrenUUID`、`PrefabInstance::mTemplateToInstanceMap`、以及未来脚本字段中的节点引用），而指向外部**磁盘资产**的 UUID（Mesh / Material / Texture / Prefab 资产）则**绝对不能改动**！
3. **Prefab 实例复制语义**：
   - 复制整个 **Prefab 实例根** → 粘贴/Duplicate 后应**保留与源 Prefab 的链接**（仍是同一个 Prefab 的独立实例，同时保留当前的 Override 修改，并将 `TemplateToInstanceMap` 的值全部映射到新实例对象！）；
   - 仅复制 Prefab 实例内部的**某个局部子节点** → 它不再构成完整 Prefab 实例，粘贴后必须成为普通独立 `GameObject`（剥离失效 Prefab 链接）。
4. **多选时的祖先-后代重叠（Selection Ancestor Pruning）**：当未来支持多选（`ED-15`）同时选中了父节点 `A` 和其子节点 `B`：
   - 直接逐个 Copy/Duplicate 会把 `B` 克隆两遍（一遍在 `A` 子树里，一遍独立在外）；
   - 直接逐个 Cut/Delete 会对 `B` 触发二次销毁崩溃！
5. **同级命名去重与智能递增**：不能把 `Cube (1)` 复制成 `Cube (1) (1)`，也不能跟目标父节点下已有的兄弟节点重名混乱。
6. **多上下文焦点路由**：光标在 Inspector 文本输入框里按 `Ctrl+C`/`Ctrl+V` 必须是复制文本，不能把场景里的 3D 物体贴出来；在 Hierarchy 选节点按 `Ctrl+C` 复制物体；在 Inspector 组件头菜单点 `Copy Component` 复制组件。
7. **与 Undo/Redo、帧末安全点及热重载的强一致性**：Cut = `Copy + Delete` 必须在一次 `Undo` 中原样恢复原 UUID 子树；连续 Paste 3 次必须产生 3 条独立可撤销记录；Game Plugin 热重载后，剪贴板中若含旧 DLL 自定义 `Behaviour` 的未反序列化字节流能天然安全兼容（因为存的是纯 `T3DB` 字节而非旧 DLL 对象指针！）。

---

## 2. 总体分层架构

```
┌────────────────────────────────────────────────────────────────────────────┐
│                        焦点敏感命令入口 (ED-01 驱动)                          │
│   Edit 菜单 (Cut/Copy/Paste/Duplicate) │ Hierarchy 右键 │ Inspector 组件右键  │
└────────────────────────────────────┬───────────────────────────────────────┘
                                     ▼
┌────────────────────────────────────────────────────────────────────────────┐
│                    ClipboardActionRouter (操作编排器)                        │
│  1) 上下文判定：TextInput 放行 ImGui │ Hierarchy/Scene 路由对象 │ Inspector  │
│  2) 祖先剪枝 (pruneNestedSelection)                                         │
│  3) 封装 ScopedUndoTransaction + 帧末安全点调度                              │
└──────────────┬───────────────────────────────────────┬─────────────────────┘
               ▼                                       ▼
┌──────────────────────────────────────┐ ┌───────────────────────────────────┐
│   EditorClipboard (Singleton)        │ │    SubtreeCloner & UUIDRemapper   │
│  • 内存多态载荷 ClipboardPayload      │ │  • 离线序列化 (BinSerializer)     │
│    1. GameObjectSubtreesPayload      │ │  • 递归重生成 UUID + 构建 Old→New  │
│    2. ComponentPayload               │ │    UUID 映射表                     │
│    3. PropertyValuePayload (预留)    │ │  • 修复 mChildrenUUID /           │
│  • 支持跨场景存活、多次重复 Paste     │ │    PrefabInstanceMap / 内部引用    │
│  • 记录来源信息 (originScenePath等)  │ │  • 同级智能去重命名 (Name (N))    │
└──────────────────────────────────────┘ └───────────────────────────────────┘
```

### 2.1 单例与生命周期规范
- `EditorClipboard` 继承 `public Allocator, public Singleton<EditorClipboard>`，无 `static` 成员变量；
- 在 `EditorApp::startup()` 创建，在 `EditorApp::shutdown()` 先 `clear()` 再销毁；
- **场景切换时不清空**（从而天然支持 **跨场景 Copy → Open Scene B → Paste**！）；
- **关闭工程（`closeProject()`）时清空**（避免跨工程引用失效的资产 UUID）。

---

## 3. 核心数据结构设计

文件位置：`source/Editor/TinyEditor/Clipboard/EditorClipboard.h` / `.cpp`

### 3.1 多类型剪贴板载荷（统一模型，易扩展）

```cpp
enum class ClipboardPayloadType : uint8_t
{
    kNone,
    kGameObjectSubtrees, ///< 一棵或多棵 GameObject 子树（Hierarchy / Scene Cut & Copy）
    kComponent,          ///< 单个组件快照（Inspector Copy Component）
    kPropertyValue,      ///< 单个 RTTR 属性值（预留给 Inspector 属性右键 Copy/Paste）
};

struct SerializedSubtreeEntry
{
    UUID            originalRootUUID   {UUID::INVALID};
    UUID            originalParentUUID {UUID::INVALID};
    String          rootName           {};
    bool            wasPrefabRoot      {false};         ///< 原节点是否为 Prefab 实例根
    TArray<uint8_t> subtreeBin         {};              ///< UndoSubtreeBundle 的 T3DB 二进制字节流
};

struct GameObjectSubtreesPayload
{
    TArray<SerializedSubtreeEntry> entries;
    bool   isFromCut         {false};  ///< true 表示来源是 Cut（辅助 UI 虚显/状态提示）
    String sourceScenePath   {};       ///< 来源场景路径（便于调试与粘贴目标判断）
};

struct ComponentPayload
{
    String          componentTypeName {}; ///< RTTR 完整类名，如 "Tiny3D::PointLight"
    bool            isTransform       {false};
    TArray<uint8_t> componentBin      {}; ///< T3DB 二进制快照（供 Paste Component As New）
    TMap<String, RTTRVariant> propBag {}; ///< 属性值表（供 Paste Component Values 原地覆写）
};
```

> **为什么剪贴板存 `T3DB` 二进制字节流，而不是存内存 `GameObjectPtr` 副本？**
> 1. **零引擎表污染**：内存 `GameObjectPtr` 里的所有 `Component` 都会占用全局 `Component::msComponents` 槽位、还会持有 GPU 资源引用；纯字节流在剪贴板里只占几 KB 内存，完全游离于引擎对象图之外；
> 2. **热重载免疫**：业务 C++ DLL 卸载重编后，字节流里只存着类名与字段值，下次 Paste 时按新 DLL 注册的 RTTR 类型反序列化（自动前向兼容增删字段），绝对不会因旧 DLL 虚表指针失效而崩溃！
> 3. **与 `ED-03` Undo 完全同构**：直接复用 `UndoSnapshotStream` 与 `UndoSubtreeBundle`，一份序列化代码双处复用！

### 3.2 `EditorClipboard` 公开接口

```cpp
class EditorClipboard : public Allocator, public Singleton<EditorClipboard>
{
public:
    EditorClipboard() = default;
    ~EditorClipboard() = default;

    ClipboardPayloadType getPayloadType() const { return mType; }
    bool isEmpty() const { return mType == ClipboardPayloadType::kNone; }
    bool hasGameObjects() const { return mType == ClipboardPayloadType::kGameObjectSubtrees && !mSubtrees.entries.empty(); }
    bool hasComponent() const { return mType == ClipboardPayloadType::kComponent && !mComponent.componentTypeName.empty(); }

    void setGameObjectSubtrees(GameObjectSubtreesPayload &&payload);
    const GameObjectSubtreesPayload &getGameObjectSubtrees() const { return mSubtrees; }

    void setComponent(ComponentPayload &&payload);
    const ComponentPayload &getComponent() const { return mComponent; }

    void clear();

private:
    ClipboardPayloadType      mType {ClipboardPayloadType::kNone};
    GameObjectSubtreesPayload mSubtrees {};
    ComponentPayload          mComponent {};
};

#define EDITOR_CLIPBOARD (EditorClipboard::getInstance())
```

---

## 4. 四大核心算法详解

### 4.1 算法一：选中集合祖先剪枝（`pruneNestedSelection`）

在执行 `Copy` / `Cut` / `Duplicate` 前，对输入选中列表 `TArray<GameObject*> selected` 做统一预处理：
1. 剔除空指针与场景根节点（`EDITOR_SCENE.isSceneRoot(go->getTransformNode())`）；
2. 将所有选中节点的 `UUID` 存入哈希集 `selectedSet`；
3. 对每个节点 `go`，沿 `TransformNode::getParent()` 向上追溯到根：若途中遇到任一祖先也在 `selectedSet` 中，则**丢弃** `go`（因为它已随祖先子树被整体包含）；
4. 按节点在场景树中的先序遍历位置排序输出，保证粘贴后多节点保持原有相对顺序。

### 4.2 算法二：子树反序列化 + 全量 UUID 重映射（`materializeSubtreeWithNewUUIDs`）

这是整个复制粘贴体系最核心、最容易踩坑的环节。将一棵 `SerializedSubtreeEntry` 实例化进当前场景时，**严禁**直接保留原始 UUID 挂入场景，标准流程如下：

1. **离线反序列化为临时隔离对象图**：
   - 使用 `BinSerializer` 从 `entry.subtreeBin` 反序列化出 `UndoSubtreeBundle`（注意按 `ED-03` 红线 5 清理默认构造产生的临时 `Scene::mGameObjects` 脏键）；
   - 找到临时子树根 `tempRoot`。
2. **深拷贝生成全新 UUID + 采集 `OldUUID -> NewObject` 映射表**：
   - **巧妙复用引擎现成能力**：直接对 `tempRoot` 调用 **`tempRoot->clone(&oldToNewMap)`**（核验 `source/Core/Source/Kernel/T3DGameObject.cpp:194-272`：`GameObject::clone(TemplateInstanceMap *outMap)` 已经完整实现了递归克隆整棵子树、为每个 `GameObject` 与 `Component` 生成全新唯一 UUID、挂载 `mTransformNode`、构建父子链表，并在 `outMap` 中记录了每一个旧 `UUID -> 新 Object*` 的精确映射！）；
   - 立即销毁并排空 `tempRoot` 临时对象（`GameObject::destroy(tempRoot); GameObject::destroyComponents(); GameObject::destroyGameObjects();`）。
3. **重修内部引用与 Prefab 关系**：
   - **Case A：Prefab 实例根（`entry.wasPrefabRoot == true`）**：
     - 检查新根上的 `PrefabInstance` 组件；
     - `sourcePrefabUUID` **保持原值不变**（指向磁盘上的 `.tprefab` 资产）；
     - 遍历原 `TemplateToInstanceMap`（`templateUUID -> oldInstanceUUID`）：对每一项在 `oldToNewMap` 中查到新生成的 `newInstanceObj->getUUID()`，重写 `TemplateToInstanceMap` 为 `templateUUID -> newInstanceUUID`！
     - 结果：复制出来的 Prefab 实例仍然是 100% 合法的独立 Prefab 实例，Override 高亮、`Apply All`、`Revert All` 全部正常工作！
   - **Case B：Prefab 内部非根子节点（`entry.wasPrefabRoot == false`）**：
     - 若新子树根上意外带有 `PrefabInstance`，移除之，使其成为干净的独立普通 `GameObject`。
   - **Case C：子树内 `Component` 资源与特殊组件后处理**：
     - 遍历新子树所有组件：
       - 调用 `comp->onLoadResource(T3D_ASSET_MGR.getArchive())` 确保 `Geometry` / `SkinnedGeometry` / `Skybox` 渲染资源就位；
       - 若含 `Camera`，登记进 `Scene::addCamera` 并置重绑 Game RT 标志；
     - 若 `Behaviour` 存在反射字段为 `UUID` 类型且无 `"ASSET_TYPE"` 元数据、且其值命中 `oldToNewMap`（表示脚本引用了同子树内的另一个节点或组件），自动重映射为新 UUID！
     - 所有带有 `"ASSET_TYPE"` 元数据或未命中 `oldToNewMap` 的 UUID（即资产 UUID 或场景外部对象引用）**保持原样不动**。

> **性能捷径（用于 `Duplicate`）**：`Duplicate`（`Ctrl+D`）时源节点就在当前场景内存中存活，无需先序列化再反序列化，可直接对源节点调 `src->clone(&oldToNewMap)` + 执行步骤 3 重修 Prefab 映射与资源加载，随后为 `Undo` 录制一份 `GameObjectLifecycleOp(kCreate)` 快照即可！

### 4.3 算法三：粘贴目标父节点与兄弟顺序决策（对齐 Unity / Unreal）

| 操作 | 目标父节点 `targetParent` | 插入位置 `siblingIndex` |
|------|--------------------------|------------------------|
| **`Duplicate` (`Ctrl+D`)** | 每个源节点各自的 `src->getParent()`（紧跟原物体同级） | 紧排在源节点之后（`srcIndex + 1`） |
| **`Edit -> Paste` (`Ctrl+V`)**（当选中了普通节点 `S`） | • **Unity 风格（推荐）**：`S->getParent()`（与选中节点同级），且若连续多次 `Ctrl+V` 不会越贴越深嵌套成俄罗斯套娃！<br/>• 若选中了场景根节点或无选中：场景根节点 `EDITOR_SCENE.getRootTransform()` | 紧排在 `S` 之后（若挂根节点则追加末尾） |
| **Hierarchy 右键 `Paste As Child`** | 当前右键选中的节点 `S` 本身（强制作为子物体贴入） | 追加为 `S` 的最后一个子节点 |
| **跨场景 Paste（原父节点不存在）** | 当前选中节点父级，否则场景根节点 | 末尾 |

### 4.4 算法四：同级智能去重命名（`makeUniqueSiblingName`）

避免产生丑陋的 `Cube (1) (1)`：
1. 用正则或简易后缀解析提取名称基干 `baseName`：
   - 若原名形如 `"<base> (<digits>)"`（如 `"Cube (2)"`），剥离末尾 `" (2)"` 得到 `baseName = "Cube"`；否则 `baseName = name`。
2. 收集 `targetParent` 下所有现有直接子节点的名称集合 `existingNames`：
   - 若原 `name` 本身在 `existingNames` 中不存在（例如从场景 A 复制 `"Hero"` 粘贴到空场景 B，或 Cut 后贴到新父节点下），**直接保留原名 `"Hero"`**！
   - 若已存在冲突，从 `n = 1` 开始依次探测 `"<baseName> (1)"`、`"<baseName> (2)"`... 直到找到第一个不在 `existingNames` 中的名字。

---

## 5. 四大主菜单操作 + 组件级复制粘贴完整执行流

所有写操作启用前提：`PROJECT_MGR.isProjectOpened() && !PLAY_MODE_CTRL.isPlaying() && !PLAY_MODE_CTRL.isBuildInFlight()`。

### 5.1 `Edit -> Copy`（`ID_MENU_ITEM_COPY`, `Ctrl+C`）
- **启用条件**：Hierarchy/Scene 选中至少 1 个非根 `GameObject`（**Play 态也允许 Copy**，与 Unity 一致，方便把 Play 态调试好的物体参数带回编辑态粘贴！）。
- **流程**：
  1. `pruneNestedSelection(selected)`；
  2. 为每棵子树收集 `UndoSubtreeBundle` 并用 `BinSerializer` 写入 `SerializedSubtreeEntry`（同时记录 `wasPrefabRoot`）；
  3. 存入 `EDITOR_CLIPBOARD.setGameObjectSubtrees(payload)`（`isFromCut = false`）；
  4. 不修改场景、不入 Undo 栈。

### 5.2 `Edit -> Cut`（`ID_MENU_ITEM_CUT`, `Ctrl+X`）
- **启用条件**：选中至少 1 个非根 `GameObject` 且非 Play 态。
- **流程**（投递至 `T3D_AGENT.postFrameEndTask` 安全点）：
  1. 先执行与 `Copy` 相同的序列化并写入 `EDITOR_CLIPBOARD`（标记 `isFromCut = true`）；
  2. 开启 `ScopedUndoTransaction("Cut " + summaryName)`；
  3. 对剪枝后的每棵子树，录制 `GameObjectLifecycleOp(kDelete)` 并执行安全删除 + flush 延迟销毁队列；
  4. 刷新 Hierarchy 与清空无效选中；
  5. **用户语义**：此后用户可按 `Ctrl+V` 贴到新父节点下（甚至连续多次 `Ctrl+V`），也可按 `Ctrl+Z` 一键让原物体带原 UUID 回到原处！

### 5.3 `Edit -> Paste`（`ID_MENU_ITEM_PASTE`, `Ctrl+V`）与 `Paste As Child`
- **启用条件**：`EDITOR_CLIPBOARD.hasGameObjects()` 且非 Play 态。
- **流程**（投递至 `T3D_AGENT.postFrameEndTask` 安全点）：
  1. 确定 `targetParent` 与插入位置；
  2. 开启 `ScopedUndoTransaction("Paste " + summaryName)`；
  3. 对 `EDITOR_CLIPBOARD` 中每条 `SerializedSubtreeEntry`：
     - 调用 `materializeSubtreeWithNewUUIDs` 生成全新 UUID 子树并修复 Prefab/内部引用；
     - 调用 `makeUniqueSiblingName(targetParent, entry.rootName)` 赋新名；
     - 用 `attachChildAtIndex` 挂入 `targetParent`；
     - 录制 `GameObjectLifecycleOp(kCreate)`（记录该次新生成的 UUID 与快照，保证后续 Undo/Redo 精确无误！）；
  4. 若有 `Camera` 调用 `EDITOR_SCENE.bindGameRenderTarget()`；调用 `syncHierarchyActiveState()`；
  5. 刷新 `UIHierarchyView` 并**自动选中新粘贴出的根节点**；
  6. **剪贴板保留规则**：Paste 完成后**不清空**剪贴板（无论来源是 Copy 还是 Cut，均支持连续 `Ctrl+V` 贴多份，Cut 标记可在首次 Paste 后复位为 `isFromCut = false`）。

### 5.4 `Edit -> Duplicate`（`ID_MENU_ITEM_DUPLICATE`, `Ctrl+D`）
- **启用条件**：选中至少 1 个非根 `GameObject` 且非 Play 态。
- **关键区别**：**绝不覆写 `EDITOR_CLIPBOARD`**！（用户剪贴板里之前 Copy 的内容不能被 `Ctrl+D` 冲掉，这是 Blender / Unity / UE 的统一标准。）
- **流程**（帧末安全点）：
  1. `pruneNestedSelection(selected)`；
  2. 开启 `ScopedUndoTransaction("Duplicate " + summaryName)`；
  3. 对每个选中节点，直接在内存中 `src->clone(&oldToNewMap)` + 重修 `PrefabInstance` 映射与内部 UUID 引用 + 加载渲染资源；
  4. 调用 `makeUniqueSiblingName` 重命名并插在 `src` 紧后方的 `siblingIndex + 1`；
  5. 录制 `GameObjectLifecycleOp(kCreate)`；
  6. 刷新 Hierarchy 并**将选中切换为新克隆出的节点**（方便用户 `Ctrl+D` 后立刻拖 Gizmo 移开副本！）。

### 5.5 延伸能力：Inspector 组件级 Copy / Paste（同一剪贴板无缝承载）
在 `UIInspectorWindow` 的组件折叠头右键菜单（已有 `Reset` / `Remove`）中顺手增加 3 项，复用 `EditorClipboard` 的 `ComponentPayload`：
1. **`Copy Component`**：同时采集 `BinSerializer` 快照与 `UNDO_MGR.captureComponentProperties(comp)` 存入 `EDITOR_CLIPBOARD`；
2. **`Paste Component Values`**（仅当目标组件与剪贴板组件**RTTR 类型完全一致**时启用）：开启 `ScopedUndoTransaction("Paste Component Values")`，用 `ComponentSnapshotOp` 将 `propBag`（跳过 `"UUID"`）原地写入目标组件并按需重载资产（例如把物体 A 调好的 `Transform3D` 或 `PointLight` 参数一键贴给物体 B！）；
3. **`Paste Component As New`**（仅当剪贴板为非 `TransformNode` 组件，且目标 `GameObject` 非空时启用）：反序列化并赋予新 UUID 挂载到目标 `GameObject`，录制 `ComponentLifecycleOp(kAdd)`。

---

## 6. 与 `ED-01` 快捷键焦点路由的协同规则

为了防止 `Ctrl+C / X / V / D` 误伤文本编辑或错乱触发，严格遵守三级焦点优先级：

1. **最高优先级 — ImGui 文本输入态（`ImGui::GetIO().WantTextInput == true`）**：
   - `ED-01` 自动放行，完全交由 ImGui 原生 `InputText` 处理文本剪切/复制/粘贴；
2. **中优先级 — `UIProjectWindow` 聚焦时**：
   - 本阶段不做磁盘资产 Cut/Copy/Paste（未来若扩展资产复制可在此分支独立路由，当前不误操作场景物体）；
3. **默认编辑焦点 — `UIHierarchyWindow` / `UISceneWindow` / `UIInspectorWindow`（非文本输入）**：
   - `Ctrl+X / C / V / D` 统一路由到 `ClipboardActionRouter` 执行场景 `GameObject` 的 Cut / Copy / Paste / Duplicate。

---

## 7. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/Clipboard/EditorClipboard.h` / `.cpp` | 新增 | `EditorClipboard` 单例与多类型 Payload 定义 |
| `source/Editor/TinyEditor/Clipboard/SubtreeClipboardUtil.h` / `.cpp` | 新增 | `pruneNestedSelection`、`materializeSubtreeWithNewUUIDs`、`remapPrefabInstanceAndInternalRefs`、`makeUniqueSiblingName` |
| `source/Editor/TinyEditor/Clipboard/ClipboardActionRouter.h` / `.cpp` | 新增 | 统一编排 `cut` / `copy` / `paste` / `pasteAsChild` / `duplicate` 及组件级 Copy/Paste，联动 `UndoManager` 与帧末安全点 |
| `source/Editor/TinyEditor/EditorApp.h` / `.cpp` & `CMakeLists.txt` | 修改 | 管理 `EditorClipboard` 生命周期（`closeProject` 清空，切换场景保留）并加入编译 |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 接通 `Edit -> Cut / Copy / Paste / Duplicate` 到 `ClipboardActionRouter` |
| `source/Editor/TinyEditor/UIHierarchyWindow.cpp` | 修改 | 右键菜单挂接 `Cut / Copy / Paste / Paste As Child / Duplicate` |
| `source/Editor/TinyEditor/UIInspectorWindow.cpp` | 修改 | 组件头右键增加 `Copy Component` / `Paste Component Values` / `Paste Component As New` |

---

## 8. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 选中含 3 层子物体、带 Mesh+Material 和 Camera 的节点执行 `Copy (Ctrl+C)` → 删除原节点 → 连按 3 次 `Paste (Ctrl+V)` | 连续生成 3 份完全独立的新 UUID 子树，命名自动为 `Name` / `Name (1)` / `Name (2)`，渲染材质与相机完全正常，无任何 `msComponents` UUID 冲突 |
| **V2** | 在场景 A `Copy` 一个物体 → `File -> Open Scene` 切到场景 B → 按 `Ctrl+V` | 跨场景粘贴成功，原物体完整出现在场景 B 中且可 Undo |
| **V3** | 选中物体执行 `Cut (Ctrl+X)` → 选另一个父节点右键 `Paste As Child` → 连续按两次 `Ctrl+Z` | 第一次 `Ctrl+Z` 撤销粘贴，第二次 `Ctrl+Z` 将原物体以**原 UUID** 完整还原回原父节点与原位置 |
| **V4** | 对 `Prefab` 实例根节点执行 `Duplicate (Ctrl+D)` 与 `Copy/Paste`；再对其内部单个子节点执行 `Copy/Paste` | 整棵 Prefab 实例复制后仍保持蓝字 Prefab 链接且 `Apply/Revert` 正常；内部单子节点粘贴后变为普通独立 `GameObject` |
| **V5** | 先 `Copy` 物体 A，再选物体 B 按 `Ctrl+D` Duplicate，最后按 `Ctrl+V` | Duplicate 产生 `B (1)` 且**未覆盖**剪贴板，随后的 `Ctrl+V` 贴出的依然是物体 A |
| **V6** | Inspector 中对物体 A 的 `Transform3D` 点 `Copy Component` → 选物体 B 的 `Transform3D` 点 `Paste Component Values` → 按 `Ctrl+Z` | 物体 B 变换值精确同步为 A，且一步 `Ctrl+Z` 完整还原 |
| **V7** | 在 Inspector 改名输入框聚焦时按 `Ctrl+C` / `Ctrl+V` | 仅复制/粘贴输入框文本，绝不向场景中粘贴 3D 物体 |
| **V8** | `Copy` 带自定义 C++ `Behaviour` 脚本的物体 → 触发 `Assets -> Compile C++` 热重载 → 按 `Ctrl+V` | 剪贴板字节流按新 DLL RTTR 类型安全反序列化，零崩溃 |
