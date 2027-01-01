# Core：已加载资源热重载契约

> 待实施，配套 [ED-11 场景与热重载](../editor/ED-11-Editor-File-Scene-Lifecycle-And-HotReload-Design-todo.md) §5。只处理已加载、可追溯到工程档案的 Texture、Shader、Mesh、Material。场景、Prefab、脚本 DLL、未保存编辑文档、运行时生成资源不走本接口。

## 1. 现有能力与缺口

- `source/Core/Include/Resource/T3DResourceManager.h` 与 `Source/Resource/T3DResourceManager.cpp`：`getResource(const UUID &)` 返回缓存裸指针，不触发加载；`Resource::getState()` 可判断 `Resource::State::kLoaded`。普通 `load` 会命中缓存，`unload` 先调用 `onUnload`，两者串联无法保证失败后旧资源可用。
- `mResourcesCache` 按 UUID 持有对象，`mResourcesLookup` 用文件名或名称索引裸指针，`mResToUUIDMap` 保存反向键。`insertCache` 遇到重复 UUID 不替换原项，`removeCache` 未清反向记录；不能用重复插入发布新版本，也不能只替换 UUID 表。路径加载还可能产生别名。
- `T3DMaterial.cpp` 载入 Shader 和贴图，`T3DGeometry.cpp` 解析 Mesh、子网格及材质，`T3DSkybox.cpp` 持有材质。已有智能指针、子对象指针、材质克隆和已录制渲染命令不会因缓存换键而自动更新。

## 2. 拟增接口与职责

在 `ResourceManager` 公共区增加以下 Editor 专用入口，声明、定义、派生类型支持与调用同受 `#if defined(T3D_EDITOR)` 保护；不引入 TinyEditor、ImGui 或具体 MetaFS 插件依赖。

```cpp
TResult reloadResource(const UUID &uuid);
```

统一调用 `ResourceManager::reloadResource(uuid)`，由现有具体管理器实例承接。ED-11 先用 `getResource(uuid)` 与 `getState()` 筛选，Core 在主线程帧末再次检查，持有缓存强引用直至结束。UUID 无效、未命中、状态不符、类型不支持、克隆无独立来源、档案不匹配或设备不可用均不得强制加载。返回 `T3D_OK` 表示受影响的可见版本和绑定已提交；失败返回相应 `TResult` 并保留旧版，不能用“已排队”代替成功。

- **文件层**：ED-09 文件事务覆盖资产与 `.meta`、映射和路径变化，在删除旧 meta 前截获内部操作。ED-11 合并监控、焦点恢复、手动刷新和 ED-19 导入通知；按工程代次、档案、UUID 和最终指纹消重。区分移动、删除、替换、身份冲突。纯移动只更新来源及 LUT，删除保留活引用并标缺失，身份冲突交 ED-10；不将这些事件冒充内容重载。
- **调度层**：ED-17 `EditorTaskManager` 管控任务、版本与取消。源 `.shader` 先编译并验证目标 `.tshader` 及其 Shader UUID；稳定读取、编译可放后台，不在文件线程进入 Core 管理器。工程切换/卸载使旧代次结果失效，Play/插件更换/隔离编辑期间合并延后。ED-10 `EditorDocumentManager` 判定本地 dirty 或版本冲突，未经决策不替换。
- **Core 层**：保存可校验的来源（挂载代次、档案身份、规范路径、UUID、类型）和版本，按 `T3D_ASSET_MGR.getArchive()` 对应搜索链核对真实来源。对从不同档案加载且不能确定原始来源的对象拒绝重载，避免错误命中同名 builtin。管理器内部负责候选构建、依赖校验、绑定切换、回退和旧版本退役。

## 3. 一次提交的边界

1. **冻结版本并求依赖**。记录直接依赖及反向使用者；若缺反向索引，先枚举已加载对象和已注册使用者，无法证明引用覆盖时禁用该类型。按输入先于消费者排序：Shader/Texture → Material → 材质实例、参数布局与管线；Mesh → 子网格、顶点/索引绑定；两条链合流到 Geometry、Renderable、Skybox、预览等实际使用者。按真实边扩展，不能假设每个 Mesh 都独立于材质。检测环、缺失依赖和不支持的布局，报告依赖路径。
2. **构建隔离候选**。直接从已验证的档案读新字节，经具体管理器反序列化和资源准备逻辑构建私有候选，不走缓存命中的普通 `load`，不向活动表重复注册。验证 UUID、类型、格式、引用、Shader 参数、贴图维度、子网格标识和 GPU 创建结果；加载回调可能登记依赖或创建 GPU 对象，须隔离这些副作用，不能只看 `kLoaded`。仅因通知而未加载的资产不进入内存；新增的必要依赖按正常加载规则暂存并纳入回滚。
3. **准备所有受影响绑定**。同次变更相互依赖的根合并到一个内部提交单元，单 UUID 入口可从当前批次取得同组待变版本，完成后其余同组通知消重。按拓扑构建，读取同组新候选而非旧缓存。保留实例覆盖参数；字段消失、类型不兼容、子网格无法解析或任一必需绑定无法重建时整组拒绝。独立组可继续。
4. **安全点发布**。`Agent::endFrame` 在 `waitRHIBatch()` 和延迟销毁之后调用 `runFrameEndTasks()`；由主线程 `T3D_AGENT.postFrameEndTask` 进入，复核工程、设备、来源、资源代次与最新指纹。优先保持对外 `Resource` 对象地址、UUID、文件名和强引用稳定，在独占窗口交换已验证的内部数据及依赖绑定；同步失效旧子对象指针、材质派生状态、描述符和绘制缓存。禁止直接覆盖整个对象或对活对象先 `onUnload`。不能提供稳定外壳或完整重绑的类型不开放热更。
5. **GPU 退役**。RHI 线程完成一批 CPU 命令不等于 GPU 空闲。已排队/录制命令需持有其使用版本；先确保所需上传与资源屏障就绪，再允许下一批读取新版。旧 GPU 句柄、缓冲、描述符、管线及其依赖保留至最后使用它们的提交完成，按后端 fence/延迟释放机制回收；无可靠完成信号时使用后端确证的空闲点，否则拒绝发布。不得按固定帧数猜测，也不能在监控线程等待 GPU。
6. **失败与通知**。提交前失败销毁候选及暂存依赖；切换中失败按逆序复原数据、绑定、版本和索引，候选也遵守 GPU 退役规则。旧资源仍为 `kLoaded`，旧引用可绘制，不清文档 dirty。成功后才按组发一次版本变化通知供 Scene/Game、Inspector 和缩略图刷新。错误记录 UUID、路径、版本、阶段、依赖和错误码；半写有限重试，其余等版本变化或手动重试，避免逐帧刷屏。

## 4. 实施顺序与验收

先修缓存移除/别名一致性并加入档案来源校验，再打通单 Texture 的稳定外壳、失败回滚和 GPU 退役，最后开放 Shader、Material、Mesh 联动。各后端按验证结果启用；Editor 与 Runtime 两种宏配置都需构建。

### 4.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本联调验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `CoreResourceHotReloadTests`（置于 `source/Tests/CoreResourceHotReload/`，链接 `T3DCoreEditor` 与 `T3D_EDITOR`），覆盖缓存移除/反向键一致性、档案来源校验、Texture/Shader/Material/Mesh 拓扑依赖构建、损坏/缺子网格/绑定失败回滚及旧代次拦截；同时构建运行双变体生命周期单测确认 Runtime 构建无符号泄漏：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests CoreEditorObjectLifecycleTests CoreResourceHotReloadTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreResourceHotReloadTests.exe
     ```
2. **`D:\private\TestProj` 副本实机热重载联调**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify`，启动编辑器后在外部替换绑定在 `SimpleScene.tscene` 物体上的 `.ttex`/`.tmat`/`.tshader`/`.tmesh`（含截断坏文件再修复），在 Scene + Game 双视口验证原地刷新与失败保旧：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```

### 4.2 验收场景清单

- 连续保存、临时文件覆盖、ED-09 移动、回滚及导入回声：只处理最终有效版本；未加载资源不新增缓存；旧工程迟到回调无效。
- 保留加载前取得的 `ResourcePtr`、材质实例和两个视口，反复替换后验证地址/UUID、路径索引、可见结果、实例覆盖与引用计数；移动后旧路径不命中，卸载后无反向悬项。
- 注入截断文件、错误 UUID、编译失败、依赖环、子网格缺失、GPU 创建和绑定提交失败：整组继续绘制旧版，修复后可重试，独立资源不受阻。
- RHI 单/多线程、GPU 多帧在途、设备丢失及关闭工程时验证未提前释放、无重复回收、无旧代次发布；提交日志可区分 CPU 帧末、GPU 完成和资源回收。
