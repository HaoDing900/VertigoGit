# 2026-11-26 打包版回归修复

## 本轮修改

- Sequence 字幕：运行日志明确提示 `/Game/Widget/Subtitles/WBP_SequenceSubtitles` 不在包内。将字幕目录列入 AlwaysCook，并把控件加入 `Tools/Test-DemoCook.ps1`；关键运行时资源检查由 12 项增至 13 项。
- Sewer 入口自动档：旧日志在 20:58:40 进入关卡，20:59:45 才写槽 10；另一次停在旧图存档。成品探针进一步发现 Sewer 在安全入口就设置了 InCombat，阻止普通自动档。入口初始化现在在 `L3_SaPosition_Entrance` 完成后调用 `SaveMapEntryNow`，在 Loading 遮罩内、玩家开始操作前保存安全入口。只有这条入口路径、L3Sewer stage、且 SewerEncounter 确认 Boss 战尚未请求/启动/完成时，才放行全关卡战斗展示标记；读档/重试、对话、已播放的过场和剧情锁仍禁止保存，不覆盖手动档或槽 11。
- Loading 文字：正文的 AutoWrapText 改用当前 Canvas 设计宽度（1214.87）明确换行，保留已有布局、字号和新闻内容。先应用文本，再创建显示树；在游戏线程准备当前语言字体测量缓存和布局，再交给 MoviePlayer。
- Sa 过场头部：相机头部跟随现在尊重 ABP `IsCutscene`、玩家过场输入锁，以及正在播放/暂停且带 Camera Cut 的 Sequence。进入过场立即清除已有鼠标偏移，退出后恢复平滑跟随，不修改 ABP 的原始状态值。
- 成品截图发现红色 Lighting/Nanite 地图诊断覆盖在游戏上。仅打包版在 GameInstance 初始化时设置 `GEngine->bSuppressMapWarnings=true`，不影响编辑器，也不关闭文件日志。UE 5.3 的地图警告绘制会经过 `AddDrawCanvasPass`，与报告中的 `ScreenPass.h:678` 断言相符；此为针对该诊断绘制路径的防护，不声称所有渲染崩溃均已解决。

## 用户同时修改的内容

本轮定向编译包含 Sewer/黑市 BPLM、Loading Widget、警局对话、黑市主调查对话、黑市入口独白和诊所对话，7 个蓝图全部编译成功（0 编译错误、0 编译警告）。Loading 新闻数据和最新 en/en-US/zh-Hans 本地化资源随当前工作区一起重新烘焙/封包。

构建输入清单在 `Saved/QA/PackagedPlaytest-Inputs-Before.csv`；构建后再次比较输入元数据，检查是否漏掉构建期间的新修改。没有回滚或提交工作区。

## 最近崩溃报告审阅

时间为本机 America/Chicago 时间。以下报告来自旧的 `Vertigo_2026-11-26_Updated` 包及工程 Saved/Crashes；不能把所有报告都当作致命崩溃。

| 时间 | 类型 | 结论 |
|---|---|---|
| 20:47:41 | Ensure | `FabGirl2_a` Skeleton 缺少 `Fab2Girl_a` Mesh 需要的 `pussin` 骨骼；该次报告之后游戏继续运行。 |
| 20:50:41 | Assert，致命 | 切入 `SaApartment`、destination ready 后出现 `ScreenPass.h:678 Output.IsValid()`；属于渲染输出目标断言。 |
| 20:55:43 | Assert，致命 | 从存档进入 `Sa_AptDownAlley`、destination ready 后出现相同断言。现有符号将首帧指向 `FDeferredShadingSceneRenderer::Render`；无法仅凭这些报告确认具体资源或局部变量。 |
| 21:15:05 | Ensure | 渲染线程任务标签检查 `oldValue(1) newValue(0)`；报告提示检查 `FTaskTagScope(EParallelRenderingThread)`。尚未证明它与文字布局抖动是同一根因。 |
| 21:19:15 | Ensure | `SKM_Fish_Skeleton` 缺少 `SKM_RedDotFish` Mesh 需要的 `SKM_RedDotFish` 骨骼。此会话后来于 21:21:10 正常退出。 |
| 21:24:43 | Stall | 编辑器打开 `/Game/Narrative/Dialogues/Levels/L5Clinic/L5Clinic_Still` 时记录卡顿，堆栈涉及 Narrative Dialogue Editor / 蓝图加载；报告没有 minidump。不是打包游戏的同一个致命断言。 |

本轮不修改第三方人物/鱼的骨架，也不修改 UE 引擎渲染器。上述渲染断言与 Ensure 尚未确认为已修复；启动通过或少量切图通过不能代替复现验收。

## 验证记录

- `VTGCameraLook -VerifyOnly -Test`：通过，包括真实 Sa 头骨姿态、过场首帧清零、过场内移动鼠标无影响、退出后恢复。
- `VTGLoadingScreen -VerifyRandomContent`：通过，包括首次绘制前明确换行宽度、轮换间隔和淡出停止更新。新闻标题是可选的，保留当前用户资产，不强制恢复旧标题。
- `VTGAlleyRepair -SaveGateOnly`：通过，入口策略仍拒绝战斗、播放中的 Sequence 和剧情保存锁。
- `VTGAlleyRepair -StoryAutoSave`：通过，两个自动档通道、去重和编辑器默认不自动保存行为保留。
- `VTGAlleyRepair -PackagedPlaytestFixes -VerifyOnly`：通过，检查当前保存的蓝图接线与文字布局。
- 新包需额外检查 15 张地图及 13 项运行时资源、实际字幕控件显示、Sewer 首个目标帧的入口自动档，以及容器内外开发文件清理；记录留在 `Saved/QA`，不放进游戏目录。

旧的完整 TerminalSave 回归在未 BeginPlay 的测试场景中卡在终端输入就绪断言；本轮针对存档策略使用独立 SaveGateOnly 检查，不声称完整终端回归已通过。

## 最终成品验收

- 输出：`Saved/ReleaseCandidates/Vertigo_2026-11-26_PlaytestFixes/Windows`，Windows Development，458 个文件，约 7.44 GiB。
- 最终 BuildCookRun 成功；构建后及运行检查后比较 66,710 项输入，没有新变化。打包游戏 EXE 与最新编译产物 SHA256 一致。
- 实际成品的 Sewer 测试通过：在 Loading 遮罩尚未移除的第一个目标检查帧，槽 10 已存在，地点/stage 与安全入口位置正确。
- 成品 en-US 和 zh-Hans 环境均加载了 cooked 字幕控件；截图确认英文及中文字形可见，红色地图诊断已消失。
- 曾报告断言的 SaApartment、Sa_AptDownAlley 地图各完成一次独立启动、渲染和正常退出。这不是原存档切图步骤的完整复现，不据此宣称渲染问题全部解决。
- 成品 PAK、IoStore 和外部目录检查均未发现开发日志、Markdown、调试符号或 Codex/Claude/脚本目录；游戏目录没有预置测试存档。所有运行检查都使用工程 Saved/QA 下的隔离 UserDir。
- 从最终 PAK 提取的 en、en-US、zh-Hans 资源与当前工作区逐个比较 SHA256，全部一致。
- 运行检查使用 `-nosound`，未验收音效；现有 Waveform 编辑器变换类加载报错仍记录在运行日志中。尚未重新完整通关，也未逐帧验收所有 Loading 转场或重跑整个 L4 Alley。
- 最终报告：`Saved/QA/PackagedPlaytest-DeliveryReport.txt`；运行检查及截图索引：`Saved/QA/PackagedPlaytest-DeliveryChecks.csv`。
