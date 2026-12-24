# ED-10 设计与实现计划：核心资产创建与资产 Inspector（Material / Texture / Shader / Mesh / UI Document）

> **对应任务**：`ED-10`（`T5` 未覆盖的 P1 核心内容生产缺口）  
> **前置协同**：`ED-06`（Project 面板选中资产、`+` 按钮与右键菜单）、`ED-04`（保存资产后自动驱动内存热重载）  
> **覆盖缺失菜单项**：
> - `Assets -> Create -> Material`（`ID_MENU_ITEM_MATERIAL`）
> - `Assets -> Create -> Shader`（`ID_MENU_ITEM_SHADER`）
> - `Assets -> Create -> Render Texture`（`ID_MENU_ITEM_RENDER_TEXTURE`，可选或按引擎能力支持）
> - `Assets -> Create -> UI Document`（新增 `ID_MENU_ITEM_UI_DOCUMENT`，首个模板为 RML + RCSS）
> - `Assets -> Properties`（`ID_MENU_ITEM_PROPERTIES`：在 Inspector 聚焦选中资产的属性）
> - **Inspector 资产编辑模式**（打破当前 Inspector 仅支持 `GameObject` 的限制！）  
> **涉及模块**：`source/Editor/TinyEditor/`（主体）、`source/Core/`（仅核查 `Material` 保存写回 API，按需最小补齐）  
> **预估工作量**：4.5 人日  
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **当前内容生产的最大断点**：
   - 在 `TinyEditor` 中用户目前**无法新建任何材质 `.tmat`、着色器 `.shader` 或 RmlUi 界面文档 `.rml`**；
   - 点击 Project 面板中的 `.tmat`、`.ttex`、`.tmesh`、`.tshader`、`.tprefab` 时，Inspector **毫无反应**（`UIInspectorWindow` 仅订阅了 `kEvtGameObjectSelected`），导致想调一个材质颜色、换一张贴图或改渲染队列都只能手改 JSON 文件！
2. **引擎资产底座已完备**：
   - `T3DMaterial.h` 完整支持 ShaderLab `Properties` 声明（`Integer`、`Float`、`Range(min, max)`、`Color`、`Vector`、`2D`/`Cube` 纹理采样器），且已有 `ShaderConstantParam`、`ShaderSamplerParam` 与 `T3D_SERIALIZER_MGR` 序列化；
   - `T3DMetaTexture.h`（`TextureImportType::kDefault / kUI / kNormal`、`generateMipmaps`、`premultiplyAlpha`）、`T3DMetaMaterial.h`、`T3DMetaShaderLab.h`、`T3DMetaShader.h` 的 `.meta` 反射结构全部就绪。

---

## 2. 逐个缺失 `Assets -> Create` 菜单项实现指导

所有创建入口同时挂载在 **主菜单 `Assets -> Create`**、**Project 工具栏 `+` 按钮** 与 **Project 面板右键菜单**（共用同一套业务函数，目标目录取当前选中文件夹，名称通过 `generateUniqueChildName` 自动递增不重名）：

### 2.1 `Assets -> Create -> Material`（`ID_MENU_ITEM_MATERIAL`）
- **生成文件**：`<targetDir>/New Material.tmat` + 自动生成 `.tmat.meta`；
- **默认模板内容**：
  - 构造一份默认 `Material` 对象（默认绑定引擎内置标准 Lit/PBR 或 Unlit Shader UUID，取自 `PROJECT_MGR.getBuiltinAssetRoot()` 中默认内置 Shader，预设白色主色与默认 RenderQueue）；
  - 经 `T3D_SERIALIZER_MGR` 写出标准 `.tmat` 文件；
  - 刷新资产树（`PROJECT_MGR.refreshAssets()` + `kEvtRefreshAssets`），**自动在 Project 中选中该新材质并在 Inspector 中立即打开材质编辑界面**！

### 2.2 `Assets -> Create -> Shader`（`ID_MENU_ITEM_SHADER`）
- **生成文件**：`<targetDir>/New Shader.shader` + `.shader.meta`（`MetaShaderLab`，自动分配 `shaderUUID`）；
- **默认模板内容**：写入一份符合 Tiny3D ShaderLab 语法（见 `T3DMaterial.h:37-70`）的最小可编译模板（含 `Properties`（`_BaseColor`、`_MainTex`）+ `SubShader` + HLSL 顶点/片元入口）；
- **自动触发编译**：创建完成后立即调用 `PROJECT_MGR` 单文件编译逻辑（`scc` 编译至 `Temp/Shaders/`），使新 Shader 立刻可被材质下拉选择使用！

### 2.3 `Assets -> Create -> UI Document`（新增 `ID_MENU_ITEM_UI_DOCUMENT`）

- **创建资产**：菜单按可用模板生成文件，不实例化运行时画布。首个模板采用 RmlUi 的 `.rml` 布局和 `.rcss` 样式资源，模板放在资源文件中。两者及其 `.meta` 共用去重后的基名，布局以相对路径引用实际生成的样式文件。无模板时置灰；已有文件仍可按普通文本预览和编辑。
- **场景配置**：通过 [ED-08](ED-08-Editor-GameObject-Create-Menu-Design-todo.md) 给相机添加场景画布，在 Inspector 通过反射属性指定文档路径。资产创建器不查找后端组件、不写死组件属性名、不操作 DOM。
- **运行时加载**：业务通过 `UISystem::createCanvas` 在没有场景画布的相机上创建受管画布，按需绑定模型、订阅动作，再调用 `UICanvas::loadDocument`。模板格式由后端决定，Core 不解析 RML/RCSS。详见 [UI 接口约定](../UI-System-Interface-Design-todo.md)。

### 2.4 `Assets -> Properties`（`ID_MENU_ITEM_PROPERTIES`）
- 启用条件：Project 面板选中任意有效 `AssetNode`；
- 回调：派发 `kEvtAssetSelected(assetNode)` 并自动展开聚焦 `UIInspectorWindow`。

---

## 3. Inspector 资产编辑模式架构设计（核心交付）

### 3.1 `UIInspectorWindow` 双目标状态机

在 `EditorEventDefine.h` 中新增事件：
```cpp
/// 选中 Project 中的资产节点，参数：EventParamAssetSelected (AssetNode*)
kEvtAssetSelected,
```

在 `UIInspectorWindow` 中抽象当前检视目标（与 Hierarchy/Project 选择互斥，支持 `Lock` 扩展）：
```cpp
enum class InspectTargetType : uint8_t
{
    kNone,
    kGameObject,
    kAsset,
};
```
- 收到 `kEvtGameObjectSelected(go)`（非空）→ 切换至 `kGameObject` 模式（保留全部现有逻辑）；
- 收到 `kEvtAssetSelected(assetNode)`（非空）→ 切换至 `kAsset` 模式，按 `assetNode->getMeta()->getType()` 分发给对应专用资产绘制器 `IAssetInspector`（置于 `source/Editor/TinyEditor/AssetInspectors/`）。

### 3.2 四类核心资产 Inspector 绘制器设计

#### 1) `MaterialAssetInspector`（`.tmat` —— 最高价值！）
- **加载方式**：按 `meta->getUUID()` 通过 `T3D_MATERIAL_MGR` 加载/获取活动 `MaterialPtr`（编辑实时生效于场景中所有引用该材质的物体！）；
- **UI 布局**：
  - **Header**：材质名称、UUID、资产路径、`[Apply / Save]` 与 `[Revert]` 按钮（支持勾选 `Auto Save` 或编辑失焦后一键落盘保存）；
  - **Shader 选择器**：复用 `ImPropertyDrawer` 的资产槽选择器（支持从 Project 拖拽 `.tshader` / `.shader` 或弹窗筛选），切换 Shader 后重新对齐该 Shader 声明的 `Properties` 参数列表；
  - **Shader Properties 动态面板**：遍历 `Material` 当前 `Shader` 的所有声明属性，按类型渲染对应 ImGui 控件：
    - `Color` → `ImGui::ColorEdit4`
    - `Float` → `ImGui::DragFloat`
    - `Range(min, max)` → `ImGui::SliderFloat`
    - `Integer` → `ImGui::DragInt`
    - `Vector` → `ImGui::DragFloat4`
    - `2D / Cube` 采样器 → 纹理缩略图预览 + 资产槽（**支持从 Project 直接拖拽 `.ttex` 贴图进入！**）
  - **Render State & Keywords**：
    - `RenderQueue` 下拉/数值（Background 1000 / Geometry 2000 / AlphaTest 2450 / Transparent 3000 / Overlay 4000）；
    - Shader Keyword 勾选框（如 `_ALPHATEST_ON`、`_NORMALMAP` 等）。
- **实时预览与保存**：
  - 拖动滑块/拾色器时直接更新内存 `Material` 的 Uniform/Sampler，**Scene 与 Game 视口实时所见即所得**；
  - 点击 `Save`（或 `Ctrl+S` 时连带保存脏材质）通过 `T3D_SERIALIZER_MGR` 序列化写回原 `.tmat` 文件。

#### 2) `TextureAssetInspector`（`.ttex` + `.ttex.meta`）
- **导入设置区（编辑 `MetaTexture`）**：
  - `Texture Type` 下拉框：`Default` / `UI (2D & Sprite)` / `Normal Map`（对应 `T3DMetaTexture.h` 的 `TextureImportType`）；
  - `Generate Mipmaps` 复选框；
  - `Premultiply Alpha` 复选框；
  - `sRGB` / 过滤模式 / 寻址模式（按 `MetaTexture` 已有字段映射）；
  - `[Revert]` 与 `[Apply & Reimport]` 按钮（保存 `.meta` 并调用 `ED-11` 的 `imgconv` 重新导入，若源图丢失则提示并仅保存采样参数）。
- **预览区**：
  - 在底部绘制带棋盘格透明背景的 `ImGui::Image` 纹理缩略图 + 通道切换按钮（`RGBA / R / G / B / A`）；
  - 展示元信息：`Width × Height`、`PixelFormat`、`MipLevels`、预估显存占用（KB/MB）。

#### 3) `MeshAssetInspector`（`.tmesh`）
- **只读信息面板**：
  - 展示 `SubMesh` 数量与各 SubMesh 名称、顶点数、三角形数、顶点属性布局（Position / Normal / Tangent / UV0 / SkinWeights）、包围盒 `AABB` 尺寸范围；
  - 列出关联的 Skeleton / Animation 资产（若是蒙皮网格）；
  - 提供 `[Reimport]` 按钮（协同 `ED-11`）及“一键实例化到当前场景”快捷按钮。

#### 4) `ShaderAndTextAssetInspector`（`.shader` / `.tshader` / `.rml` / `.rcss` / `.h` / `.cpp` / `.tprefab`）
- **`.shader` / `.tshader`**：展示 `ShaderUUID`、包含的后端变体列表（HLSL / GLSL / SPIR-V / MSL / ESSL）、`MaxLOD`、`Properties` 清单、只读源码预览与 `[Compile Shader]` / `[Open in IDE]` 按钮；
- **`.rml` / `.rcss` / `.h` / `.cpp`**：只读文本前 200 行代码预览 + `[Open in External Editor]` 按钮（调用 `ExternalIDELauncher` / `T3D_DESKTOP_SHELL.openFile`）；
- **`.tprefab`**：展示 Prefab 根结构摘要、节点数、组件清单与 `[Instantiate into Scene]` / `[Open Prefab]`（预留给 `ED-15`）按钮。

---

## 4. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/AssetInspectors/IAssetInspector.h` | 新增 | 资产 Inspector 绘制器基接口 |
| `source/Editor/TinyEditor/AssetInspectors/MaterialAssetInspector.h` / `.cpp` | 新增 | `.tmat` 材质实时可视化编辑与保存 |
| `source/Editor/TinyEditor/AssetInspectors/TextureAssetInspector.h` / `.cpp` | 新增 | `.ttex` 缩略图预览与 `MetaTexture` 编辑 |
| `source/Editor/TinyEditor/AssetInspectors/MeshAssetInspector.h` / `.cpp` | 新增 | `.tmesh` 几何与 SubMesh 详情面板 |
| `source/Editor/TinyEditor/AssetInspectors/ShaderAndTextAssetInspector.h` / `.cpp` | 新增 | `.shader` / `.rml` / 源码 / `.tprefab` 预览与快捷操作 |
| `source/Editor/TinyEditor/UIInspectorWindow.h` / `.cpp` | 修改 | 增加 `kAsset` 模式与 `kEvtAssetSelected` 订阅 |
| `source/Editor/TinyEditor/UIProjectWindow.cpp` & `ProjectManager.h/.cpp` | 修改 | 单击资产派发 `kEvtAssetSelected`；实现 `createMaterialAsset` / `createShaderAsset` / `createUIDocumentAsset` |
| `source/Editor/TinyEditor/UIMainWindow.cpp` & `EditorEventDefine.h` | 修改 | 接通 `Assets -> Create -> Material / Shader / UI Document` 与 `Assets -> Properties` |
| `source/Editor/TinyEditor/CMakeLists.txt` | 修改 | 加入 `AssetInspectors/*.cpp` |

---

## 5. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 右键 Project 文件夹 → `Create -> Material`，将其拖拽到场景 Cube 的 `Geometry` 材质槽 | 自动生成 `.tmat` + `.meta`，选中后 Inspector 展示全部 Shader 参数；拖动颜色/纹理槽时 Scene 中 Cube 实时变色/换贴图 |
| **V2** | 点击材质 Inspector 的 `Save`，关闭并重新打开场景 | 材质修改完整落盘保留，无丢失 |
| **V3** | 执行 `Assets -> Create -> Shader` | 生成可编译的默认 `.shader` 模板并自动调用 `scc` 编译出 `.tshader`，可立即被新材质选用 |
| **V4** | 在 Project 中点击 `.ttex` / `.tmesh` / `.rml` / `.tprefab` | Inspector 自动切换到对应资产视图：纹理有预览图与尺寸格式、网格有 SubMesh 与三角面统计、文本资产可预览并一键打开外部编辑器 |
| **V5** | 在 Hierarchy 选中物体 与 在 Project 选中资产 之间来回切换 | Inspector 无缝切换模式，无悬空指针、无状态串扰 |
| **V6** | 连续创建两份 UI Document，分别用于场景预览及独立运行 | 文件不互相覆盖，各自引用正确的样式；创建资产不改场景，无运行时后端时仍能查看源文件 |
