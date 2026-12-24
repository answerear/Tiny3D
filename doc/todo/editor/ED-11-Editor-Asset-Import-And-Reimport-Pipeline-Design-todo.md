# ED-11 设计与实现计划：外部资产导入（Import）与 Reimport 后台管线

> **对应任务**：`ED-11`（`T5` 未覆盖的 P1 核心内容管线缺口）  
> **前置依赖**：
> - `ED-00`（`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`：`T3D_FILE_DIALOG.openFiles()` 与 `Dir::getAppExecutablePath()`，编辑器层零平台宏）
> - `ED-04`（`MetaFSMonitor` → 内存 `Resource::reload()` 热重载）
> - `ED-05`（`UIConsoleWindow` 实时查看导入错误日志）  
> **覆盖缺失菜单项**：
> - `Assets -> Import New Asset...`（`ID_MENU_ITEM_IMPORT_NEW_ASSET`）
> - `Assets -> Reimport`（`ID_MENU_ITEM_REIMPORT`）
> - `Assets -> Reimport All`（`ID_MENU_ITEM_REIMPORT_ALL`）
> - 顺带支持：**从操作系统文件管理器直接拖拽外部文件到编辑器窗口触发导入**（通过 SDL `SDL_DROPFILE` 事件透传）  
> **涉及模块**：`source/Editor/TinyEditor/`（复用现有 `source/Tools/Common/ImgconvIPC/` 与 `ImProgressDialog`）  
> **预估工作量**：3.5 人日  
> **文档状态**：待实施

---

## 1. 现状分析与引擎离线工具链核验

Tiny3D 在 `source/Tools/` 下已经建成三套完整、成熟的离线资产编译工具，但在 `TinyEditor` 中目前只有 `scc` 在打开工程时被悄悄调用一次，其余完全没有菜单入口：

| 资产类别 | 外部源格式 | 对应工具（通过 `Dir::getAppExecutablePath(...)` 跨平台解析） | 核验后的真实 CLI / 协议 |
|----------|-----------|--------------------------------------------------------------|--------------------------|
| **图片 / 纹理** | `.png` / `.jpg` / `.jpeg` / `.tga` / `.bmp` / `.hdr` / `.dds` | **`imgconv`**（`source/Tools/ImageConverter`） | 仓库已内置强类型构造库 **`source/Tools/Common/ImgconvIPC/Include/T3DImgconvArgs.h`**（`ImgconvArgs::input/outputDir/type(TextureImportType)/meta(true)/uuid(...)`），输出 `.ttex` + `.ttex.meta`！ |
| **3D 模型 / 骨骼 / 动画** | `.fbx` / `.mesh` (OGRE) | **`mconv`**（`source/Tools/MeshConverter`） | `mconv -i fbx -o tiny3d -b aabb -a -u reuse -d <defaultMat> -r <builtinResDir> -s <compiledShaderDir> <inputPath> <outputDir>`，输出 `.tmesh` / `.tskel` / `.tani` / `.tmat` / `.ttex` + `.meta`（`-u reuse` 自动复用既有 UUID 不断链！） |
| **ShaderLab 着色器** | `.shader` | **`scc`**（`source/Tools/ShaderCrossCompiler`） | `scc <inputPath> -t <hlsl\|glsl\|...> -o <Temp/Shaders> -u <shaderUUID>`（`ProjectManager::compileShader` 已有现成调用） |
| **纯拷贝文本/UI/数据资产** | `.rml` / `.rcss` / `.ttf` / `.otf` / `.txt` / `.json` | 直接拷贝进目标 `Assets/` 目录 | `Dir::copy` + 生成 `.meta` |

---

## 2. 核心架构：`AssetImportManager`（后台非阻塞导入队列）

文件：`source/Editor/TinyEditor/Import/AssetImportManager.h` / `.cpp`

遵循编辑器单例规范（`Allocator` + `Singleton<AssetImportManager>`，由 `EditorApp::startup()` / `shutdown()` 管理启停，**无 `static` 成员变量**）：

### 2.1 数据结构与异步状态机

```cpp
enum class ImportKind : uint8_t
{
    kTexture,      ///< imgconv
    kModel,        ///< mconv
    kShader,       ///< scc
    kDirectCopy,   ///< .rml / .rcss / .ttf / 普通数据
};

struct AssetImportTask
{
    ImportKind        kind          {ImportKind::kDirectCopy};
    String            sourcePath    {}; ///< 外部源文件路径（UTF-8）
    String            destAssetDir  {}; ///< 工程 Assets/ 下的目标物理目录
    UUID              reuseUUID     {}; ///< Reimport 时强制复用原 UUID，保持场景引用不断链
    TextureImportType texType       {TextureImportType::kDefault};
    bool              texGenMips    {true};
    bool              texPremulAlpha{false};
    bool              isReimport    {false};
};

struct ImportProgressSnapshot
{
    bool     running        {false};
    uint32_t completedCount {0};
    uint32_t totalCount     {0};
    uint32_t failedCount    {0};
    String   currentItem    {};
};
```

### 2.2 后台执行与 `ImProgressDialog` 联动（绝不卡死主线程）
1. **后台线程执行**：通过 `T3DPlatform` 现有线程池/工作线程顺序执行 `TArray<AssetImportTask>`，调用 `Process` 运行 `imgconv` / `mconv` / `scc`，并将子进程退出码与标准输出日志经 `EDITOR_LOG_INFO` / `EDITOR_LOG_ERROR` 实时流向 `ED-05` `Console` 面板；
2. **进度弹窗**：导入进行期间复用 `TinyImGui` 已有的 `ImProgressDialog`，主线程每帧从线程安全的 `ImportProgressSnapshot` 读取 `(completedCount / totalCount, currentItem)` 刷新进度条，支持 `[Cancel]` 取消剩余队列任务；
3. **帧末安全收尾**：全部任务完成后，投递一次 `T3D_AGENT.postFrameEndTask`：
   - 调用 `PROJECT_MGR.refreshAssets()` 与广播 `kEvtRefreshAssets`；
   - 对所有 `isReimport == true` 或覆盖了已有资产的 `UUID`，若在内存中已加载（`kLoaded`），调用 `res->reload()` 立刻刷新 Scene / Game 视口画面！

---

## 3. 源文件路径记录（打通真正的 `Reimport`）

为了支持对已导入的 `.ttex` / `.tmesh` 执行真正的 `Reimport`（例如美术在源 `.fbx` / `.png` 上做了修改，或在 `ED-10` 纹理 Inspector 里把 `TextureImportType` 从 `Default` 改成了 `Normal` 点 `Apply & Reimport`）：

- **源路径追溯策略**：
  1. 在 `MetaTexture` / `MetaMesh`（或在工程隐藏缓存 `Temp/ImportRecords.json`，若暂不改动 `T3DCore` 的 Meta Schema）记录 `assetUUID -> sourceFilePath`（优先存相对于工程父目录的路径，兼容跨机器，回退绝对路径）；
  2. 执行 `Reimport` 时：
     - **纹理 `.ttex`**：若 `sourceFilePath` 仍存在，按当前 `MetaTexture` 的 `importType / generateMipmaps / premultiplyAlpha` 重新组装 `ImgconvArgs` 并传入 `.uuid(meta->getUUID())` 调 `imgconv` 重新导出，**100% 保留原 UUID**；若源图已被移走，弹出文件对话框让用户重新指定源文件或取消；
     - **模型 `.tmesh`**：若源 `.fbx` 存在，携带 `-u reuse` 调 `mconv` 重导，自动复用目录下全部已有 `.meta` UUID；
     - **Shader `.shader`**：直接重跑 `scc` 编译到 `Temp/Shaders/` 并重载对应 `Shader` 资源（无需外部源文件，`.shader` 本身就在 `Assets/` 内！）；
     - **其他资产（`.tmat` / `.tprefab` / `.tscene`）**：重新校验并刷新 `.meta` 与内存 `reload()`。

---

## 4. 逐个缺失菜单项实现指导

所有导入菜单统一启用条件：`PROJECT_MGR.isProjectOpened() && !PLAY_MODE_CTRL.isPlaying() && !ASSET_IMPORT_MGR.isRunning()`。

### 4.1 `Assets -> Import New Asset...`（`ID_MENU_ITEM_IMPORT_NEW_ASSET`）
1. 构造 `FileDialogOptions`（使用 `ED-00` 平台无关 `T3D_FILE_DIALOG.openFiles(opts)` 支持一次多选批量导入）：
   ```cpp
   FileDialogOptions opts;
   opts.title   = STR(TXT_IMPORT_NEW_ASSET);
   opts.filters = {
       { "All Supported Assets", "*.fbx;*.mesh;*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.hdr;*.shader;*.rml;*.rcss;*.ttf;*.otf" },
       { "3D Models",            "*.fbx;*.mesh" },
       { "Images / Textures",    "*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.hdr" },
       { "Shaders",              "*.shader" },
       { "UI & Fonts",           "*.rml;*.rcss;*.ttf;*.otf" },
       { "All Files",            "*.*" }
   };
   TArray<String> files = T3D_FILE_DIALOG.openFiles(opts);
   ```
2. 目标导入目录：取 `UIProjectWindow` 当前选中的文件夹物理路径（若当前在 Favorites 或无选中，回落到 `PROJECT_MGR.getAssetsPath()`）；
3. 根据文件扩展名自动分类为 `ImportKind` 并入队 `ASSET_IMPORT_MGR.enqueueImport(tasks)`：
   - 贴图类：默认 `TextureImportType::kDefault`（若文件名含 `_n` / `_normal` / `normal` 可智能默认 `kNormal`，贴心小优化！）；
   - 模型类：调用 `mconv` 自动带出网格/材质/贴图与 `.meta`；
   - Shader 类：先拷入目标目录、生成 `MetaShaderLab`，再调 `scc` 编译；
   - 其他：直接拷贝并补齐 `.meta`。

### 4.2 `Assets -> Reimport`（`ID_MENU_ITEM_REIMPORT`）
- **启用条件**：Project 面板已选中一个有效资产节点（文件或文件夹），且非内置只读资产。
- **行为**：
  - 若选中单个文件：按 §3 策略对该资产执行单文件 Reimport；
  - 若选中文件夹：递归收集该文件夹下所有可重导资产批量加入导入队列。

### 4.3 `Assets -> Reimport All`（`ID_MENU_ITEM_REIMPORT_ALL`）
- **行为**：
  1. 弹出 `ImMessageBox` 二次确认（提示大工程耗时可能较长）；
  2. 全量扫描工程 `Assets/`：
     - 重新编译所有 `.shader`（`scc`）至 `Temp/Shaders/`；
     - 对所有存在有效源路径记录的 `.ttex` / `.tmesh` 重新执行 `imgconv` / `mconv`；
     - 补全缺失 `.meta`、重建资产树并重载当前场景已加载资源。

### 4.4 OS 文件拖入窗口自动导入（可选加分项）
- 在 `EditorApp::pollEvents()` 中监听 SDL 已原生支持的 `SDL_DROPFILE` 事件：将拖入的外部文件路径直接交给 `ASSET_IMPORT_MGR.enqueueFilesToCurrentFolder(...)`，零平台代码即可实现从 Explorer / Finder 直接把 `.fbx` / `.png` 拖进编辑器自动导入！

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/Import/AssetImportManager.h` / `.cpp` | 新增 | 后台导入队列、工具参数装配（复用 `ImgconvArgs` 与 `Dir::getAppExecutablePath`）、源路径记录与帧末热重载 |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 接通 `Import New Asset...` / `Reimport` / `Reimport All` |
| `source/Editor/TinyEditor/UIProjectWindow.cpp` | 修改 | 右键菜单同步挂接 `Import New Asset...` 与 `Reimport` |
| `source/Editor/TinyEditor/EditorApp.h` / `.cpp` | 修改 | 管理 `AssetImportManager` 生命周期、绘制 `ImProgressDialog`、监听 `SDL_DROPFILE` |
| `source/Editor/TinyEditor/CMakeLists.txt` | 修改 | 链接 `ImgconvIPC` 头文件/库，加入 `Import/*.cpp` |

---

## 6. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 点击 `Assets -> Import New Asset...` 多选 3 张 `.png` + 1 个 `.fbx` | 弹出进度框流畅后台导入不卡界面；目标目录生成 `.ttex` / `.tmesh` / `.tmat` 与 `.meta`，Project 面板自动刷新，拖拽进场景立即可渲染 |
| **V2** | 选中已导入纹理，在 `ED-10` Inspector 将类型改为 `Normal` 并点击 `Apply & Reimport`（或右键 `Reimport`） | `imgconv` 复用原 UUID 重新生成法线贴图，场景中所有引用该纹理的材质无需重绑、画面立刻刷新 |
| **V3** | 选中 `.shader` 文件执行 `Reimport` | `scc` 重新编译到 `Temp/Shaders/`，场景着色效果自动热更新；若 Shader 有语法错误，红字日志清晰输出到 Console |
| **V4** | 执行 `Assets -> Reimport All` 期间点击进度框 `Cancel` | 安全取消剩余任务，已完成部分资产与 `.meta` 完整不损坏 |
| **V5** | 从系统资源管理器直接拖一张 `.png` 到 `TinyEditor` 窗口 | 自动导入到当前选中的 Project 目录并显示在资产列表中 |
