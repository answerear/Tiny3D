# ED-14 设计与实现计划：Component 主菜单与 RTTR 动态联动

> **对应任务**：`ED-14`（动态组件菜单、Inspector 与专用创建入口共用目录）
> **前置协同**：`ED-03`（清理静态空 Popup）、`ED-02`（添加组件走 `ComponentLifecycleOp`）、`ED-16`（宿主规则）
> **覆盖缺失菜单项**：
> - `Component -> Add...`（控件 `ID_MENU_ITEM_ADD`，命令 `ID_CMD_COMPONENT_ADD`，`Ctrl+Shift+A`）
> - `Component` 下按引擎实际组件体系动态生成的分组子菜单（`Transform`、`Camera`、`Light`、`Rendering`、`Bound`、`UI`、`Scripts`、`Miscellaneous`）  
> **涉及模块**：TinyEditor、TinyImGui、`source/Tools/ReflectionPreprocessor/`（rpp）、Core 与 UI 后端组件声明
> **预估工作量**：目录与菜单 1.0 人日；另计 rpp 类元数据生成、反射重建与跨模块回归
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **为什么原有 `Component` 菜单完全失效**：
   - `source/Editor/TinyEditor/UIMainWindow.cpp:705-748, 1258-1301` 静态硬编码了 17 个 Unity 风格空 Popup，与 Tiny3D 实际的 RTTR 组件表完全脱节；
   - `UIInspectorWindow::collectComponentCandidates()` 遍历 `RTTRType::get<Component>().get_derived_classes()`，检查 `type.get_constructor({ RTTRType::get<UUID>() }).is_valid()`。这只能筛出有对应构造器的已注册类型，不代表允许手工添加；当前弹窗主要检查重复 Transform。
   - `PrefabInstance`、`Bone` 目前使用空 `TCLASS()`，尚无 `HIDE_IN_ADD_COMPONENT` 契约。现有 `HIDE_IN_INSPECTOR` 是属性显示标记，不能替代类型过滤。`GameObject::addComponent` 也不会代替编辑器执行全部宿主约束。
2. **热重载同步要求**：
   - 当用户通过 `Assets -> Compile C++` 新增了一个业务 `Behaviour` 子类并完成 `PlayModeController::reloadGamePlugin()` 热重载后，`Component -> Scripts` 子菜单必须**自动刷新**出现该新脚本，无需重启编辑器！

---

## 2. 共享组件目录服务：`ComponentCatalog`

为避免 `UIInspectorWindow` 的 `Add Component` 弹窗与 `UIMainWindow` 的 `Component` 主菜单维护两套重复的 RTTR 枚举逻辑，抽离公共类 `ComponentCatalog`（置于 `source/Editor/TinyEditor/ComponentCatalog.h/.cpp`，由 `EditorApp` 持有或作为 `Singleton`，无 `static` 成员变量）：

### 2.1 类型元数据：先打通 rpp → RTTR

1. **定义类级键**：`TCLASS("HIDE_IN_ADD_COMPONENT")` 表示布尔 `true`，用于 `PrefabInstance`、`Bone` 等内部组件。`TCLASS("CATEGORY"="UI", "UI_ROLE"="Canvas")` 表示两个独立字符串键；仅声明 `CATEGORY` 不赋予画布用途。以上均为本任务待接入的约定。
2. **生成与验证**：`T3DReflectionGenerator.cpp` 负责识别 `TCLASS`、解析说明符并传入类 AST；检查白名单分支不会丢弃显式标记。`T3DAbstractSyntaxTree.cpp` 已有 `generateMetaInfo()`，但有成员的类目前在成员链末尾输出类标记。确保类型 `metadata(...)` 紧跟 `registration::class_<T>(...)`，位于首个 `.constructor` / `.property` / `.method` **之前**，每类只生成一次；保留各成员自己的元数据。不得只改生成物。
3. **读取与降级**：重新构建 rpp 并重新生成 Core、插件、脚本反射代码。在有 UUID 构造器及多个成员的样例上直接检查 `type.get_metadata(...)` 的类型和值，区分无键、布尔 `false` 与 `true`。类型不符或用途冲突时记录诊断并禁用相关入口，不能把字符串 `"false"` 当真。标记不得改变序列化、Prefab 实例化、骨架装载和已有组件的属性展示。

### 2.2 目录准入、分类与宿主约束

```cpp
enum class ComponentCategory : uint8_t
{
    kTransform,   ///< is_derived_from<TransformNode>()
    kCamera,      ///< Camera 本身或其派生类
    kLight,       ///< is_derived_from<Light>()
    kRendering,   ///< is_derived_from<Renderable>() || Skybox
    kBound,       ///< is_derived_from<Bound>()
    kUI,          ///< 组件显式声明 UI 分类，优先于 Behaviour 基类判断
    kScripts,     ///< 来自业务模块的 Behaviour，不按插件类名维护排除列表
    kMisc,        ///< 其余未归类的 Component 派生类
};
```

- **先过滤**：必须是当前已注册的具体 `Component` 派生类且具备 UUID 构造器；排除框架基类及 `HIDE_IN_ADD_COMPONENT=true`。对 `PrefabInstance`、`Bone` 保留 Core 类型身份兜底，即使旧生成物缺标记也不开放。此规则同时用于菜单、搜索弹窗和执行端，不能靠自定义分类绕过；内部装载、撤销恢复不走用户添加入口。
- **再分组**：优先识别有效 `CATEGORY`，内置分类按枚举顺序，扩展分类（如 `Physics`）使用独立分类名并稳定排序；无标记时按类型相等或继承关系归类。仅确认来自业务模块的 `Behaviour` 才进 Scripts，其他未知类型进 Misc。组内按显示名及反射全名排序，不生成空组。
- **画布发现**：只有后端声明的 `CATEGORY=UI` 且 `UI_ROLE=Canvas` 才是画布。未提供用途时不开放专用入口；不按插件类名、命名空间或文件路径猜测。对已识别画布，三个入口均要求 `UISystem` 可用、候选唯一、同节点有 `Camera` 且没有同用途组件。目录仅用于场景编辑，不供业务按名创建画布。
- **Skybox**：仅允许当前场景根或带 Camera 的节点，禁止重复。通用添加命令不重定向普通节点；ED-16 专用命令先明确选择相机或根，再复用同一校验与材质初始化。Camera 同节点只允许一个，添加时复用 ED-16 的视锥与 ED-13 的 RT 绑定流程。

### 2.3 动态刷新时机
- 工程打开并加载业务插件后（`onProjectOpened`）；
- UI 后端或业务 DLL 卸载前递增目录代次，注销动态命令、关闭旧弹窗、清空待添加请求并释放 RTTR 类型、构造器、元数据等引用。菜单只持有可复制的类型全名和代次，不捕获旧插件对象；
- 后端注册或 `PlayModeController::reloadGamePlugin()` 成功后重建目录并刷新菜单和 Inspector。重载失败仍保持旧候选失效，不把旧 ID 重定向到新类型。

---

## 3. 逐个缺失菜单项实现指导

### 3.1 `Component -> Add...`（`ID_MENU_ITEM_ADD` 关联 `ID_CMD_COMPONENT_ADD`，`Ctrl+Shift+A`）
- **启用条件**：选中当前可写场景的有效 `GameObject`，非 Play（含暂停）、非切换/卸载中。菜单、快捷键及动态命令接入 ED-01 唯一的 `ImShortcutManager`。
- **行为**：
  1. 若 `Inspector` 面板当前被隐藏，自动打开并聚焦 `Inspector` 窗口（`ImGui::SetWindowFocus(...)`）；
  2. 通知 `UIInspectorWindow::openAddComponentPopup()`，直接弹出带搜索框聚焦的 `Add Component` 列表，用户按 `Ctrl+Shift+A` 后直接打字回车即可秒加组件（完全对标 Unity 黄金工作流！）。

### 3.2 `Component -> <Category> -> <ComponentName>` 动态子菜单
- **启用条件**：
  - 全局条件同 §3.1，执行时重查 §2.2；
  - **单实例防呆**：若目标组件是 `TransformNode` 派生类，且当前 `GameObject` 已有 `TransformNode`，该项自动置灰（复用 `UIInspectorWindow` 现有 `isTransform` 判定规则，不破坏单 Transform 约束）；
  - 不满足 Skybox、Camera、Canvas 的宿主或数量限制时置灰并说明原因。
- **点击回调**：
  - 菜单、Inspector、ED-16 都提交同一个添加命令，参数为文档标识、宿主 UUID、候选全名及目录代次，无须打开 Inspector 才能执行：
    1. 命令只调用 ED-02 `EditorEditService.addComponent`；服务在安全点校验文档和代次，重取对象、解析当前候选并复查全部准入与宿主限制；
    2. 服务在一次编辑中通过 Core 受控挂载完成组件及配套初始化，自动生成 `ComponentLifecycleOp(kAdd)`（含初始化后属性）；失败撤回本次新增项，不记录撤销、不标脏；
    3. ED-02 提交成功后报告 ED-10 `EditorDocumentManager`，通知 Inspector 展开新组件。菜单不直接创建实例或补录历史。

### 3.3 `UIMainWindow` 动态菜单构建方式
- `ID_MENU_COMPONENT` 和分类 Popup 只组织层级，不注册命令。固定入口通过 `toCommandID(EditorCommandID::ID_CMD_COMPONENT_ADD)` 关联打开选择器的命令。
- 具体类型叶子项不写入内置枚举，由 ED-01 §3.2.1 的分配器在 `ID_CMD_COUNT` 之后分配动态 `ImCommandID`，以 `Component.Add.<类型全名>` 为稳定键，回调委托 §3.2 同一添加流程。菜单 ID、序号、RTTR 指针均不能充当命令 ID。
- 在非菜单遍历阶段更新子项和关联。仅重绘或调整分组时复用原命令；目录代次变化时按 §2 注销并重建，旧菜单和搜索结果不可执行。

---

## 4. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Tools/ReflectionPreprocessor/Source/T3DReflectionGenerator.cpp`、`T3DAbstractSyntaxTree.cpp` | 核验与修正 | 保留类说明符，修正 RTTR 类标记输出位置，补生成与读取回归 |
| `source/Core/Include/Component/T3DPrefabInstance.h`、`T3DBone.h` | 修改 | 声明内部组件隐藏标记，重建反射注册 |
| `source/Editor/TinyEditor/ComponentCatalog.h` / `.cpp` | 新增 | 共享 RTTR 组件分类枚举服务（`Singleton`，由 `EditorApp` 管理启停） |
| `source/Editor/TinyEditor/UIInspectorWindow.h` / `.cpp` | 修改 | 复用 `ComponentCatalog` 替代私有 `collectComponentCandidates()`，新增 `openAddComponentPopup()` |
| `source/Editor/TinyEditor/UIMainWindow.h` / `.cpp` | 修改 | 接通 `Component -> Add...` 及动态分类子菜单 `rebuildComponentMenu()` |
| `source/Editor/TinyEditor/PlayModeController.cpp` & `EditorEventDefine.h` | 修改 | 卸载前作废目录，重载成功后刷新菜单与候选表 |
| `source/Editor/TinyEditor/EditorApp.cpp` & `CMakeLists.txt` | 修改 | 接入 `ComponentCatalog` 生命周期与编译列表 |
| UI 后端的场景画布组件声明 | 配套修改 | 声明分类及用途；确认生成的 RTTR 注册信息可查询，编辑器不包含该组件头 |

---

## 5. 验收测试清单

### 5.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorComponentCatalogTests`（置于 `source/Tests/EditorComponentCatalog/`），自动化验证 rpp 类级 `metadata(...)` 生成位置与运行时 `type.get_metadata(...)` 读取（V7）、`HIDE_IN_ADD_COMPONENT` 与 `PrefabInstance`/`Bone` 兜底过滤（V8）、`CATEGORY=UI`+`UI_ROLE=Canvas` 发现与唯一候选/相机宿主约束（V6）、以及 Skybox/Transform 约束和目录代次失效（V9）；同时回归 Core、Undo 与 UI 契约单测：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests CoreEditorObjectLifecycleTests EditorUndoRedoTests UIContractTests EditorComponentCatalogTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\UIContractTests.exe
     .\source\bin\Windows\Debug\EditorComponentCatalogTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 打开 `D:\private\TestProj` 实测 V1–V9（验证 V4 新增 C++ `Behaviour` 并执行 `Assets -> Compile C++` 热重载刷新 `Component -> Scripts` 时，建议在副本 `D:\private\TestProj_Verify` 执行或测毕删除新建的临时 `.h/.cpp` 并重新编译还原）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 5.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 选中场景中空物体后展开 `Component` 顶级菜单 | 无任何空 Popup；按 `Camera` / `Light` / `Rendering` / `Bound` / `UI` / `Scripts` 等非空分组清晰展示全部真实组件 |
| **V2** | 点击 `Component -> Rendering -> Geometry` 或 `Light -> Point Light` | 目标物体立刻挂载该组件，Inspector 实时显示，可 `Ctrl+Z` 撤销 |
| **V3** | 选中物体按 `Ctrl+Shift+A`（或点 `Component -> Add...`） | Inspector 自动获得焦点并弹出 `Add Component` 搜索框，键盘输入即可过滤添加 |
| **V4** | 新建一个业务 C++ `Behaviour` 类并执行 `Assets -> Compile C++` | 编译热重载完成后，无需重启编辑器，`Component -> Scripts` 中自动出现该新脚本 |
| **V5** | 选中已有 `Transform3D` 的物体，展开 `Component -> Transform` | `Transform3D` 项自动置灰防止重复挂载 |
| **V6** | 用不同类型名、相同画布用途的测试组件验证三个入口 | 均按用途识别；非相机、重复挂载和候选歧义均被拒绝，卸载后无失效菜单回调 |
| **V7** | 重新生成带构造器、属性、方法的测试类，检查生成文件与运行时 `type.get_metadata` | 类级隐藏布尔值和分类、用途字符串可读，缺省与显式 false 不误隐藏，末个成员不误收类标记，属性元数据不丢失 |
| **V8** | 搜索 `PrefabInstance`、`Bone` 与自定义隐藏组件；模拟旧候选直接执行 | 主菜单与弹窗不列出，执行端拒绝，旧 Core 注册缺标记也拦截内部类型；已有 Prefab、骨骼仍能加载 |
| **V9** | 普通节点、根和相机分别尝试添加 Skybox；挂起添加后卸载或重载失败 | 只允许根和相机且不重复；旧请求失效，无悬空访问、误加组件、Undo 或脏标记 |
