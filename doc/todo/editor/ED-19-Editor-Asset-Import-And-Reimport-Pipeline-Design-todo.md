# ED-19 设计与实现计划：外部资产导入与重导

> 状态：待实施。一次导入以“一个源及其全部产物”为提交单位，包含资产、旁路元数据和持久化清单。工具退出成功不等于可以覆盖工程文件。
> 入口：`Assets → Import New Asset...`、`Reimport`、`Reimport All`、系统文件拖入和 [ED-18 Inspector](ED-18-Editor-Asset-Creation-And-Asset-Inspector-Design-todo.md) 的 Apply & Reimport。

## 1. 现有工具与限制

- `source/Tools/Common/ImgconvIPC/Include/T3DImgconvArgs.h` 支持单张输出、`--uuid` 和 `fromImportSettings`。`MetaTexture` 有 `SourceHash` 和 `TextureImportSettings`，哈希不能反推出源文件位置。不同类型的默认值以及工具可表达的采样参数需要逐项核对。
- `source/Tools/MeshConverter/Source/T3DConverterCommand.cpp` 和 `T3DFBXImporterNew.cpp::lookupReusableUUID` 表明：**`mconv -u reuse` 只尝试复用输出目录中同名已有 `.meta` 记录的 UUID**。没有有效记录时可能新建 UUID。它不保留旧材质参数、纹理内容或手工修改，也不证明同名文件属于本次导入。FBX 导入还会经 `ImgconvClient` 生成伴生纹理。
- `ProjectManager::compileShader` 已调用 `scc`，但按当前编辑器后端选择语言并拼接参数。`T3DShaderCross.cpp` 支持 `-t <csv>`，按输入基名写 `.tshader`；不同文件夹中的同名源可能冲突。编译和重导须校验实际文件，不能只看退出码。
- `source/Platform/Include/Process/T3DProcess.h` 当前是 `start(exePath, cmdLine)`。以下 argv、工作目录、管道捕获和可取消执行均依赖 [ED-00 平台扩展](../platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md)，不假设旧接口已支持。

## 2. 入口与调度

按 ED-01 方式 A，Import New Asset、Reimport、Reimport All 三个菜单项分别关联 `ID_CMD_ASSET_IMPORT_NEW`、`ID_CMD_ASSET_REIMPORT`、`ID_CMD_ASSET_REIMPORT_ALL`。系统拖入为导入命令提供已复制的路径参数，不模拟菜单点击，不重复弹出选文件对话框。

`source/Editor/TinyEditor/Import/AssetImportManager` 拟负责分类、导入计划、清单和提交，不自建第二套全局线程池或进度队列。`UIMainWindow`、`UIProjectWindow` 与 Inspector 经 ED-01 `ImShortcutManager` 共享命令，工程关闭、播放中、目标只读或 ED-17 报告有冲突任务时禁用。所有入口都复核工程会话和目标目录。

1. **Import New Asset**（`ID_MENU_ITEM_IMPORT_NEW_ASSET`）：通过 ED-00 文件对话框多选，按实际可用的图片编解码器、FBX/OGRE 转换器、Shader、文本/UI/字体等生成过滤器。记录当前可写 Project 文件夹，未选时取 `Assets/`；解析真实路径，拒绝越界、源目标相同、内置目录和单独导入 `.meta`。未知格式须确认是否仅复制。
2. **系统拖入**：`T3DAppEvents.h` 已定义 `APP_DROPFILE` 和 `event.drop.file`。在 `EditorApp::processEvents(const AppEvent &event)` 中校验窗口、类型和非空路径，回调返回前复制成自有 UTF-8 `String`，按批次交给与菜单相同的入口。保留原有 ImGui、窗口与 Agent 分发。`T3DSDLApplication.cpp` 目前复制事件后通知监听者并分发，须由 **Platform** 在所有同步消费者返回后统一释放原生路径一次，覆盖拒绝导入、提前退出及同样持有字符串的拖放事件；开始/完成事件可为空。编辑器不保存借用指针、不自行释放、不另开事件循环。平台生命周期补齐后才启用。
3. **Reimport**（`ID_MENU_ITEM_REIMPORT`）：由选中产物反查所属记录。选择模型的材质、骨骼、动画或纹理时展示整个受影响组，不能只重做其中一个文件。递归文件夹按记录 ID 去重，列出组内位于目录外的产物。无记录的普通材质、场景和 Prefab 不伪装成可重导资源；允许另行校验或明确绑定来源。
4. **Reimport All**（`ID_MENU_ITEM_REIMPORT_ALL`）：按持久化记录及工程内 `.shader` 源去重，显示源缺失、冲突、只读及预计受影响数量，确认后执行。不遍历所有 `.meta` 强制重建 UUID，不把派生产物作为新源反复转换。

调度统一交给 ED-17 `EditorTaskManager`：提交不可变计划（工程代次、记录版本、路径、选项、输入摘要、输出范围），协调发布、播放、文件操作和同目标写锁。后台只做文件与工具工作；主线程处理对话框、ED-10 文档、资源对象、`ImProgressDialog` 及完成通知。通过 ED-00 拟新增的 `Process::start(ProcessStartInfo)` 传可执行文件、独立 argv、显式工作目录、stdout/stderr 捕获与取消控制，持续排空两路输出并汇入 ED-07 Console。区分启动失败、非零退出、超时、取消与产物验证失败。

## 3. 持久化清单与归属

拟新增工程级 `ProjectSettings/ImportManifest.json`，随工程保存和版本管理，不放在 `Temp/`、`Library/` 或发布包中。以版本化记录保存一对多关系；临时反向索引可从清单重建。

- **来源**：`schemaVersion`、稳定 `importId`、记录版本、导入类型、源路径及基准、源内容摘要、关联输入（如 FBX 贴图、Shader 包含文件）及摘要、工具版本和完整生效参数。优先工程相对路径；外部源可使用可迁移源根及相对路径，绝对路径需提示可移植性。缺源时提供重新定位、跳过或取消，换源须确认，成功提交后才改清单。
- **产物列表**：逐项记录逻辑子项标识、角色（主资源/材质/纹理/骨骼/动画/编译产物等）、相对路径、类型、UUID、对应 `.meta` 路径、上次生成的内容及元数据摘要、归属与保护状态。Shader 同时记录源 UUID 和 `shaderUUID`。`Temp/shaders` 的结果可删除重建，身份仍取自源 `.meta`。`MetaTexture::SourceHash` 不能代替产物摘要。
- **索引和移动**：按规范化路径和 UUID 双向查找唯一写入者；共享依赖只登记引用，不把其他来源的文件纳入可覆盖集。ED-09 移动/改名时同步清单并保留原逻辑子项，丢失映射时要求核对；复制产生新身份，不继承原组写权限。清单缺失、版本不支持或记录冲突时停止自动覆盖，允许重新绑定并预览差异。
- **用户修改**：ED-18 保存伴生材质时标记为受保护，不把人工版本当作上次工具输出。即使文档已保存，也要比较磁盘摘要和上次生成基线。ED-10 `EditorDocumentManager` 先处理未保存修改；保存后仍要重新判断覆盖冲突。取消或未解决的脏文档阻止该组提交。

## 4. 隔离执行与产物核验

每个源在工程同卷、监控根之外使用独立 `Temp/import/<任务ID>/<记录ID>/`，区分输入快照、工具输出和备份。暂存目录只用于本次操作，不以旧文件存在作为已生成的证据。保留输入相对布局与依赖，工具不得向正式 `Assets/` 或已挂载的 `Temp/shaders` 直接写入。

### 4.1 各类转换

- **独立纹理**：用 `ImgconvArgs::fromImportSettings(src, stagedDst, settings, true, true)` 构造单文件 argv，重导显式 `.uuid(原UUID)`，按实际支持传 `TextureType`、mip、预乘、翻转、尺寸、压缩、颜色空间和采样选项。重读 `.ttex`、`.ttex.meta` 并比较 UUID、设置与源摘要；参数无法表达时禁用或报错。不得先把 Inspector 草稿写进正式 `.meta`。
- **模型**：先把本记录拥有且校验通过的旧 `.meta` 按工具预期的输出相对文件名复制进隔离输出目录，必要的配套文件也只复制副本；记录种子清单，排除未被工具实际生成的残留。缺失或损坏的既有元数据先恢复可信备份或中止，不能在空暂存目录指望 `reuse` 保号。调用参数示意：`mconv -i fbx -o tiny3d -b aabb -a -u reuse -d <默认材质> -r <Temp/builtin> -s <Temp/shaders> <源> <隔离输出>`。OGRE 使用 `-i ogre`，按需提供 `-m`，仅对已验证的转换组合开放。默认材质及已编译 Shader 作为只读依赖。收集实际产生的 `.tmesh`、`.tskel`、`.tani`、`.tmat`、`.ttex` 和配对 `.meta`，验证内部引用；单组中多个输入映射到同一输出时必须在转换前或工具报告中识别，不能仅靠扫描最终目录。
- **Shader**：外部导入先暂存 `.shader` 源与 `.shader.meta`；之后以工程内源为准。按 ED-18 区分源 UUID 和编译 UUID。监控创建的 `MetaShaderLab` 可能带 `UUID::INVALID`，须先核对归属、分配并持久化 `shaderUUID`、回读再传 `-u`；已有有效值始终复用。`scc <源> -t <csv> -o <隔离输出> -u <shaderUUID>` 一次生成所需语言。隔离输出不在 MetaFS 监控范围内，若工具只写 `.tshader`，先读出并核对其 UUID，再据此创建 `.tshader.meta`，回读一致才更新 `Temp/shaders`。编辑预览覆盖当前后端，发布采用 [ED-20](ED-20-Editor-Project-Settings-And-Build-Run-Design-todo.md) 的目标后端集合并逐语言验收。
- **直接复制**：`.rml`、`.rcss`、字体、文本等保留必要相对路径，创建或复用相应元数据，核查布局与样式依赖。没有外部权威源的本地创作文件只校验，不用旧副本覆盖。

### 4.2 提交前差异与冲突

以工具报告、实际产物和上次记录做三方核对。检查所有输出均位于隔离根内，名称大小写和相对路径在目标平台无冲突；检查每对文件的类型、反序列化、有效 UUID、依赖和旧子项身份。已存在的同一逻辑子项若意外换号即失败。

- 同组、原 UUID、内容和 `.meta` 均未被改动的输出可替换。新增项只允许写到未被占用的位置；不同来源同名、无归属旧文件、共享纹理、UUID 重复、人工修改或意外删除均须提示，默认保留原件并阻止该组覆盖。
- 提供跳过整组、选择独立目标重新转换、对本组人工修改明确确认并备份后覆盖。若要保留手改材质并更新网格，必须验证旧材质 UUID、依赖和新网格引用兼容，保留其保护状态；无法验证则整组停止。不得通过改一个文件名或 UUID 破坏组内引用。
- 上版有、本次没有的子项列为待处理，不自动删除。先确认无外部引用、无用户改动且仍属本组，获明确同意后才纳入同一事务移除；否则保留并标记脱离自动覆盖。

## 5. 提交、回滚和取消

1. **提交前**：主线程复核工程代次、ED-10 脏状态、输入与目标摘要。ED-17 串行化清单更新，基于最新版本合并无冲突记录，防止并发丢写。ED-11 暂缓本组监控通知，先写事务日志，备份被替换/移除的资源、`.meta` 和旧清单，列出本次新增路径。
2. **提交中**：按同卷替换逐项安装并回读，最后替换清单并记录提交完成。多文件替换不是单一原子操作；任一步失败都按日志逆序恢复旧组及清单，删除本次新文件。回滚失败保留备份、阻止继续写入并提示恢复路径。异常退出后，下次打开工程先检查未完成日志再扫描资产。
3. **取消**：立即停止派发新组。转换中请求取消并等待工具及其子进程（包括模型转换派生的图片转换）退出、排空输出，再丢弃暂存；不能保证进程已停止时隔离目录并禁止提交。已进入替换区则延迟取消至当前组完整提交或回滚，不能中途拆组。已完成组保留，报告成功、跳过、失败、取消和未执行数量。切换工程或退出时先收尾，旧会话回调不得写入新工程。
4. **提交后**：仅对成功组在主线程帧末合并监控与自写事件，刷新资产树并通知选择者。由 ED-11 筛选已加载、来源明确且受支持的 Texture、Shader、Mesh、Material，按依赖组调用 [Core 热重载计划](../core/Core-Resource-Hot-Reload-todo.md) 拟新增的 `ResourceManager::reloadResource(uuid)`；Shader 同时考虑逻辑引用和编译产物。其他类型、接口未就绪或刷新失败时区分“磁盘已提交、内存待刷新”，保留可恢复状态并提示重新加载；失败或取消的未提交组不触发热重载。

## 6. 接线与验收

在 `TinyEditor/Import/` 拆分计划、清单读写、工具适配与事务提交；`EditorApp` 接入事件和工程生命周期，`UIMainWindow`、`UIProjectWindow`、Inspector 注册命令，`CMakeLists.txt` 接入 `ImgconvIPC`。平台负责路径释放和进程能力，编辑器层不增加平台分支。

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorAssetImportTests`（置于 `source/Tests/EditorAssetImport/`），针对 `ImportManifest.json` 读写、隔离目录暂存与旧 `.meta` 预置保号、三方差异/冲突判定、事务日志故障注入回滚及取消清理做自动化验收；同步回归 `PlatformDesktopTests`（覆盖 `ProcessStartInfo` 与拖放路径释放）、`EditorTaskManagerTests` 与 `CoreResourceHotReloadTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorAssetImportTests PlatformDesktopTests
     .\source\bin\Windows\Debug\EditorAssetImportTests.exe
     .\source\bin\Windows\Debug\PlatformDesktopTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（涉及写入 `Assets/` 与 `ProjectSettings/ImportManifest.json`，使用副本）**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify`，另备含中文与空格路径的测试图片（`.png`/`.jpg`）、多材质 `.fbx` 模型与 `.shader` 源文件，启动编辑器逐项验证第 1–5 项（菜单多选、系统拖入、清缓存重开、`Reimport` / `Reimport All`、中途取消与冲突保护）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```

### 6.2 验收场景清单

1. 多选中文及带空格路径的图片和 FBX，再从系统拖入文件。验证 UI 可响应、路径复制有效、拒绝/退出分支无泄漏或重复释放。
2. 删除可再生缓存并重开工程，按清单定位来源。纹理调整为 `kNormalMap` 后重导，检查设置、源摘要、UUID、材质引用；移动源后取消或重定位，失败不得改旧记录。
3. 模型含多个材质与贴图，验证暂存带旧 `.meta` 后重导保号。手改并保存一个材质，另一个模型生成同名纹理，再测缺 `.meta`、子项更名/移除，均不静默覆盖或断链。
4. 重导带无效 `shaderUUID` 的源并重启复查；注入重复基名、编译失败或缺语言，旧编译结果仍可用且不会误触发重载。
5. 批量任务在转换中取消、提交中取消，模拟写到一半磁盘失败、清单写失败和异常退出。核对恢复后每组资源、元数据和清单属于同一版本，已提交组保留，进程停止且无跨工程回调。
