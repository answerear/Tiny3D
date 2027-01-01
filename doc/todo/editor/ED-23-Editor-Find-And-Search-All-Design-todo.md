# ED-23 设计与实现计划：Find、Search All 与命令搜索

> 依赖：[ED-01 统一命令](ED-01-Editor-Shortcut-System-Design-todo.md)、ED-09 面板定位、ED-22 阶段 A 选集、ED-10 文档身份及 ED-17 任务。以下为拟实现方案。

## 1. 两个入口的语义

`source/Editor/TinyEditor/UIMainWindow.cpp:400-402,1007-1008` 已定义并绘制 `ID_MENU_ITEM_FIND` 与 `ID_MENU_ITEM_SEARCH_ALL`，当前均禁用。按 ED-01 方式 A 保留控件 ID，分别关联 `ID_CMD_EDIT_FIND`、`ID_CMD_EDIT_SEARCH_ALL`。ED-03 删除的是空的 `Window → Search` 子菜单，不删除这两个命令。

- **Edit → Find（Ctrl+F）**：聚焦 Hierarchy、Project 或 Console 时，显示对应面板已有过滤框，保留原查询并全选文本；Scene 视口转到当前文档 Hierarchy。无对应过滤框时打开 Search All。主菜单点击用展开菜单之前的面板，不能按绘制顺序猜。局部搜索仍由 ED-09、ED-07 实现，新增 `focusSearch()` 适配，不复制过滤模型。文本编辑、游戏输入等按 ED-01 键盘规则处理。
- **Edit → Search All…（默认不绑键）**：打开单个可搜索弹窗，重复调用只聚焦，不叠窗。没有工程也允许搜索应用级命令。使用 `>` 限定命令、`o:` 场景对象、`c:` 组件、`a:` 资产；无前缀合并各类。空查询显示分类说明和可用命令，不发起全工程文件读取。
- 明确非目标：不执行脚本或操作系统命令，不全文扫描资产内容，不替代 ED-24 的引用与依赖分析。不在本模块维护另一份命令表、键盘轮询或启用逻辑。

## 2. 数据来源与失效

新增 `source/Editor/TinyEditor/Search/UISearchAllWindow.{h,cpp}`、`EditorSearchModel.{h,cpp}`。由 `UIMainWindow` 持有面板和模型。窗口显示期间保存 `originWindowID`、工程代次、文档实例代次、选择快照版本及本次请求序号；关闭即失效。结果是按种类区分的值记录：

1. **命令**：只读 `IM_SHORTCUT_MGR.getAllCommands()`，不扫描菜单池。主线程复制强类型 `ImCommandID`、上下文窗口 ID、稳定 `commandKey`、分类、显示名与 `getDisplayShortcut` 的值，动态项另保留来源代次。不缓存命令指针、委托或 `canExecute` 结果。仅列全局或来源面板适用项；同一行为按 `commandKey` 去重，优先精确面板项。排除 `ID_CMD_EDIT_SEARCH_ALL` 自身；无菜单或无键位的已注册命令仍可搜索。改键、语言切换、动态菜单重建后重新取值。
2. **场景和组件**：主线程按 ED-10 当前编辑场景或隔离 Prefab 建立只读快照，包含文档 ID、对象 UUID、层级路径，组件另含组件 UUID 和类型名；不索引编辑器辅助节点和挂起的主场景。重名对象显示路径，同类组件按实例区分。切换、Undo、重命名、插件替换后使受影响快照失效。
3. **工程资产**：从 ED-09 最近一次成功发布的资产树复制资产 UUID、类型、文件名和 Assets 相对路径；不索引 `.meta`、恢复目录、暂存产物或未完成的导入。重命名、重导、刷新后按资产树版本更新。无工程返回空结果。

主线程只负责获取快照与执行定位。大列表按帧分片构建，版本变化放弃旧片段；后台经 ED-17 过滤不可变字符串与键，不接触 ImGui、RTTR、`AssetNode*`、场景对象或注册表。连续输入合并未开始的请求，结果只在窗口仍打开、来源代次、数据版本和请求序号均匹配时应用；取消不必等待后台返回。

## 3. 匹配、导航与派发

- 以 UTF-8 保留原文，首版对 ASCII 忽略大小写，中文按原文子串匹配；空白分词，所有词均需命中。排序为名称全等、名称前缀、名称子串、路径或类型命中；同分按分类、完整路径和稳定键排序。首屏限制 100 条并显示总数，支持继续加载。
- 输入不改选择。上下键移动，Enter 激活当前结果，Esc 取消并恢复来源焦点；弹窗打开时屏蔽底层快捷键，确认键不能在同帧触发第二条命令。禁用项置灰，显示可获得的原因。
- **命令结果**：复核 `(commandID, contextWindowID)` 对应的 `commandKey`、来源代次和选集未变，再调用 `canExecute(commandID, contextWindowID)`；确认后关闭本搜索弹窗，在主线程复核并调用一次 `execute`，全局项传 0。禁止直接执行 `cmd.execute`、模拟按键、调用菜单控件或绕过业务确认。执行被拒绝时告知状态已变；任务受理和任务成功分开显示。
- **对象结果**：以 UUID 重新解析并用 ED-22 `selectSingle` 选中，ED-09 展开祖先并滚动到可见位置；遇到旧过滤条件先提示临时解除。组件结果还要聚焦 Inspector 的对应实例；锁定时提示解锁，不能静默覆盖锁。视角聚焦另走 ED-12，不自动移动相机。
- **资产结果**：按 UUID 找到最新路径，Project 展开所在目录并选中；默认只定位，不直接打开场景或导入。显式 Open 复用 ED-09 命令和 ED-10 守卫。结果失效提示刷新，不按旧名称选择同名项。

## 4. 接线与验收

先接入 `UIMainWindow`、面板 `focusSearch()`、多语言条目和命令结果；再接对象、组件、资产快照及异步过滤，按工程现有规则重新生成构建文件。关闭工程或面板先撤订阅和任务，再释放模型。

### 4.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorSearchTests`（置于 `source/Tests/EditorSearch/`），覆盖前缀路由（`>` / `o:` / `c:` / `a:`）、ASCII 大小写与中文分词排序、命令按 `commandKey` 去重与禁用项可见性、过期请求序号/代次反序丢弃（第 2、4 项）；同步回归 `EditorShortcutTests` 与 `EditorUndoRedoTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorSearchTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\EditorSearchTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 直接打开 `D:\private\TestProj`（以及无工程启动态测试第 2 项），逐项验证 Hierarchy / Project / Console 间 `Ctrl+F` 独立查询、Search All 定位重名对象/组件/中文资产及 Enter 触发删除仍走原确认与 Undo（测毕不保存或还原）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 4.2 验收场景清单

1. Hierarchy 与 Project 各保留一份不同查询，切换后按 Ctrl+F 不改另一面板；Esc 不改变原选集。
2. 无工程时能搜到未绑键的 About；解绑 Save 后仍可搜索，Play 期间受限操作保持禁用。搜索打开后卸载插件、切换文档或改变选集，旧结果不能作用于新目标。
3. 同名对象、同类组件、重命名的中文资产均按身份定位；进入 Prefab 后不出现主场景对象。
4. 大工程连续输入、关闭重开窗口并反序返回结果，只有最后有效请求更新 UI；检索期间没有后台访问引擎对象。按 Enter 触发删除仍需走原确认与事务，不能执行两次。
