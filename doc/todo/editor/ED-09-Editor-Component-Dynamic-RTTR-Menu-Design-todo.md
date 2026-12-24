# ED-09 设计与实现计划：Component 主菜单与 RTTR 动态联动

> **对应任务**：`ED-09`（`T5` 未覆盖的高优缺口，彻底盘活 0% 可用的 `Component` 顶级菜单）  
> **前置协同**：`ED-13`（已清理 17 个静态空 Popup）、`ED-03`（添加组件走 `ComponentLifecycleOp`）  
> **覆盖缺失菜单项**：
> - `Component -> Add...`（`ID_MENU_ITEM_COMPONENT_ADD`，`Ctrl+Shift+A`）
> - `Component` 下按引擎实际组件体系动态生成的分组子菜单（`Transform`、`Camera`、`Light`、`Rendering`、`Bound`、`UI`、`Scripts`、`Miscellaneous`）  
> **涉及模块**：`source/Editor/TinyEditor/`、`source/Editor/TinyImGui/`（极少动态子菜单刷新支持）  
> **预估工作量**：1.0 人日  
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **为什么原有 `Component` 菜单完全失效**：
   - `source/Editor/TinyEditor/UIMainWindow.cpp:705-748, 1258-1301` 静态硬编码了 17 个 Unity 风格空 Popup，与 Tiny3D 实际的 RTTR 组件表完全脱节；
   - 而 `source/Editor/TinyEditor/UIInspectorWindow.cpp:457-487` 的 `collectComponentCandidates()` 早已验证通过：只要遍历 `RTTRType::get<Component>().get_derived_classes()` 并检查 `type.get_constructor({ RTTRType::get<UUID>() }).is_valid()`，即可精准枚举出**所有内置可实例化组件 + 热重载后的全部业务 C++ `Behaviour` 脚本**！
2. **热重载同步要求**：
   - 当用户通过 `Assets -> Compile C++` 新增了一个业务 `Behaviour` 子类并完成 `PlayModeController::reloadGamePlugin()` 热重载后，`Component -> Scripts` 子菜单必须**自动刷新**出现该新脚本，无需重启编辑器！

---

## 2. 共享组件目录服务：`ComponentCatalog`

为避免 `UIInspectorWindow` 的 `Add Component` 弹窗与 `UIMainWindow` 的 `Component` 主菜单维护两套重复的 RTTR 枚举逻辑，抽离公共类 `ComponentCatalog`（置于 `source/Editor/TinyEditor/ComponentCatalog.h/.cpp`，由 `EditorApp` 持有或作为 `Singleton`，无 `static` 成员变量）：

### 2.1 组件分类规则（全自动、零硬编码维护）

```cpp
enum class ComponentCategory : uint8_t
{
    kTransform,   ///< is_derived_from<TransformNode>()
    kCamera,      ///< is_derived_from<Camera>()
    kLight,       ///< is_derived_from<Light>()
    kRendering,   ///< is_derived_from<Renderable>() || Skybox
    kBound,       ///< is_derived_from<Bound>()
    kUI,          ///< 组件显式声明 UI 分类，优先于 Behaviour 基类判断
    kScripts,     ///< 来自业务模块的 Behaviour，不按插件类名维护排除列表
    kMisc,        ///< 其余未归类的 Component 派生类
};
```

- **支持可选元数据覆盖**：若某个组件在 `TCLASS("CATEGORY"="Physics")` 中声明了自定义分类元数据，优先归入其声明的分类，未来扩展物理/音频/粒子系统时零改动自动上菜单！
- **画布发现约定（待实现）**：分类决定菜单分组，用途决定创建命令。建议后端提供 `CATEGORY=UI` 和 `UI_ROLE=Canvas` 两项元数据；先验证 rpp 能将两者传入 RTTR。普通 UI 组件不能当作画布。当前后端尚未提供这些标记，不能按类名、命名空间或头文件路径猜测；未分类的插件组件不自动视为业务脚本。
- **共用校验**：`GameObject -> UI -> Canvas`、动态组件菜单和 Inspector 均使用同一候选及添加命令。对画布要求已注册 `UISystem`、候选唯一、同节点有 `Camera` 且没有同用途组件。用途缺失时不开放专用入口；已有场景仍可通过通用 Inspector 查看反射属性。该目录仅用于场景编辑，不提供给业务按名创建画布。
- **过滤规则**：
  - 跳过无 `UUID` 构造函数的抽象基类（`Component`、`Light`、`Bound`、`Renderable`、`Behaviour`、`TransformNode`）；
  - 跳过内部标记 `"HIDE_IN_ADD_COMPONENT"` 的系统级组件（如 `PrefabInstance`、`Bone`，不应由用户手工添加）。
- **分组与排序**：先按 `ComponentCategory` 固定顺序分组，组内按 `displayName` 字母序排序；**仅当该分类下至少有 1 个组件时才生成对应子菜单**（保证永远不会出现空 Popup！）。

### 2.2 动态刷新时机
- 工程打开并加载业务插件后（`onProjectOpened`）；
- UI 后端注册后重建候选，卸载前作废相关菜单项和反射引用，避免执行旧回调；
- C++ 热重载完成后（新增 `kEvtGamePluginReloaded` 事件，或由 `PlayModeController::reloadGamePlugin()` 末尾触发 `COMPONENT_CATALOG.rebuild()` 并通知 `UIMainWindow::rebuildComponentMenu()`）。

---

## 3. 逐个缺失菜单项实现指导

### 3.1 `Component -> Add...`（`ID_MENU_ITEM_COMPONENT_ADD`, `Ctrl+Shift+A`）
- **启用条件**：当前已选中非空 `GameObject` 且 `!PLAY_MODE_CTRL.isPlaying()`。
- **行为**：
  1. 若 `Inspector` 面板当前被隐藏，自动打开并聚焦 `Inspector` 窗口（`ImGui::SetWindowFocus(...)`）；
  2. 通知 `UIInspectorWindow::openAddComponentPopup()`，直接弹出带搜索框聚焦的 `Add Component` 列表，用户按 `Ctrl+Shift+A` 后直接打字回车即可秒加组件（完全对标 Unity 黄金工作流！）。

### 3.2 `Component -> <Category> -> <ComponentName>` 动态子菜单
- **启用条件**：
  - 全局条件：选中了有效 `GameObject` 且非 Play 态；
  - **单实例防呆**：若目标组件是 `TransformNode` 派生类，且当前 `GameObject` 已有 `TransformNode`，该项自动置灰（复用 `UIInspectorWindow` 现有 `isTransform` 判定规则，不破坏单 Transform 约束）；
  - 同理对只允许挂 1 个的组件（如 `Skybox` / `Camera`，可由 `ComponentCatalog` 规则判断）给出明确提示或置灰。
- **点击回调**：
  - 统一转发到 `UIInspectorWindow::requestAddComponent(selectedGO, candidate.fullName)`（或直接走 `ED-03` 的 `ComponentLifecycleOp(kAdd)`）：
    1. 在安全点重新从目录解析候选并复查宿主约束，通过后才调用 `go->addComponent(fullName)`。`fullName` 来自当前候选，菜单不传硬编码的插件类型名。失败时不记录撤销、不标脏；
    2. 录制一条 `ScopedUndoTransaction("Add " + displayName)`；
    3. 若添加的是 `Camera`，自动调用 `EDITOR_SCENE.bindGameRenderTarget()`；
    4. 通知 `kEvtModifyScene(true)` 并自动展开 Inspector 中新添加的组件折叠头。

### 3.3 `UIMainWindow` 动态菜单构建方式
- `ImMenu` 允许清空并重新挂载 `ID_MENU_COMPONENT` 下的动态子项（或直接为 `Component` 顶级菜单提供轻量 `rebuildDynamicItems()`，动态 ID 从 `ID_MENU_ITEM_COMPONENT_DYNAMIC_BASE` 连续分配），代码量 < 60 行。

---

## 4. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/ComponentCatalog.h` / `.cpp` | 新增 | 共享 RTTR 组件分类枚举服务（`Singleton`，由 `EditorApp` 管理启停） |
| `source/Editor/TinyEditor/UIInspectorWindow.h` / `.cpp` | 修改 | 复用 `ComponentCatalog` 替代私有 `collectComponentCandidates()`，新增 `openAddComponentPopup()` |
| `source/Editor/TinyEditor/UIMainWindow.h` / `.cpp` | 修改 | 接通 `Component -> Add...` 及动态分类子菜单 `rebuildComponentMenu()` |
| `source/Editor/TinyEditor/PlayModeController.cpp` & `EditorEventDefine.h` | 修改 | 热重载完成时触发 `kEvtGamePluginReloaded` 刷新菜单与候选表 |
| `source/Editor/TinyEditor/EditorApp.cpp` & `CMakeLists.txt` | 修改 | 接入 `ComponentCatalog` 生命周期与编译列表 |
| UI 后端的场景画布组件声明 | 配套修改 | 声明分类及用途；确认生成的 RTTR 注册信息可查询，编辑器不包含该组件头 |

---

## 5. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 选中场景中空物体后展开 `Component` 顶级菜单 | 无任何空 Popup；按 `Camera` / `Light` / `Rendering` / `Bound` / `UI` / `Scripts` 等非空分组清晰展示全部真实组件 |
| **V2** | 点击 `Component -> Rendering -> Geometry` 或 `Light -> Point Light` | 目标物体立刻挂载该组件，Inspector 实时显示，可 `Ctrl+Z` 撤销 |
| **V3** | 选中物体按 `Ctrl+Shift+A`（或点 `Component -> Add...`） | Inspector 自动获得焦点并弹出 `Add Component` 搜索框，键盘输入即可过滤添加 |
| **V4** | 新建一个业务 C++ `Behaviour` 类并执行 `Assets -> Compile C++` | 编译热重载完成后，无需重启编辑器，`Component -> Scripts` 中自动出现该新脚本 |
| **V5** | 选中已有 `Transform3D` 的物体，展开 `Component -> Transform` | `Transform3D` 项自动置灰防止重复挂载 |
| **V6** | 用不同类型名、相同画布用途的测试组件验证三个入口 | 均按用途识别；非相机、重复挂载和候选歧义均被拒绝，卸载后无失效菜单回调 |
