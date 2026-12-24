# ED-03 设计与实现计划：TinyEditor Undo / Redo 撤销重做系统与 Edit 菜单接线

> **对应任务**：`ED-03`（取代并深化旧草案 `doc/todo/T5-6-Editor-Undo-Redo-And-EditMenu-Plan-todo.md`）  
> **前置协同**：`ED-01`（`doc/todo/editor/ED-01-Editor-Shortcut-System-Design-todo.md` 统一命令表与 `Ctrl+Z` / `Ctrl+Y` 快捷键路由）  
> **涉及模块**：`source/Editor/TinyEditor/`（核心）、`source/Editor/TinyImGui/`（极少辅助）、`source/Core/`（1 处可选最小辅助接口，见 §9）  
> **预估工作量**：4.0 ~ 4.5 人日（分 4 个里程碑渐进交付）  
> **文档状态**：方案已确认，待实施

---

## 1. 设计目标与覆盖范围

### 1.1 核心目标

1. **高覆盖、低侵入**：借助 Tiny3D 已有的 **UUID 体系 + RTTR 反射属性 + `BinSerializer` 二进制归档**，以 **5 种通用原子操作**覆盖场景编辑中 95%+ 的编辑动作，无需为每个组件或每个菜单项手写专属 `Command` 子类。
2. **零悬空指针、零 RHI 崩溃**：Undo 栈内严格禁止持有 `GameObject*` / `Component*` / `SmartPtr` 对象指针，所有目标仅以 `UUID` 寻址；所有结构性变更（增删节点/组件）严格对齐 Tiny3D 的延迟销毁与帧末安全点机制。
3. **丝滑的 ImGui 连续编辑体验**：拖拽 `DragFloat` / `Slider` / `ColorEdit` / `ImGuizmo` 期间实时预览、不刷爆历史栈，松手后合并提交为 **1 条** 历史记录。
4. **与编辑器全生命周期正确联动**：
   - `CleanCursor` 精准驱动场景脏标记（`kEvtModifyScene` / 标题栏 `*` 号），撤销回到上次保存点自动恢复“干净态”。
   - 正确处理 Play Mode、Scene 切换、Project 关闭、Game Plugin 热重载（DLL 卸载/重载）等边界。
   - `Edit` 菜单动态显示操作名（`Undo Move Cube` / `Redo Add Light`），并同步接通 `Cut / Copy / Paste / Duplicate / Rename / Toggle Active State / Frame Selected`。

### 1.2 边界声明（本阶段不做）

- **不覆盖**文件系统资产改动（如 Project 面板重命名/删除磁盘 `.tmesh` / `.tmat` 文件；此类操作涉及磁盘与 `.meta` 同步，业界引擎如 Unity/UE 同样不纳入场景 Undo 栈）。
- **不覆盖** `UIPreferencesWindow` 编辑器偏好设置修改。
- **不包含**磁盘级 Undo 历史持久化（关闭编辑器或切换场景后清空栈）。

---

## 2. 业界参考架构对比与选型结论

在确定 TinyEditor 的方案前，对比了三套最成熟的业界撤销重做架构：

| 维度 | Qt (`QUndoStack` + `QUndoCommand`) | Unity (`Undo` 静态 API) | Unreal Engine (`UTransactor` + `FScopedTransaction`) |
|------|------------------------------------|-------------------------|------------------------------------------------------|
| **核心抽象** | 显式命令模式（`undo()` / `redo()`） | 对象状态快照 Diff（`RecordObject` / `RegisterCompleteObjectUndo`） | 事务缓冲区 + `FArchive` 自动序列化受影响对象前/后快照 |
| **连续操作合并** | `id()` + `mergeWith(const QUndoCommand*)` | `CollapseUndoOperations(group)` + 自动按帧/交互合并 | 一个 `FScopedTransaction` 包裹整次拖拽（`Begin`→`End`） |
| **复合操作** | `beginMacro()` / `endMacro()` | `IncrementCurrentGroup()` / `SetCurrentGroupName()` | `FScopedTransaction` RAII 自动支持嵌套事务 |
| **脏标记联动** | 内建 `cleanIndex` / `setClean()` / `isClean()` | 与 `EditorSceneManager` 脏标记联动 | 与 `UPackage::MarkPackageDirty()` 联动 |
| **结构恢复与派生效力** | 由各命令自行负责 | `RegisterCreatedObjectUndo` / `DestroyObjectImmediate` 内部保留“尸体”对象 | `Modify()` 记录对象生命周期 + 撤销后统一触发 `PostEditUndo()` |
| **优势** | 结构极简、内存小、无黑魔法 | 调用侧零样板、新增属性自动支持 Undo | 事务嵌套最优雅、属性/结构统一走序列化、`PostEditUndo` 解耦派生状态 |
| **短板** | 每个属性都要写 Command 子类会类爆炸 | 依赖托管堆对象托管与内部隐藏池 | 依赖完整 `UObject` GC / Outer 所有权模型，C++ 引擎照搬过重 |

### 选型结论：三层混合架构（Qt 栈管理 + UE 事务与序列化 + Unity 通用原子操作）

结合 Tiny3D 的 **C++17 + RTTR + `SmartPtr` 引用计数 + `UUID` + `BinSerializer` + Dear ImGui 1.90.6** 技术栈，采用如下三层设计：

1. **事务与栈管理层（Qt + UE）**：
   - `UndoManager`（`Allocator` + `Singleton<UndoManager>`）管理线性事务栈、游标 `mCursor`、`mCleanCursor`、容量上限、重入保护。
   - `ScopedUndoTransaction`（RAII）支持任意层级嵌套事务（外层决定名称与提交时机），等价于 UE `FScopedTransaction` 与 Qt Macro。
2. **数据与执行层（Unity + UE）**：
   - 收敛为 **5 种通用原子操作（`UndoOperation`）**，所有目标严格使用 `UUID` 引用，零对象指针。
   - 属性修改走 **RTTR 单属性差量**，批量属性/Reset 走 **RTTR 属性快照表**，节点/组件增删走 **`BinSerializer` 二进制内存快照**（与 `.tscene` / `.tprefab` 共享同一套 `RttrArchive`）。
3. **交互与安全层（ImGui + Tiny3D 专有护栏）**：
   - `ImPropertyDrawer` / `UISceneWindow` Gizmo 维护跨帧连续编辑会话（`IsItemActivated` 捕获旧值 → 拖拽期实时预览 → `IsItemDeactivatedAfterEdit` 提交 1 条事务）。
   - 结构类 Undo/Redo 统一投递至 `T3D_AGENT.postFrameEndTask`（帧末安全点）执行，规避 RHI 渲染线程并发与延迟销毁 UUID 碰撞。
   - 统一 `PostUndoRedo` 派生态修复管线（对标 UE `PostEditUndo`）。

---

## 3. Tiny3D 引擎机制核验与 5 条架构红线

在设计过程中逐一核验了 `source/Core/` 与 `source/Platform/` 的真实实现，以下 **5 条红线** 必须在实现中严格遵守，否则必然触发崩溃或静默数据损坏：

### 红线 1：禁止在 Undo 栈中持有任何 `GameObject*` / `Component*` / `SmartPtr`
- **原因**：节点删除并被真正销毁后，裸指针会悬空；若用 `SmartPtr` 强持有，则会阻止对象析构，导致 `Component::msComponents` 残留旧键、GPU 资源（VertexBuffer/Texture/RenderTarget）泄漏、甚至在场景卸载或 DLL 热重载时崩溃。
- **规则**：所有 `UndoOperation` 只保存 `UUID` 与序列化值/字节流；执行 `undo()` / `redo()` 时通过 `EDITOR_SCENE.getGameObject(goUUID)` 与组件 UUID 动态解析当前活跃实例。

### 红线 2：延迟销毁队列与 `Component::msComponents` UUID 碰撞（极关键）
- **源码实证**：
  - `GameObject::destroy()` 与 `GameObject::removeComponent()` 并不会立刻析构对象，而是放入 `GameObject::msWaitingDestroyComponents` 与 `GameObject::msWaitingDestroyGameObjects`，直到 `Agent::endFrame()` 才调用 `GameObject::destroyComponents()` 和 `GameObject::destroyGameObjects()`。
  - 在 `source/Core/Source/Component/T3DComponent.cpp:63, 104, 125` 中：
    - `Component::Component()` 与 `Component::onPostLoad()` 均使用 `msComponents.emplace(mUUID, this)`（**不会覆盖已存在的同 UUID 键**）；
    - `Component::unregister()`（`msComponents.erase(mUUID)`）**仅在 `onDestroy()` 时调用**。
- **踩坑后果**：若用户刚删除了某个 `GameObject` 或 `Component`（它还躺在延迟销毁队列中，其 UUID 仍占着 `msComponents`），同一帧或队列未清空前立刻执行 Undo 反序列化恢复同 UUID 组件，新的 `msComponents.emplace(mUUID, newComp)` 会**静默失败**；随后帧末 `destroyComponents()` 把该 UUID 从 `msComponents` 中 `erase` 掉，导致恢复出来的 `TransformNode` 在全局表中查无此人，子父层级关系彻底断裂！
- **规则**：凡涉及节点/组件创建、销毁或恢复的结构类 Undo/Redo，必须在执行前后强制排空延迟队列：
  ```cpp
  GameObject::destroyComponents();
  GameObject::destroyGameObjects();
  ```

### 红线 3：结构类 Undo/Redo 必须走 `T3D_AGENT.postFrameEndTask` 帧末安全点
- **源码实证**：`UIHierarchyWindow.cpp` 删除节点与 `EditorSceneImpl.cpp` 加载/清理场景时，均通过 `T3D_AGENT.postFrameEndTask(...)` 在渲染与 Update 周期之外执行销毁/重建，防止正在被渲染管线或 ImGui 树遍历引用的 `Renderable` / `Geometry` / `Camera` 在帧中被移除导致崩溃或 RHI 资源悬空。
- **规则**：
  - 纯属性修改（`PropertyOp`、`ComponentSnapshotOp`）且不涉及资源销毁的，可在当帧安全直接应用（或按需在 `PostUndoRedo` 异步重载资源）；
  - 包含任何 `GameObjectLifecycleOp` / `ComponentLifecycleOp` / `HierarchyReparentOp` 的事务，其 `undo()` / `redo()` 统一封装投递到 `T3D_AGENT.postFrameEndTask`，在任务内先 flush 延迟销毁队列，再执行恢复/销毁，最后执行 `PostUndoRedo` 同步 UI。
  - **并发防抖**：当存在待执行的帧末 Undo/Redo 任务时，设置 `mHasPendingExecution = true`，拦截该帧内重复连按 `Ctrl+Z`/`Ctrl+Y` 造成的乱序竞争（或将操作按 FIFO 排队串行执行，见 §6.1）。

### 红线 4：`MemoryDataStream` 不支持自动扩容，禁止直接用于快照写出
- **源码实证**：`source/Platform/Include/IO/T3DMemoryDataStream.h:37, 95-101` 明确注释：
  > `write` 不扩容，并且保留容量的最后 1 字节不写。
- **踩坑后果**：若将定长 `MemoryDataStream` 传给 `BinSerializer::serialize()` 序列化大型子树快照，超出初始容量后会发生**静默截断**，反序列化直接损坏甚至崩溃。
- **规则**：在 `TinyEditor` 层新增一个轻量 `UndoSnapshotStream : public DataStream`（内部持有 `TArray<uint8_t>`，按 2 倍策略自动扩容，支持 `read`/`write`/`seek`/`tell`/`size`/`eof`），专供 `BinSerializer` 做内存二进制快照读写，无需修改 `T3DPlatform`。

### 红线 5：反序列化 `GameObject` 时的临时 UUID 与 `Component` 原地修改禁令
- **源码实证**：
  - `GameObject::GameObject(const String &name, bool managed)`（`source/Core/Source/Kernel/T3DGameObject.cpp:423`）在 `managed == true` 时会立刻生成临时 `mUUID` 并调用 `currentScene->addGameObject(this)`；随后反序列化 `setUUID(oldUUID)` 覆盖 `mUUID` 时，不会自动清理 `Scene::mGameObjects` 中的旧临时键！
  - `Component::Component()` 在构造时会执行 `msComponents.emplace(UUID::INVALID, this)`，若为了修改现有组件属性而通过 `BinSerializer::deserialize` 构造一个临时 `Component` 实例，不仅会污染 `msComponents`，还会因为 `SmartPtr` 留在 `msComponents` 中造成内存泄漏！
- **规则**：
  1. **`ComponentSnapshotOp` 原地还原**：绝对**不**把整块组件反序列化成新 `Component` 实例；而是采集该组件所有可写 RTTR 属性的 `(propName -> RTTRVariant)`（跳过 `"UUID"`）并在原组件实例上原地 `set_value`（见 §4.4）。
  2. **`GameObjectLifecycleOp` 子树反序列化**：反序列化前记录或保护 `Scene::mGameObjects`，反序列化完成后清理 RTTR 默认构造产生的无效临时键，并把所有还原出的 `GameObject` 以其真实 `go->getUUID()` 登记进当前 `Scene`，随后依次调用 `setupHierarchy()` 与 `PostUndoRedo`。

---

## 4. 总体架构与核心类设计

### 4.1 模块架构图

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         UI / 交互层（调用侧）                              │
│  UIMainWindow(Edit菜单) │ ImPropertyDrawer │ UIHierarchyWindow │ Scene  │
│  UIInspectorWindow     │ UISceneWindow(Gizmo) │ UIEditorCommand(ED-01)  │
└──────────────┬───────────────────────┬──────────────────────────────────┘
               │ ScopedUndoTransaction │ beginContinuousEdit / end...
               ▼                       ▼
┌─────────────────────────────────────────────────────────────────────────┐
│                     UndoManager (Singleton<UndoManager>)                │
│  • 事务栈 mTransactions / mCursor / mCleanCursor / mMaxHistory(100)     │
│  • 嵌套事务栈 mOpenTransactions（RAII ScopedUndoTransaction）             │
│  • 连续编辑会话 mActiveEditSession（ImGui 拖拽跨帧合并）                  │
│  • 重入守卫 mIsExecuting + 帧末安全队列 mPendingActions                   │
│  • PostUndoRedo 派生状态重建 + Dirty 脏标记事件派发                        │
└──────────────────────────────────┬──────────────────────────────────────┘
                                   │ 持有一组有序原子操作
                                   ▼
┌─────────────────────────────────────────────────────────────────────────┐
│                    5 种通用原子操作 (UndoOperation)                       │
│  1. PropertyOp           单 RTTR 属性差量（支持 mergeWith）               │
│  2. ComponentSnapshotOp  单组件全属性 RTTR 快照表（Reset / 批量修改）      │
│  3. ComponentLifecycleOp Add / Remove Component（二进制快照）             │
│  4. GameObjectLifecycleOp Create / Delete / Duplicate / Paste 子树快照   │
│  5. HierarchyReparentOp  父节点变更与同级排序                             │
└──────────────────────────────────┬──────────────────────────────────────┘
                                   │ 序列化与寻址
                                   ▼
┌─────────────────────────────────────────────────────────────────────────┐
│               序列化辅助层 & Tiny3D Core 反射/归档                         │
│  UndoSnapshotStream (动态 TArray<uint8_t> DataStream)                   │
│  UndoSubtreeBundle (RTTRObject: RootUUID + GameObjects)                 │
│  BinSerializer (T3DB) / RttrArchive / EDITOR_SCENE / Component UUID     │
└─────────────────────────────────────────────────────────────────────────┘
```

### 4.2 生命周期与单例规范

遵循 TinyEditor 单例管理规范（与 `ED-01` 的 `ImKeyChordUtil` / `EditorCommandManager` 保持一致）：
- **禁止**在类内定义任何 `static` 成员变量或仅靠静态方法维护全局状态；
- `UndoManager` 继承 `public Allocator, public Singleton<UndoManager>`，所有状态均为普通成员变量；
- 在 `EditorApp::startup()` 中 `T3D_NEW UndoManager()`（位于 `EditorSceneImpl` 创建之后、`UIMainWindow` 创建之前）；
- 在 `EditorApp::shutdown()` 中 `UNDO_MGR.clear(); T3D_SAFE_DELETE(mUndoManager);`（位于 `UIMainWindow` 销毁之后、`EditorSceneImpl` 销毁之前）。

### 4.3 `UndoManager` 与 `ScopedUndoTransaction` 接口设计

文件位置：`source/Editor/TinyEditor/Undo/UndoManager.h` / `.cpp`

```cpp
namespace Tiny3D
{
    enum class UndoOpFlags : uint32_t
    {
        kNone             = 0,
        kNeedsFrameEnd    = 1 << 0, ///< 含结构变更，必须投递至 postFrameEndTask 执行
        kReloadAsset      = 1 << 1, ///< 需要重新调用 component->onLoadResource()
        kSyncCameraRT     = 1 << 2, ///< Camera 增删/变更，需 EDITOR_SCENE.bindGameRenderTarget()
        kSyncActiveState  = 1 << 3, ///< Active/Reparent 变更，需 syncHierarchyActiveState()
        kRefreshHierarchy = 1 << 4, ///< 名称/结构/Active 变更，需刷新 UIHierarchyView
        kPrefabChanged    = 1 << 5, ///< 需通知 kEvtPrefabInstanceChanged
    };

    struct UndoPostContext
    {
        uint32_t flags = 0;
        TArray<UUID> affectedGameObjects;           ///< 需要检查派生状态的 GameObject UUID
        TArray<std::pair<UUID, UUID>> reloadTargets;///< (goUUID, compUUID) 需重载资源的组件
        UUID preferredSelectionUUID = UUID::INVALID;///< 撤销/重做后建议恢复选中的对象 UUID
    };

    class UndoOperation : public Allocator
    {
    public:
        virtual ~UndoOperation() = default;

        virtual void undo(UndoPostContext &ctx) = 0;
        virtual void redo(UndoPostContext &ctx) = 0;

        /// 是否必须在帧末安全点执行
        virtual bool requiresFrameEnd() const { return false; }

        /// 合并键（与 Qt QUndoCommand::id() 类似；返回 0 表示不可合并）
        virtual uint64_t mergeKey() const { return 0; }

        /// 尝试把较新的同类操作合并到当前操作（仅更新 new 值，保留 old 值）
        virtual bool mergeWith(const UndoOperation &newer) { return false; }

        /// 估算该操作占用的内存字节数（用于日志与内存监控）
        virtual size_t estimateMemoryBytes() const { return sizeof(*this); }
    };

    using UndoOperationPtr = std::unique_ptr<UndoOperation>;

    struct UndoTransaction
    {
        String name;                            ///< 显示在 Edit -> Undo <name> 的文案
        TArray<UndoOperationPtr> ops;           ///< 按正向执行顺序存放；undo 时逆序，redo 时正序
        UUID selectionBefore = UUID::INVALID;   ///< 事务开始前选中节点 UUID
        UUID selectionAfter  = UUID::INVALID;   ///< 事务提交时选中节点 UUID
        uint64_t timestampMs = 0;               ///< 用于短时间窗口 mergeWith 判断
        bool allowMerge      = false;           ///< 是否允许与上一条同键事务合并

        bool requiresFrameEnd() const;
    };

    class UndoManager : public Allocator, public Singleton<UndoManager>
    {
    public:
        UndoManager();
        ~UndoManager();

        // ---- 事务构建（支持嵌套）----
        void beginTransaction(const String &name, bool allowMerge = false);
        void recordOperation(UndoOperationPtr op);
        void endTransaction();
        void cancelTransaction(); ///< 中途放弃当前事务，不入栈

        // ---- 执行撤销 / 重做 ----
        bool canUndo() const;
        bool canRedo() const;
        String getUndoName() const;
        String getRedoName() const;
        void undo();
        void redo();

        // ---- 状态与脏标记（对标 Qt cleanIndex）----
        bool isExecuting() const { return mIsExecuting; }
        bool isInTransaction() const { return !mOpenTransactions.empty(); }
        bool isEnabled() const; ///< PlayMode 下返回 false
        void markClean();       ///< Save Scene 成功后调用：mCleanCursor = mCursor
        bool isClean() const { return mCursor == mCleanCursor; }

        // ---- 清空与配置 ----
        void clear();           ///< 场景切换 / 关闭工程 / Plugin 热重载时调用
        void setMaxHistoryCount(size_t maxCount) { mMaxHistory = maxCount; }
        size_t getHistoryCount() const { return mTransactions.size(); }
        size_t getCursor() const { return mCursor; }

        // ---- ImGui 连续编辑会话（供 ImPropertyDrawer / Gizmo 使用）----
        void beginContinuousEdit(const String &txName,
                                 const UUID &goUUID,
                                 const UUID &compUUID,
                                 const String &propName,
                                 const RTTRVariant &oldValue,
                                 bool isAssetRef = false);
        void commitContinuousEdit(const RTTRVariant &newValue);
        void cancelContinuousEdit();
        bool hasActiveContinuousEdit() const { return mEditSession.active; }

        // ---- 便捷录制助手（收拢高频调用点）----
        void recordPropertyChange(const String &txName,
                                  GameObject *go,
                                  Component *comp,          ///< nullptr 表示目标为 GameObject 自身属性
                                  const String &propName,
                                  const RTTRVariant &oldValue,
                                  const RTTRVariant &newValue,
                                  bool isAssetRef = false,
                                  bool allowMerge = false);

        /// 捕获组件当前所有可写 RTTR 属性（在修改前调用）
        using ComponentPropertyBag = TMap<String, RTTRVariant>;
        ComponentPropertyBag captureComponentProperties(const Component *comp) const;

        void recordComponentSnapshot(const String &txName,
                                     GameObject *go,
                                     Component *comp,
                                     ComponentPropertyBag &&beforeProps,
                                     ComponentPropertyBag &&afterProps,
                                     bool mayAffectAsset = false);

    private:
        enum class PendingAction : uint8_t { kUndo, kRedo };

        struct ContinuousEditSession
        {
            bool active = false;
            String txName;
            UUID goUUID = UUID::INVALID;
            UUID compUUID = UUID::INVALID;
            String propName;
            RTTRVariant oldValue;
            bool isAssetRef = false;
        };

        void executeTransaction(UndoTransaction &tx, bool isUndo);
        void applyPostUndoRedo(const UndoPostContext &ctx);
        void enqueueOrRun(PendingAction action);
        void pumpPendingActions();
        void syncSceneDirtyState();
        bool tryMergeWithTop(UndoTransaction &incoming);

        TArray<UndoTransaction> mTransactions;
        size_t mCursor = 0;                 ///< 指向下一条写入位置；undo 执行 mTransactions[mCursor - 1]
        int64_t mCleanCursor = 0;           ///< 上次保存时的 cursor；若被截断/覆盖则置为 -1
        size_t mMaxHistory = 100;

        TArray<UndoTransaction> mOpenTransactions; ///< 嵌套事务栈
        ContinuousEditSession mEditSession;

        TList<PendingAction> mPendingActions;
        bool mFrameEndScheduled = false;
        bool mIsExecuting = false;
    };

    #define UNDO_MGR UndoManager::getInstance()

    /// RAII 嵌套事务守卫（对标 UE FScopedTransaction）
    class ScopedUndoTransaction
    {
    public:
        explicit ScopedUndoTransaction(const String &name, bool allowMerge = false)
            : mActive(UNDO_MGR.isEnabled() && !UNDO_MGR.isExecuting())
        {
            if (mActive)
            {
                UNDO_MGR.beginTransaction(name, allowMerge);
            }
        }

        ~ScopedUndoTransaction()
        {
            if (mActive)
            {
                UNDO_MGR.endTransaction();
            }
        }

        void cancel()
        {
            if (mActive)
            {
                UNDO_MGR.cancelTransaction();
                mActive = false;
            }
        }

        ScopedUndoTransaction(const ScopedUndoTransaction &) = delete;
        ScopedUndoTransaction &operator=(const ScopedUndoTransaction &) = delete;

    private:
        bool mActive = false;
    };
}
```

#### 嵌套事务语义说明
- 当外层已打开 `ScopedUndoTransaction("Duplicate Cube")` 时，内层某个通用助手函数也开了 `ScopedUndoTransaction("Add Component")`：
  - `beginTransaction` 向 `mOpenTransactions` 压栈；
  - `endTransaction` 时若 `mOpenTransactions.size() > 1`，则将内层 `ops` 依次 `std::move` 并入外层事务的 `ops`，不单独推送到 `mTransactions`；
  - 仅最外层 `endTransaction` 时，若 `ops` 非空，才截断 `mCursor` 之后的 redo 分支、尝试 `tryMergeWithTop`、入栈并更新 `mCursor` 与脏标记。
- 若最外层事务未录制任何有效 `op`（空事务），直接丢弃，不产生空历史条目，也不破坏 redo 分支。

---

### 4.4 五种通用原子操作详细设计

文件位置：`source/Editor/TinyEditor/Undo/UndoOperations.h` / `.cpp`

#### 寻址约定（不依赖已注释的 `Component::getComponentByUUID`）
在 `source/Core/Include/Component/T3DComponent.h:56` 中，`Component::getComponentByUUID` 当前被注释。编辑器层使用公共工具函数按 `(goUUID, compUUID)` 寻址，**零引擎改动**：
```cpp
GameObject *resolveGameObject(const UUID &goUUID);
Component  *resolveComponent(const UUID &goUUID, const UUID &compUUID);
// resolveComponent: 先 resolveGameObject(goUUID)，再遍历 go->getComponents<Component>() 匹配 comp->getUUID() == compUUID
```

---

#### Operation 1：`PropertyOp`（单 RTTR 属性差量）

- **适用场景**：Inspector 中所有基础属性（`Transform3D` 位移/旋转/缩放、`GameObject::Name`、`GameObject::Active`、`Component::Enabled`、`Camera` FOV/Near/Far、`Light` Color/Intensity、资产引用 `UUID`、Behaviour 脚本导出字段等）、Scene 视口 Gizmo 变换、Hierarchy 内联重命名、菜单 `Toggle Active State`。
- **数据字段**：
  ```cpp
  class PropertyOp : public UndoOperation
  {
      UUID mGameObjectUUID;
      UUID mComponentUUID;    ///< UUID::INVALID 表示目标为 GameObject 本身
      String mPropertyName;
      RTTRVariant mOldValue;
      RTTRVariant mNewValue;
      bool mIsAssetRef = false;
  };
  ```
- **执行逻辑**：
  1. 根据 `(mGameObjectUUID, mComponentUUID)` 解析目标 `RTTRObject*`；
  2. 通过 `target->get_type().get_property(mPropertyName)` 拿到 `RTTRProperty`；
  3. `undo()` 写入 `mOldValue`，`redo()` 写入 `mNewValue`；
  4. 按属性语义填充 `UndoPostContext`：
     - `mIsAssetRef == true` → 置 `kReloadAsset`，并将 `(mGameObjectUUID, mComponentUUID)` 加入 `reloadTargets`；
     - `mComponentUUID == UUID::INVALID && mPropertyName == "Active"` → 置 `kSyncActiveState | kRefreshHierarchy`；
     - `mComponentUUID == UUID::INVALID && mPropertyName == "Name"` → 置 `kRefreshHierarchy`；
     - 目标位于 Prefab 实例子树 → 置 `kPrefabChanged`。
- **合并逻辑**：
  - `mergeKey()` = `hash(mGameObjectUUID, mComponentUUID, mPropertyName)`；
  - `mergeWith(newer)`：当两条相邻事务在时间窗口内（如 800 ms，例如键盘连续微调或连续点击 `+/-` 步进按钮）修改同一对象的同一属性时，将 `mNewValue = newer.mNewValue`，保持 `mOldValue` 不变。
- **安全性说明**：Tiny3D 所有 RTTR 反射的标量、数学向量（`Vector2/3/4`、`Quaternion`、`Color4`、`Radian`、`Degree`、`Matrix4`）、`String`、`UUID`、枚举及值语义容器均自带值拷贝语义，不持有任何对象裸指针。

---

#### Operation 2：`ComponentSnapshotOp`（单组件全属性 RTTR 快照表）

- **适用场景**：`UIInspectorWindow` 的 `Reset Component`、单次操作修改多个关联属性（如 `Transform` 一键归零、后续 `Prefab Revert Component`）、容器元素增删改（如 `TArray` / `TMap` 类型的反射字段）。
- **数据字段**：
  ```cpp
  class ComponentSnapshotOp : public UndoOperation
  {
      UUID mGameObjectUUID;
      UUID mComponentUUID;
      UndoManager::ComponentPropertyBag mBeforeProps; // propName -> RTTRVariant
      UndoManager::ComponentPropertyBag mAfterProps;
      bool mMayAffectAsset = false;
  };
  ```
- **采集规则 (`captureComponentProperties`)**：
  - 遍历 `comp->get_type().get_properties()`；
  - 跳过只读属性（`prop.is_readonly()`）、跳过含 `NO_SERIALIZE` 元数据的属性、**强制跳过 `"UUID"`**（严禁修改组件 UUID 破坏 `msComponents` 索引）；
  - 记录每个属性当时的 `prop.get_value(comp)`。
- **执行逻辑**：
  - 原地解析现有 `Component*`，逐项调用 `prop.set_value(comp, val)`；
  - 若 `mMayAffectAsset` 为真（或检测到带 `ASSET_TYPE` 元数据的属性发生了值变化），自动置 `kReloadAsset`；
  - **零新对象构造、零 `msComponents` 污染**。

---

#### Operation 3：`ComponentLifecycleOp`（添加 / 移除组件）

- **适用场景**：Inspector `Add Component`、`Remove Component`、`Component` 主菜单添加组件。
- **数据字段**：
  ```cpp
  class ComponentLifecycleOp : public UndoOperation
  {
      enum class Action : uint8_t { kAdd, kRemove };

      Action mAction;
      UUID mGameObjectUUID;
      UUID mComponentUUID;
      String mComponentTypeName;
      TArray<uint8_t> mComponentBin; ///< 使用 BinSerializer + UndoSnapshotStream 录制的完整组件快照
  };
  ```
- **执行逻辑**（`requiresFrameEnd() == true`）：
  - **销毁分支**（`kAdd` 的 `undo`，或 `kRemove` 的 `redo`）：
    1. 解析 `go` 与 `comp`；
    2. 调用 `go->removeComponent(comp)`（注意：`GameObject::removeComponent(Component*)` 按实例精准移除，支持同类型多组件如多个 `Behaviour`）；
    3. 立即执行 `GameObject::destroyComponents();`，确保该组件立刻 `unregister()` 并从 `Component::msComponents` 移出；
    4. 若该组件为 `Camera`，置 `kSyncCameraRT`。
  - **恢复分支**（`kAdd` 的 `redo`，或 `kRemove` 的 `undo`）：
    1. 先确认延迟队列已清空，避免 `msComponents` 键碰撞；
    2. 用 `BinSerializer::deserialize` 从 `mComponentBin` 还原出保留原 `mComponentUUID` 的 `ComponentPtr`；
    3. 将其挂载回 `go`（推荐通过 §9 的最小 Core 辅助接口 `go->attachComponent(comp)`；若过渡期未加该接口，则走 §9.2 的纯编辑器过渡方案）；
    4. 置 `kReloadAsset`（并把 `(mGameObjectUUID, mComponentUUID)` 加入 `reloadTargets`）；若为 `Camera` 置 `kSyncCameraRT`；置 `kPrefabChanged`。

---

#### Operation 4：`GameObjectLifecycleOp`（创建 / 删除 / Duplicate / Paste 整棵子树）

- **适用场景**：Hierarchy `Create Empty / Cube / Sphere / Camera / Light / Skybox / ...`、`Delete`、`Duplicate`、`Paste`、`Cut`、Prefab 实例化拖入场景。
- **数据字段**：
  ```cpp
  class GameObjectLifecycleOp : public UndoOperation
  {
      enum class Action : uint8_t { kCreate, kDelete };

      Action mAction;
      UUID mRootUUID;               ///< 子树根 GameObject UUID
      UUID mParentUUID;             ///< 原父节点 GameObject UUID（根节点则指向 Scene Root）
      int32_t mSiblingIndex = -1;   ///< 在父节点子节点链表中的顺序索引（用于精确还原同级位置）
      TArray<uint8_t> mSubtreeBin;  ///< UndoSubtreeBundle 的 BinSerializer (T3DB) 二进制快照
  };
  ```
- **子树快照封装 `UndoSubtreeBundle`**（`source/Editor/TinyEditor/Undo/UndoSnapshotStream.h`）：
  - 与 `Scene` / `Prefab` 保持 100% 一致的序列化数据结构：
    ```cpp
    class UndoSubtreeBundle : public RTTRObject
    {
        T3D_DECLARE_CLASS();
    public:
        UUID mRootUUID;
        GameObject::GameObjects mGameObjects; // TUnorderedMap<UUID, GameObjectPtr, UUIDHash, UUIDEqual>
    };
    ```
  - **录制时机**：
    - `kDelete` / `Cut`：在真正调用 `GameObject::destroy(target)` **之前**，调用 `GameObject::collectHierarchy(target, bundle.mGameObjects)`，记录 `mParentUUID` 和 `mSiblingIndex`，并用 `BinSerializer` 写入 `mSubtreeBin`。
    - `kCreate` / `Duplicate` / `Paste`：在节点创建并完成默认属性/组件配置**之后**，立刻采集同一份 `mSubtreeBin`（供后续 `Redo` 重建完全相同 UUID 的子树，保证依赖该 UUID 的后续 `PropertyOp` 全部有效！）。
- **执行逻辑**（`requiresFrameEnd() == true`）：
  - **销毁分支**（`kCreate` 的 `undo`，或 `kDelete` 的 `redo`）：
    1. 解析 `root = resolveGameObject(mRootUUID)`；
    2. 若当前 Inspector 选中了该子树内任意节点，先清空选中（避免 UI 访问悬空节点）；
    3. 从父节点 `TransformNode` 摘除：`root->getTransformNode()->removeFromParent()`；
    4. 调用 `GameObject::destroy(root)`；
    5. 立即执行 `GameObject::destroyComponents(); GameObject::destroyGameObjects();`；
    6. 置 `kRefreshHierarchy | kSyncCameraRT | kPrefabChanged`。
  - **恢复分支**（`kCreate` 的 `redo`，或 `kDelete` 的 `undo`）：
    1. 确保延迟队列已 flush；
    2. 通过 `BinSerializer::deserialize` 反序列化 `UndoSubtreeBundle`：
       - 反序列化期间临时关闭 `T3D_SERIALIZER_MGR.setInvokeLifecycleCallbacks(false)` 或精确记录反序列化前 `Scene::mGameObjects` 的键集合，反序列化完成后清除 `GameObject` 默认构造可能残留在 `Scene::mGameObjects` 中的无效临时键；
       - 将 `bundle.mGameObjects` 中所有节点以真实 `go->getUUID()` 调用 `scene->addGameObject(go)`；
       - 对每个节点调用 `go->setupHierarchy()` 重建子树内部父子关系，并确保每个组件的 `Component::onPostLoad()`（登记 `msComponents`）和 `setGameObject(go)`、`onStart()` 正确执行；
    3. 将 `root->getTransformNode()` 挂回 `parentNode` 并恢复原 `mSiblingIndex`（见 §4.4 Operation 5 的同级位置恢复方法）；
    4. 遍历子树中所有组件，将所有需要加载资源的组件（如 `Geometry` / `SkinnedGeometry` / `Skybox` 等）加入 `ctx.reloadTargets`，若含 `Camera` 则登记进 `scene->addCamera(cam)` 并置 `kSyncCameraRT`；
    5. 对子树根调用 `root->syncHierarchyActiveState()`；
    6. 将 `ctx.preferredSelectionUUID = mRootUUID`，置 `kRefreshHierarchy | kPrefabChanged`。

---

#### Operation 5：`HierarchyReparentOp`（调整父节点与同级顺序）

- **适用场景**：Hierarchy 面板拖拽改变父子关系（`ED-06`）、拖拽同级重排顺序、菜单 `Move Up / Move Down`。
- **数据字段**：
  ```cpp
  class HierarchyReparentOp : public UndoOperation
  {
      UUID mNodeUUID;
      UUID mOldParentUUID;
      int32_t mOldSiblingIndex = -1;
      UUID mNewParentUUID;
      int32_t mNewSiblingIndex = -1;

      /// 若 Reparent 时保持世界变换不变（Unity SetParent(parent, worldPositionStays=true)），
      /// 一并记录变化前后的局部 Transform 数值
      bool mPreserveTransform = false;
      Vector3 mOldLocalPos, mNewLocalPos;
      Quaternion mOldLocalRot, mNewLocalRot;
      Vector3 mOldLocalScale, mNewLocalScale;
  };
  ```
- **同级索引精确恢复策略（无需改 `T3DTransformNode` 也可实现）**：
  - `source/Core/Source/Component/T3DTransformNode.cpp` 在 `USE_GENARAL_MULTI_TREE` 下通过 `mChildrenUUID` 与双向链表同步维护顺序，目前公开接口只有 `addChild` / `removeChild`。
  - 恢复到指定 `targetIndex` 时，只需在编辑器侧写一个 15 行辅助函数 `attachChildAtIndex(TransformNode *parent, TransformNode *child, int32_t index)`：
    1. 收集 `parent` 当前所有子 `TransformNode*` 列表（剔除 `child` 自身）；
    2. 将 `child` 插入到 `clamp(index, 0, list.size())` 位置；
    3. 仅摘除 `index` 及其之后受影响的尾段兄弟节点，再按新顺序依次 `parent->addChild(...)` 挂回（同时同步维护了 `TreeNode` 双向链表与 `TransformNode::mChildrenUUID`，且不触碰前段节点）。
- **执行逻辑**（`requiresFrameEnd() == true`）：
  - `undo()` 将节点挂回 `(mOldParentUUID, mOldSiblingIndex)`，若 `mPreserveTransform` 则还原旧局部变换；
  - `redo()` 将节点挂到 `(mNewParentUUID, mNewSiblingIndex)`，若 `mPreserveTransform` 则应用新局部变换；
  - 置 `kSyncActiveState | kRefreshHierarchy | kPrefabChanged`。

---

### 4.5 动态内存流 `UndoSnapshotStream`

文件位置：`source/Editor/TinyEditor/Undo/UndoSnapshotStream.h` / `.cpp`

为了彻底绕开 `MemoryDataStream` 定长且保留最后 1 字节的限制，实现基于 `TArray<uint8_t>` 的 `DataStream` 子类：

```cpp
class UndoSnapshotStream : public DataStream
{
public:
    UndoSnapshotStream() = default;
    explicit UndoSnapshotStream(const TArray<uint8_t> &readBuffer);

    size_t read(void *pBuffer, size_t nSize) override;
    size_t write(void *pBuffer, size_t nSize) override;
    bool seek(long_t lPos, bool relative) override;
    long_t tell() const override { return static_cast<long_t>(mCursor); }
    long_t size() const override { return static_cast<long_t>(mBuffer.size()); }
    bool eof() const override { return mCursor >= mBuffer.size(); }
    size_t read(uint8_t *&pData) override;

    const TArray<uint8_t> &getData() const { return mBuffer; }
    TArray<uint8_t> takeData() { return std::move(mBuffer); }

private:
    TArray<uint8_t> mBuffer;
    size_t mCursor = 0;
};
```
- 写入时若 `mCursor + nSize > mBuffer.size()` 自动 `resize`，内部依托 `std::vector`（`TArray`）几何扩容，均摊 \(O(1)\)。
- 配合 `BinSerializerPtr serializer = BinSerializer::create();` 直接使用，**绝不修改 `T3D_SERIALIZER_MGR` 的全局 `FileMode`**（避免污染正常的 `.tscene` JSON 保存模式）。

---

## 5. ImGui 连续编辑会话协议与合并策略

Dear ImGui 是即时模式 UI（Immediate Mode），拖动一次 `DragFloat3` 或拾色器会产生 60~300 帧连续的 `set_value`。如果每帧都压一条 Undo，不仅内存暴涨，按一次 `Ctrl+Z` 也只会回退 0.01 毫米。

### 5.1 `ImPropertyDrawer` 跨帧会话协议

在 `source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.cpp` 中，对 `drawObject` / `drawProperty` 传入目标标识（`goUUID`, `compUUID`），对每一个可编辑控件遵循标准 ImGui 生命周期状态机：

```
  [空闲态]
     │  ImGui::IsItemActivated()（按下鼠标 / 聚焦输入框瞬间）
     ▼
  UNDO_MGR.beginContinuousEdit(txName, goUUID, compUUID, propName, currentValueBeforeEdit)
     │
     │  拖拽 / 输入期间每帧：
     │    若控件返回 changed == true → 直接 prop.set_value(obj, newVal) 实时预览
     │    （不推送 Undo 栈，但触发场景脏刷新预览）
     ▼
  ImGui::IsItemDeactivatedAfterEdit()（松开鼠标 / 按回车 / 失焦且值确有变化）
     │
     ├── 若 newValue != oldValue → UNDO_MGR.commitContinuousEdit(newValue)  // 生成唯一 1 条 PropertyOp！
     └── 若失焦且未变化（IsItemDeactivated() && !IsItemDeactivatedAfterEdit()）
         → UNDO_MGR.cancelContinuousEdit()
```

### 5.2 特殊控件处理清单

| 控件类型 | ImGui 交互特点 | 处理策略 |
|----------|---------------|----------|
| `DragFloat` / `DragInt` / `Slider` / `DragFloat2/3/4` | 连续拖拽多帧，支持双击切换键盘输入 | 完整走 `IsItemActivated` → 预览 → `IsItemDeactivatedAfterEdit`；注意 `EulerCache` 旋转编辑捕获的是 **Quaternion 旧值与新值**，避免欧拉角多解跳变 |
| `InputText`（`Name`、`String` 属性） | 逐字符输入直到 Enter 或失焦 | 同上，松开/失焦时一次性提交完整前后字符串 |
| `ColorEdit3` / `ColorEdit4` | 弹出调色板弹窗，跨控件交互 | 弹窗打开前捕获旧 `Color4`，在 `IsItemDeactivatedAfterEdit()` 提交；若弹窗关闭时触发变化则提交 |
| `Checkbox`（`bool`） | 单击即完成（无持续拖拽） | 无需会话，直接 `UNDO_MGR.recordPropertyChange(..., allowMerge=false)` |
| `Combo`（枚举下拉） | 选中选项即完成 | 直接 `UNDO_MGR.recordPropertyChange(..., allowMerge=false)` |
| 资产选择器（弹窗选择 / 拖放替换资产 UUID） | 单次原子替换 | 直接 `UNDO_MGR.recordPropertyChange(..., isAssetRef=true, allowMerge=false)` |
| **Scene 视口 `ImGuizmo`（预留给 `ED-02`）** | 鼠标按下 Gizmo 轴开始拖拽，松手结束 | `ImGuizmo::IsUsing()` 从 `false→true` 时捕获旧局部/世界 TRS，`true→false` 时提交一条 `ScopedUndoTransaction("Transform " + name)` |

### 5.3 离散连击合并（`mergeWith`）

对于未经过持续拖拽会话、但短时间内连续触发的同类属性修改（例如键盘方向键微调、连续点击脚本步进按钮）：
- 录制时传入 `allowMerge = true`；
- `UndoManager::tryMergeWithTop` 在满足以下全部条件时自动合并进栈顶事务：
  1. 栈顶位置恰好为 `mCursor - 1`，且 `mCursor != mCleanCursor`（**关键保护**：绝不把新修改合并到“上次保存点”之前的历史条目里，否则 `isClean()` 判定会被破坏！）；
  2. 栈顶与新事务均 `allowMerge == true`，且各自只含 1 条 `op`；
  3. 两条 `op` 的 `mergeKey()` 相同且非 0；
  4. 两者时间戳间隔 `<= 800 ms`；
  5. 调用 `topOp.mergeWith(newOp)` 返回 `true`。

---

## 6. 帧末安全点调度与 `PostUndoRedo` 重建管线

### 6.1 执行路由策略

```cpp
void UndoManager::undo()
{
    if (!canUndo()) return;
    enqueueOrRun(PendingAction::kUndo);
}
```

- **同步直行通道**：若待执行事务 `requiresFrameEnd() == false`（纯属性/快照变更），且 `mPendingActions` 为空，则当帧同步执行 `executeTransaction`，用户体验零延迟。
- **帧末安全通道**：若待执行事务 `requiresFrameEnd() == true`（或队列中已有排队任务），将 `PendingAction` 压入 `mPendingActions`，若 `!mFrameEndScheduled` 则注册一次 `T3D_AGENT.postFrameEndTask([this]() { pumpPendingActions(); })`。
- `pumpPendingActions()` 在帧末按 FIFO 串行消费完 `mPendingActions`：
  1. 每次结构事务执行**前**先 `GameObject::destroyComponents(); GameObject::destroyGameObjects();`；
  2. 开启 `mIsExecuting = true` 守卫（防回调里误触发二次录制）；
  3. 逆序（Undo）或正序（Redo）执行事务内各 `op`；
  4. 执行**后**再次 `GameObject::destroyComponents(); GameObject::destroyGameObjects();`；
  5. 统一执行 `applyPostUndoRedo(ctx)`；
  6. 恢复 `mIsExecuting = false`，同步脏标记 `syncSceneDirtyState()`。

### 6.2 `PostUndoRedo` 派生状态重建规则（对标 UE `PostEditUndo`）

TinyEditor 中多项运行态状态并非单纯存储在 RTTR 属性中，必须由 `applyPostUndoRedo(const UndoPostContext &ctx)` 统一收口恢复：

| 标志位 (`UndoOpFlags`) | 触发条件 | 修复动作 |
|------------------------|----------|----------|
| `kReloadAsset` | 资产引用 UUID 改变，或还原了含资产的组件/子树 | 对 `ctx.reloadTargets` 中每个 `(goUUID, compUUID)` 解析组件，调用 `comp->onLoadResource(T3D_ASSET_MGR.getArchive())` |
| `kSyncCameraRT` | `Camera` 组件被增删、或其所在子树被增删 | 同步增删 `Scene::mCameras` 登记，并调用 `EDITOR_SCENE.bindGameRenderTarget()`，防止 Game 视图黑屏或绑定到已销毁相机 |
| `kSyncActiveState` | `GameObject::Active` 或父子层级变化 | 对受影响 `GameObject` 调用 `go->syncHierarchyActiveState()`，刷新整棵子树 `mActiveInHierarchy` 与脚本生命周期状态 |
| `kRefreshHierarchy` | 节点增删、改名、Reparent、Active 变更 | 调用 `UIHierarchyView::refresh()`（**复用其已有的 `captureViewState` / `restoreViewState` 保持节点展开折叠态不丢失**） |
| `kPrefabChanged` | 修改落于 Prefab 实例子树 | 派发 `kEvtPrefabInstanceChanged`，刷新 Inspector 中 Prefab Overrides 高亮与按钮状态 |
| **选中态恢复** | 每次事务执行完毕 | 优先尝试恢复 `tx.selectionBefore`（Undo）或 `tx.selectionAfter`（Redo）；若该 UUID 在当前场景中不存在，则回退 `ctx.preferredSelectionUUID` 或清空选中，确保 Inspector 不指向已销毁对象 |

---

## 7. 编辑器全生命周期与脏标记联动

### 7.1 `mCleanCursor` 与场景脏标记（Qt 机制）

当前编辑器在修改场景时通过发送 `kEvtModifyScene` 把场景标记为“未保存”（标题栏出现 `*`）。引入 `UndoManager` 后：

1. **打开 / 新建 / 保存场景成功**：调用 `UNDO_MGR.markClean()`（`mCleanCursor = static_cast<int64_t>(mCursor)`），并清除场景脏状态；
2. **每次事务入栈 / Undo / Redo 完毕**：调用 `syncSceneDirtyState()`：
   - 若 `UNDO_MGR.isClean()` 为 `true`（例如改了一步又按 `Ctrl+Z` 退回上次保存点），通知 `UIMainWindow` / `EditorSceneImpl` 将场景脏标记恢复为 `false`（消去 `*` 号）！
   - 若 `UNDO_MGR.isClean()` 为 `false`，置脏标记为 `true`（发送 `kEvtModifyScene`）。
3. **分支截断与上限淘汰处理**：
   - 当用户从 `mCursor < mCleanCursor` 的位置执行了新编辑，旧的 redo 分支被丢弃，原先保存点已不可达 → 置 `mCleanCursor = -1`（后续无论怎么 Undo 都不会误判为 clean，直到下次保存）；
   - 当栈超出 `mMaxHistory`（默认 100）淘汰队首元素时，`mCleanCursor` 同步减 1；若 `< 0` 则置为 `-1`。

### 7.2 各大编辑器生命周期事件响应矩阵

| 编辑器事件 | `UndoManager` 行为 | 原因 |
|------------|-------------------|------|
| **进入 Play Mode** (`PlayModeController::play()`) | 取消当前未结束的连续编辑会话；`isEnabled()` 返回 `false`；**保留**编辑态历史栈（不清空） | Play 态场景运行在克隆的临时运行时快照上，退出 Play 会还原回编辑态场景，保留历史体验与 Unity/UE 一致 |
| **Play Mode 期间** | `Edit -> Undo / Redo` 禁用（置灰）；Play 期间临时微调不写入编辑态 Undo 栈 | 防止运行时物理/脚本改动与编辑态历史混杂 |
| **退出 Play Mode** (`PlayModeController::stop()`) | 恢复 `isEnabled() == true`；注意：**若退出 Play 恢复编辑态场景通过重新反序列化完成，需确认场景内所有对象的 `UUID` 与进入 Play 前完全一致**（Tiny3D 序列化保留原 UUID，完全兼容！） | 编辑态历史无缝继续可用 |
| **Game Plugin 热重载** (`PlayModeController::reloadGamePlugin()`) | 强制调用 `UNDO_MGR.clear()` | DLL 卸载重建会导致 RTTR `type` 对象地址与自定义 `Behaviour` 属性类型指针全部失效，旧 `RTTRVariant` 持有旧 DLL 类型会直接崩溃！ |
| **新建场景 / 打开其他场景 / 关闭工程** | 强制调用 `UNDO_MGR.clear()` | 旧场景 UUID 已全部无效 |
| **保存场景 / 另存为场景** | 调用 `UNDO_MGR.markClean()`（不清空栈，保留可继续撤销能力） | 与 Unity / UE / VS Code / Qt 一致 |

---

## 8. `Edit` 菜单高频操作接线与 `ED-01` 命令系统协同

结合旧草案 `T5-6` 的范围，本任务同时把 `UIMainWindow.cpp` 中置灰的 `Edit` 菜单全线接通，并全部纳入 `UndoManager` 与 `ED-01` 统一命令系统：

### 8.1 `Edit` 菜单项全景清单

| 菜单项 | ID | 快捷键 (`ED-01`) | 启用条件 | 实现要点与 Undo 接入 |
|--------|----|------------------|----------|----------------------|
| **Undo** | `ID_MENU_ITEM_UNDO` | `Ctrl+Z` | `UNDO_MGR.canUndo()` | 动态菜单标题：`Undo <getUndoName()>`（不可用时显示 `Undo`）；调用 `UNDO_MGR.undo()` |
| **Redo** | `ID_MENU_ITEM_REDO` | `Ctrl+Y` / `Ctrl+Shift+Z` | `UNDO_MGR.canRedo()` | 动态菜单标题：`Redo <getRedoName()>`；调用 `UNDO_MGR.redo()` |
| **Cut** | `ID_MENU_ITEM_CUT` | `Ctrl+X` | 选中非根 `GameObject` 且非 Play 态 | `ScopedUndoTransaction("Cut " + name)` → 先序列化存入 `EditorClipboard`，再录制 `GameObjectLifecycleOp(kDelete)` 并销毁 |
| **Copy** | `ID_MENU_ITEM_COPY` | `Ctrl+C` | 选中非根 `GameObject` | 将选中子树按 `UndoSubtreeBundle` 序列化为 `TArray<uint8_t>` 存入编辑器内存剪贴板 `EditorClipboard`（支持重复粘贴，不依赖原节点存活） |
| **Paste** | `ID_MENU_ITEM_PASTE` | `Ctrl+V` | `!clipboard.empty()` 且非 Play 态 | 反序列化并**为整棵子树重新生成全新 UUID**（避免与场景现有节点 UUID 冲突，复用 `GameObject::clone()` 思路或新写 `remapSubtreeUUIDs()`），挂载到当前选中节点的父级（或选中节点下），录制 `GameObjectLifecycleOp(kCreate)` |
| **Duplicate** | `ID_MENU_ITEM_DUPLICATE` | `Ctrl+D` | 选中非根 `GameObject` 且非 Play 态 | `GameObjectPtr copy = selected->clone()`，挂到同父节点并排在原节点之后，录制 `GameObjectLifecycleOp(kCreate)`，选中新节点 |
| **Delete** | `ID_MENU_ITEM_DELETE`（新增/对齐） | `Delete` | 选中非根 `GameObject` 且非 Play 态 | 复用 Hierarchy 删除路径，录制 `GameObjectLifecycleOp(kDelete)` |
| **Rename** | `ID_MENU_ITEM_RENAME` | `F2` | 选中非根 `GameObject` 且非 Play 态 | 触发 `UIHierarchyView` 进入选中节点内联重命名模式（确认修改时录制 `PropertyOp("Rename", go, nullptr, "Name", oldName, newName)`） |
| **Toggle Active State** | `ID_MENU_ITEM_TOGGLE_ACTIVE_STATE` | `Alt+Shift+A` | 选中非根 `GameObject` 且非 Play 态 | 切换 `!selected->isActive()`，录制 `PropertyOp("Toggle Active", go, nullptr, "Active", oldActive, newActive)` |
| **Frame Selected** | `ID_MEHU_ITEM_FRAME_SELECTED` | `F` | 选中任意 `GameObject` | 派发 `kEvtFrameSelected` 事件至 `UISceneWindow`，将编辑器相机聚焦到选中物体世界坐标/包围盒（纯视口相机操作，不入 Undo 栈） |

> **注**：`ImMenu` 动态菜单文案支持只需在 `ImMenuItem` 上支持可选回调 `std::function<String()> labelProvider`（或在菜单绘制前刷新 `Edit -> Undo / Redo` 文本），改动极小且完全兼容现有多语言 `Localization` 键（如 `Undo %s` / `撤销 %s`）。

### 8.2 编辑器内部剪贴板与 `Cut / Copy / Paste / Duplicate` 体系

`Cut / Copy / Paste / Duplicate`（含多类型剪贴板载荷、离线 `T3DB` 序列化、UUID 全量重映射、`PrefabInstance` 映射修复、多选祖先剪枝、智能去重命名与 Inspector 组件级 Copy/Paste）已独立升级为系统设计文档：
- 详见 **`doc/todo/editor/ED-03B-Editor-Clipboard-Cut-Copy-Paste-Duplicate-Design-todo.md`**。
- 本模块（`ED-03`）仅提供 `UndoSnapshotStream`、`UndoSubtreeBundle`、`ScopedUndoTransaction`、`GameObjectLifecycleOp` 与 `ComponentLifecycleOp` / `ComponentSnapshotOp` 供 `ED-03B` 的 `ClipboardActionRouter` 直接复用。

---

## 9. 跨领域依赖与最小 Core 增强方案

严格遵守模块职责边界，将需要 `source/Core/` 配合的仅 1 处小接口单独列出，并给出零 Core 改动的过渡方案：

### 9.1 推荐方案：在 `T3DGameObject` 增加 1 个受控辅助接口（约 25 行）

**需要原因**：`ComponentLifecycleOp` 撤销 `Remove Component` 时，需要把从二进制快照反序列化出的、**保留原 `UUID`** 的 `ComponentPtr` 挂回目标 `GameObject`。现有的 `GameObject::addComponent(const RTTRType &)` 会新生成随机 UUID，无法保留原 UUID。

**建议接口**（交由 `core-implementer` 落地于 `source/Core/Include/Kernel/T3DGameObject.h` & `.cpp`）：
```cpp
/// 将已构造/反序列化的组件（保留其既有 UUID）挂载到当前 GameObject。
/// 内部完成 mComponentObjects / mComponents / mTransformNode / putUpdatingQueue 登记，
/// 绑定 setGameObject(this) 并按模式触发 onStart() / tryAwakeBehaviour()。
TResult attachComponent(const ComponentPtr &component);
```
**附加小收益（可选）**：
- 若顺带取消注释 `Component::getComponentByUUID(const UUID &)`，或提供 `Scene::rekeyGameObject(const UUID &oldUUID, GameObject *go)`，可进一步简化编辑器层寻址与子树反序列化逻辑（但非强制，编辑器层已有无侵入替代方案）。

### 9.2 零 Core 改动过渡方案（若暂不动 `T3DCore`）

如果先期严格不修改 `source/Core/`，编辑器层可通过以下方式完整跑通 `ComponentLifecycleOp`：
1. 撤销 `Remove Component` 时，先调用现有 `ComponentPtr comp = go->addComponent(type)` 拿到新组件；
2. 用 `ComponentSnapshotOp` 同款机制将保存的属性表逐一写入 `comp`；
3. 在 `UndoManager` 内部维护一张 `remapComponentUUID(oldUUID, newUUID)` 扫描所有历史事务，将栈中引用 `oldUUID` 的所有 `UndoOperation` 统一改写为 `newUUID`；
- **代价**：若组件是 `TransformNode` 或被外部 UUID 引用，重映射较复杂；好在 `TransformNode` 在编辑器中本身不允许被 Remove Component，因此该过渡方案对所有非 Transform 组件 100% 可用！
- **建议**：Phase 2 落地时优先申请 `core-implementer` 补上 `GameObject::attachComponent`，实现最干净的原 UUID 还原。

---

## 10. 涉及文件清单与分阶段实施计划

### 10.1 涉及文件清单

| 文件路径 | 类型 | 职责 |
|----------|------|------|
| `source/Editor/TinyEditor/Undo/UndoSnapshotStream.h` / `.cpp` | **新增** | 自动扩容动态内存流 `UndoSnapshotStream` + `UndoSubtreeBundle` 子树快照封装 |
| `source/Editor/TinyEditor/Undo/UndoOperations.h` / `.cpp` | **新增** | 5 种原子操作实现 + `resolveGameObject` / `resolveComponent` / `attachChildAtIndex` |
| `source/Editor/TinyEditor/Undo/UndoManager.h` / `.cpp` | **新增** | `UndoManager` 单例、`ScopedUndoTransaction`、`EditorClipboard`、帧末调度与 `PostUndoRedo` |
| `source/Editor/TinyEditor/CMakeLists.txt` | **修改** | 将 `Undo/*.h` / `Undo/*.cpp` 加入构建列表 |
| `source/Editor/TinyEditor/EditorApp.h` / `.cpp` | **修改** | 在 `startup()` / `shutdown()` 显式创建与销毁 `UndoManager`（与 `EditorClipboard`） |
| `source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.h` / `.cpp` | **修改** | 接入跨帧连续编辑会话（`IsItemActivated` / `IsItemDeactivatedAfterEdit`），录制 `PropertyOp` |
| `source/Editor/TinyEditor/UIInspectorWindow.cpp` | **修改** | `Add Component` / `Remove Component` / `Reset Component` / 头部 `Name` & `Active` 接入 Undo |
| `source/Editor/TinyEditor/UIHierarchyWindow.cpp` | **修改** | 节点创建 / 删除 / 重命名 / Reparent / Duplicate / Paste 接入 Undo，支持刷新时保留折叠态 |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | **修改** | 接通 `Edit` 菜单全部 10 项（含动态 `Undo <Name>` / `Redo <Name>` 文案），与 `ED-01` 快捷键绑定，同步 Clean 游标 ↔ 脏标记 |
| `source/Editor/TinyEditor/PlayModeController.cpp` & `EditorSceneImpl.cpp` | **修改** | PlayMode 守卫、Save Scene `markClean()`、Load/New/Close Scene 与 `reloadGamePlugin()` 调用 `UNDO_MGR.clear()` |
| `source/Editor/TinyImGui/ImMenu.h` / `.cpp` | **微调** | 为 `ImMenuItem` 增加动态标签更新能力（支持 `Undo <Name>` / `Redo <Name>`） |
| `source/Core/Include/Kernel/T3DGameObject.h` & `.cpp` | **可选小增强** | 增加 `GameObject::attachComponent(const ComponentPtr &)`（见 §9.1） |

### 10.2 分阶段实施路线（4.0 ~ 4.5 人日）

#### Phase 1：基础框架与属性 Undo 闭环（1.5 d）
- 新增 `UndoSnapshotStream`、`UndoManager`（`Singleton` 生命周期接入 `EditorApp`）、`ScopedUndoTransaction`。
- 实现 `PropertyOp` 与 `ComponentSnapshotOp`。
- 改造 `ImPropertyDrawer` 接入跨帧连续编辑会话 + 离散 `mergeWith`。
- 接通 `Edit -> Undo / Redo`（含动态标签）及 `ED-01` 快捷键 `Ctrl+Z` / `Ctrl+Y`。
- 接通 `mCleanCursor` ↔ 场景脏标记（`Save Scene` 调 `markClean()`，撤销回保存点 `*` 消失）。

#### Phase 2：结构性操作 Undo/Redo（1.5 d）
- 实现 `UndoSubtreeBundle`、`GameObjectLifecycleOp`、`ComponentLifecycleOp`、`HierarchyReparentOp`。
- 实现 `postFrameEndTask` 帧末安全调度、延迟销毁队列 flush 及完整 `PostUndoRedo` 管线（资源重载、`Camera` RT 重绑、`syncHierarchyActiveState`、`UIHierarchyView` 刷新与选中恢复）。
- 接入 `UIInspectorWindow`（`Add/Remove/Reset Component`）与 `UIHierarchyWindow`（创建/删除/重命名/Reparent）。

#### Phase 3：`Edit` 高频菜单操作与剪贴板（0.7 d）
- 实现 `EditorClipboard`。
- 接通 `Cut` / `Copy` / `Paste` / `Duplicate` / `Delete` / `Rename` / `Toggle Active State` / `Frame Selected` 并全量纳入 `UndoManager`。

#### Phase 4：边界加固与全链路验收（0.5 ~ 0.8 d）
- 接入 Play Mode 禁用守卫、Scene 切换/关闭工程清空、`reloadGamePlugin()` 热重载清空。
- 预留 `UISceneWindow` Gizmo 连续变换对接点（供 `ED-02` 直接调用）。
- 跑通 §11 全部验收测试用例（`V1` ~ `V10`）。

---

## 11. 验收测试矩阵

| 编号 | 测试场景 | 预期结果 |
|------|----------|----------|
| **V1** | Inspector 连续拖拽 `Transform3D` Position 3 秒松手，按 `Ctrl+Z` / `Ctrl+Y` | 整个拖拽仅生成 **1 条** 历史记录；`Ctrl+Z` 一步回到拖拽前精确坐标，`Ctrl+Y` 一步恢复目标坐标 |
| **V2** | 拖拽过程中改变一个值并保存场景（`Ctrl+S`），再做一次修改，再按 `Ctrl+Z` | 保存后标题栏 `*` 消失；再改一次 `*` 出现；按 `Ctrl+Z` 退回保存点时 `*` **自动消失**；再退一步 `*` 重新出现 |
| **V3** | 删除带多层子节点、带 `Geometry`（Mesh+Material）和 `Camera` 的复杂子树，立刻按 `Ctrl+Z`，再按 `Ctrl+Y` 反复 5 次 | 零崩溃、零 RHI 校验错误、零 `msComponents` 冲突；子树父子层级、同级顺序、Mesh 渲染材质、Game 视图相机画面 100% 完整复原 |
| **V4** | `Add Component` / 修改该组件资产引用 / `Reset Component` / `Remove Component` 后连续 Undo/Redo | 组件增删、原属性、Mesh/Material/Skybox 资源重载全部正确复原，无内存泄漏 |
| **V5** | 连续执行：`Create Cube` → 移动位置 → 改名 → `Duplicate` → `Cut` → `Paste` → 一路按 `Ctrl+Z` 到栈底 → 一路 `Ctrl+Y` 到栈顶 | 每一步 Hierarchy 展开态保留、选中态正确切换、菜单文案动态更新为对应操作名 |
| **V6** | Hierarchy Reparent + 同级排序调整后 Undo / Redo | 父子层级、`mChildrenUUID` 顺序、`mActiveInHierarchy` 状态完全准确回退与重做 |
| **V7** | 修改场景产生历史 → 点击 Play → Play 期间观察 `Edit` 菜单 → 点击 Stop → 按 `Ctrl+Z` | Play 期间 `Undo`/`Redo` 置灰不可用；Stop 回到编辑态后，Play 前的历史记录依然可以正常 Undo/Redo |
| **V8** | 产生含自定义 `Behaviour` 脚本属性的历史 → 触发 Game Plugin 热重载（或切换/新建场景） | 历史栈自动清空，`Undo`/`Redo` 置灰，绝不因旧 DLL RTTR 类型指针失效而崩溃 |
| **V9** | 快速连按 10 次 `Ctrl+Z` / `Ctrl+Y`（混合包含结构删除/恢复事务） | 帧末队列串行有序执行，无竞态、无悬空节点访问、无闪退 |
| **V10** | 正在 Inspector 文本输入框（如改名 `InputText`）聚焦输入时按 `Ctrl+Z` | 交由 ImGui 原生文本编辑撤销处理，**不触发**编辑器全局场景 Undo（由 `ED-01` 的 `io.WantTextInput` 守卫保证） |
