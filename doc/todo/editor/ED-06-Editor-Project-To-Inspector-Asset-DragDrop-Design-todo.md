# ED-06 设计与实现计划：Project 面板到 Inspector 的类型安全资产拖拽（Drag & Drop）

> **对应任务**：`ED-06`（P0 / 阶段 C 前导；依赖 [ED-04](ED-04-Editor-AssetRef-ResourcePrep-And-Geometry-Visibility-Fix-todo.md)，无需等待 `ED-00` 或 MetaFS 文件事务，可作为 [ED-09](ED-09-Editor-Hierarchy-Project-Wiring-And-Assets-FileOps-Design-todo.md) 的独立前导专项先行落地）  
> **前置依赖**：[ED-04](ED-04-Editor-AssetRef-ResourcePrep-And-Geometry-Visibility-Fix-todo.md)（保证拖入未载入 Mesh 或替换已有 Mesh 时能通过 `EditorEditService` 正确加载并原子提交）  
> **协同关系**：与 [ED-05 Object Picker](ED-05-Editor-Asset-Picker-Window-Design-todo.md) 共用 Inspector 资产槽位；为 [ED-09](ED-09-Editor-Hierarchy-Project-Wiring-And-Assets-FileOps-Design-todo.md) 的 Project → Hierarchy 拖入实例化与 [ED-22](ED-22-Editor-Prefab-Mode-UI-And-Inspector-Advanced-Design-todo.md) 的 Inspector `Lock` 连续拖放提供统一拖拽协议底座  
> **涉及模块**：`source/Editor/TinyImGui/`、`source/Editor/TinyEditor/`  
> **预估工作量**：1.0 人日  
> **文档状态**：待实施

---

## 1. 现状分析与协议纠偏

核查现有源码：
1. **接收端已有雏形但缺少类型校验**（`source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.cpp:94, 517-540`）：
   - 当前仅在 `acceptAssetDrop(UUID &uuid)` 中监听 `kAssetPayload = "T3D_ASSET_UUID"` 并把字节流当作字符串转成 UUID；
   - **缺陷**：没有校验拖拽资产的 `Meta::Type`、工程代次以及资产是否仍存在；任意资产（如把 `.tmat` / `.ttex` 拖到 `MeshUUID`）都会被盲目高亮并触发一次必然失败的属性写入。
2. **发送端完全缺失**（`source/Editor/TinyEditor/UIProjectWindow.cpp:1328-1423` & `source/Editor/TinyImGui/Source/ImListWidget.cpp:276-331`）：
   - `UIAssetDetailView::createListItem` 创建 `ImListItem` 时只传了图标、标题与点击回调，全仓目前没有任何 `ImGui::BeginDragDropSource` 调用；
   - `ImListItem` 属于底层通用控件库 `TinyImGui`，不能直接 `#include` 或依赖 `TinyEditor` 的 `AssetNode` / `Meta`。
3. **资产树重建防悬垂红线**：
   - 编辑器失焦再获焦或资产刷新时会重建整个 `AssetNode` 树，拖拽回调绝不能捕获 `AssetNode *` 或 `Meta *` 裸指针。

---

## 2. 统一资产拖拽 Payload 协议

新增轻量公共头 `source/Editor/TinyEditor/GUIExtension/ImAssetDragDrop.h`（供 `UIProjectWindow`、`ImPropertyDrawer`、`UIHierarchyWindow` 共同引用）：

```cpp
namespace Tiny3D
{
    NS_BEGIN(Editor)

    /// 编辑器内部资产拖拽的统一 Payload 标识
    constexpr const char * const kAssetDragDropPayloadType = "T3D_ASSET_REF";

    /**
     * \brief 资产拖拽纯值 POD 负载（可安全经 ImGui::SetDragDropPayload 按字节拷贝）
     */
    struct AssetDragDropPayload
    {
        uint64_t   projectEpoch {0};                   ///< 防跨工程/重载残留的代次校验
        char       uuid[40]     {0};                   ///< 资产 UUID 的 UTF-8 字符串（含 '\0'）
        Meta::Type assetType    {Meta::Type::kUnknown};///< 资产元类型，接收端悬停期即完成精确过滤
    };

    NS_END
}
```

### 设计要点
1. **为什么升级为定长 POD 结构体 `AssetDragDropPayload`**：
   - 接收端在 `BeginDragDropTarget()` 内可先调用 `ImGui::GetDragDropPayload()` 零开销窥视 `assetType` 与 `projectEpoch`，**悬停阶段即可区分可放置/不可放置**，只有类型匹配时才调用 `AcceptDragDropPayload` 触发 ImGui 默认放置高亮框；
   - `uuid[40]` 固定以 `'\0'` 结尾，不存在对齐隐患与字符串长度截断问题；
   - 同时保留对旧标识 `"T3D_ASSET_UUID"` 的说明：在 `ED-09` 接入 Project → Hierarchy 拖入 `.tprefab` / `.tmesh` 时也统一使用 `kAssetDragDropPayloadType` 与 `AssetDragDropPayload`，全编辑器仅维护这一份资产拖拽协议。

---

## 3. `TinyImGui` 层通用扩展（`ImListItem`）

文件：`source/Editor/TinyImGui/Include/ImListWidget.h`、`source/Editor/TinyImGui/Source/ImListWidget.cpp`

1. 定义与业务完全解耦的拖拽源回调类型：
   ```cpp
   using ImListItemDragSourceCallback = std::function<void(ImListItem *)>;
   ```
2. 在 `ImListItem` 新增接口与成员：
   ```cpp
   void setDragDropSourceCallback(const ImListItemDragSourceCallback &callback)
   {
       mDragDropSourceCallback = callback;
   }
   ```
3. **精确挂载位置（极关键）**：
   - 在 `ImListItem::drawIconMode()` 中，紧跟覆盖整项的 `ImGui::Selectable(strID.c_str(), selected, ImGuiSelectableFlags_None, itemSize)` 之后、**`ImGui::EndGroup()` 之前**调用：
     ```cpp
     if (mDragDropSourceCallback != nullptr)
     {
         mDragDropSourceCallback(this);
     }
     ```
   - 原因：ImGui 的 `BeginDragDropSource()` 绑定的是「上一个可交互 Item」。紧跟 `Selectable` 调用可以准确复用该 `Selectable` 的唯一 ID 和整项命中矩形，不干扰 `ImGui::IsItemClicked()` 点击事件，也无需 `BeginDragDropSource` 额外猜测匿名 ID。
   - 若同时在无图标分支或后续 `drawListMode()` 中绘制 `Selectable`，按同一位置触发 `mDragDropSourceCallback`。

---

## 4. `UIProjectWindow` 拖拽源接入

文件：`source/Editor/TinyEditor/UIProjectWindow.cpp`

在 `UIAssetDetailView::createListItem(AssetNode *node)` 创建完 `ImListItem *item` 之后：

1. **过滤不可拖拽项**：仅对 `meta != nullptr && meta->getType() != Meta::Type::kFolder && meta->getUUID() != UUID::INVALID` 的真实资产挂载拖拽回调；
2. **纯值捕获，严禁捕获 `AssetNode *` / `Meta *`**：
   ```cpp
   const Meta::Type assetType = meta->getType();
   const String uuidStr = meta->getUUID().toString();
   const String displayName = node->getTitle().empty() ? node->getFilename() : node->getTitle();
   const uint64_t epoch = (EditorDocumentManager::getInstancePtr() != nullptr)
       ? DOCUMENT_MGR.getProjectEpoch() : 0;
   ```
3. **拖拽回调实现**：
   - 调用 `ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)`（若在纯图标分组下需防空 ID 可使用 `ImGuiDragDropFlags_SourceAllowNullID`）；
   - 组装 `AssetDragDropPayload payload{}`，使用 `snprintf(payload.uuid, sizeof(payload.uuid), "%s", uuidStr.c_str())` 安全拷贝（遵守跨平台 `snprintf` 规则，不加 `std::` 前缀，并确保 `payload.uuid[sizeof(payload.uuid) - 1] = '\0'`）；
   - 调用 `ImGui::SetDragDropPayload(kAssetDragDropPayloadType, &payload, sizeof(payload))`；
   - 绘制拖拽悬浮预览 Tooltip：缩小的资产图标（如 20×20，复用 `ImListItem` 自身图标或按 `Meta::Type` 缓存图标）+ 资产显示名（如 `[MeshIcon] test-cube`）；
   - 调用 `ImGui::EndDragDropSource()`。

---

## 5. `ImPropertyDrawer` 类型感知接收端升级

文件：`source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.cpp`

1. 将私有函数 `acceptAssetDrop(UUID &uuid)` 升级为：
   ```cpp
   bool acceptAssetDrop(Meta::Type expectedType, UUID &outUuid);
   ```
2. **接收与三重校验逻辑**：
   ```cpp
   bool acceptAssetDrop(Meta::Type expectedType, UUID &outUuid)
   {
       bool dropped = false;
       if (ImGui::BeginDragDropTarget())
       {
           const ImGuiPayload *peek = ImGui::GetDragDropPayload();
           if (peek != nullptr
               && peek->IsDataType(kAssetDragDropPayloadType)
               && peek->Data != nullptr
               && peek->DataSize == static_cast<int>(sizeof(AssetDragDropPayload)))
           {
               const auto *peekData = static_cast<const AssetDragDropPayload *>(peek->Data);
               const uint64_t curEpoch = (EditorDocumentManager::getInstancePtr() != nullptr)
                   ? DOCUMENT_MGR.getProjectEpoch() : 0;

               if (peekData->projectEpoch == curEpoch
                   && matchesAssetType(expectedType, peekData->assetType))
               {
                   if (const ImGuiPayload *accepted = ImGui::AcceptDragDropPayload(kAssetDragDropPayloadType))
                   {
                       const auto *data = static_cast<const AssetDragDropPayload *>(accepted->Data);
                       UUID parsed;
                       parsed.fromString(String(data->uuid));
                       if (parsed != UUID::INVALID && existsInAssetRoots(parsed, expectedType))
                       {
                           outUuid = parsed;
                           dropped = true;
                       }
                   }
               }
           }
           ImGui::EndDragDropTarget();
       }
       return dropped;
   }
   ```
3. **关键体验与安全保证**：
   - **悬停精准反馈**：拖 `.tmesh` 经过 `Geometry.MeshUUID` 时出现高亮框，拖 `.tmat` / `.ttex` 经过 `Geometry.MeshUUID` 时**无高亮、不接受**；
   - **兼容 Shader 双类型**：复用既有 `matchesAssetType(Meta::kShader, Meta::kShaderLab)`，拖 `.shader` 源码到 `ShaderUUID` 槽位同样可识别；
   - **二次存在性复核**：`existsInAssetRoots(parsed, expectedType)` 核验该 UUID 仍存在于当前工程或内置资产树且类型匹配，杜绝拖拽期间文件被删或外部改坏造成的脏引用；
   - **统一提交与撤销**：`drawAssetReference` 返回 `changed = true` 后，由 `drawPropertyValue` 经 `EditorPropertyHandle::setValue` → `EditorEditService`（含 `ED-04` 原子联动）提交，一次拖放产生一条干净的 Undo 历史。

---

## 6. 与 `ED-09` / `ED-22` 的衔接边界

- **与 `ED-09`**：本任务先行把 `ImListItem` 拖拽源扩展、`ImAssetDragDrop.h` 协议、`UIProjectWindow` 资产拖拽发射以及 `ImPropertyDrawer` 类型校验落地；`ED-09` 后续只需直接复用 `kAssetDragDropPayloadType` 在 `UIHierarchyWindow` 增加接收端（拖 `.tprefab` / `.tmesh` 实例化进场景），无需重改 Project 发射端与 Inspector 接收端；
- **与 `ED-22`**：当前单击 Project 列表项尚不切换 Inspector 的 GameObject 选择，用户选中 Hierarchy 物体后可直接从 Project 拖资产进 Inspector；待 `ED-18` / `ED-22` 接入「选中资产联动 Inspector」时，配合 `ED-22` 的 Inspector `Lock` 按钮即可继续流畅拖拽。

---

## 7. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyImGui/Include/ImListWidget.h` & `Source/ImListWidget.cpp` | 修改 | 为 `ImListItem` 增加通用 `setDragDropSourceCallback` 挂点 |
| `source/Editor/TinyEditor/GUIExtension/ImAssetDragDrop.h` | 新增 | 统一资产拖拽 Payload 协议（`kAssetDragDropPayloadType` + `AssetDragDropPayload`） |
| `source/Editor/TinyEditor/UIProjectWindow.cpp` | 修改 | 在 `UIAssetDetailView::createListItem` 对非文件夹资产挂载值捕获拖拽源与悬浮预览 |
| `source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.cpp` | 修改 | 升级 `acceptAssetDrop` 为类型/代次/存在性三重校验接收端 |

---

## 8. 验收测试清单

### 8.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 回归 `CoreEditorObjectLifecycleTests` 与 `EditorUndoRedoTests`（确保拖放写入复用 `EditorEditService` 与 `ED-04` 原子联动 Undo；`AssetDragDropPayload` POD 布局、代次及类型匹配校验可补充至 `EditorUndoRedoTests`）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreEditorObjectLifecycleTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 直接打开 `D:\private\TestProj` 验证 V1–V6（`D:\private\TestProj\Assets\` 默认只有 `Scenes/` 与 `Source/`，测试 Project 面板拖入 `.tmesh` / `.tmat` / `.ttex` 时，在 `D:\private\TestProj\Assets\TestDragDrop\` 下放入测试样本资产并触发刷新；V6 删除测试请在副本或临时测试样本上执行，测毕删除 `TestDragDrop/` 且不覆盖保存 `SimpleScene.tscene`）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 8.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 选中挂有空 `Geometry` 的 `GameObject` → 在 `Project` 窗口拖动 `.tmesh` 资产到 Inspector 的 `MeshUUID` 槽位 | 拖拽时出现图标+名称悬浮预览；悬停 `MeshUUID` 时槽位高亮；松手后成功加载 Mesh、自动填入 `SubMesh` 并立即渲染 |
| **V2** | 从 `Project` 拖动 `.tmat`、`.ttex`、`.tscene` 或文件夹到 `Geometry.MeshUUID` | 文件夹不可拖拽；其他类型资产悬停 `MeshUUID` 时既不高亮也不接收，松手无任何改动、不标脏、不入 Undo 栈 |
| **V3** | 从 `Project` 拖动 `.tmat` 到 `Skybox.MaterialUUID` | 悬停高亮、松手立即切换天空盒材质并生成一条 Undo 记录 |
| **V4** | 拖入网格后执行 `Ctrl+Z` / `Ctrl+Y` | 一次撤销完整还原旧 `MeshUUID`、`SubMesh` 与画面；重做恢复拖入的网格 |
| **V5** | 拖拽后松手前或多次点击后切出/切回编辑器（触发 `rebuildViews()`），再次拖拽同一资产 | 无悬空指针崩溃，拖拽功能始终稳定 |
| **V6** | 拖拽期间模拟目标资产已被删除（或外部失效） | `existsInAssetRoots` 拦截，不写入失效 UUID、不污染文档脏状态 |
