# 主菜单、首次启动和子页面编辑

## 当前流程

- 没有可读取、目标地图有效的存档时，隐藏并折叠“继续游戏”。有存档时，它位于“新游戏”上方；点击后继续使用既有存档选择页面。
- 首次启动：选择语言 → 用户协议 → 主菜单。未同意之前，新游戏与继续游戏均不能执行。协议页“返回”回到语言页，不会绕过协议。
- 已有存档再点“新游戏”：显示叠在主菜单上方的确认页。返回/Esc/B 取消，确认才开始。
- 新游戏先调用 Save Coordinator 的 BeginNewGame 清理本轮内存进度，再经过既有 loading screen 进入 L2Bar，Stage_Bar_Intro。不会主动删除手动存档；新流程后续自动保存会替换自动存档。
- 同意版本保存于本机 GameUserSettings.ini：`[Vertigo.FirstRun] AcceptedAgreementVersion`，与剧情存档分开。

## 在编辑器里改哪里

`/Game/Widget/MainMenu/`

| 资产 | 用途 |
|---|---|
| WBP_ChooseLanguage | 第一次启动选择语言，使用现有 Localization Subsystem 即时切换和持久化 |
| WBP_UserAgreement | 可滚动的协议正文；当前只有中英文占位内容 |
| WBP_NewGameConfirm | 已有存档时的新游戏确认 |

三个资产共用 C++ 父类 VTGMenuSubPage，**控件树保存在资产里，运行时不会重建覆盖 Designer 布局**。

- Designer：修改 PageFrame 背景图、文字 Font/Size、按钮样式、位置、尺寸和 BodyScroll 的大小。默认 940×800，ScaleToFit / DownOnly；字体与暂停子页一致：Noto Sans SC，标题 34（Choose Language 标题 32），正文 18，按钮 20。
- Designer：选中 PageTitle / PageBody / AcceptLabel / CancelLabel，在 Text 下编辑 Origin 与“多语言译文”，点击“保存并应用译文”。Class Defaults → Page 只保留 Show Cancel、Language Selection 等行为设置。
- 协议正文现在直接编辑 **Designer → PageBody → Text**，支持长文和换行，译文进入统一手工翻译表。旧 Title/Body/Accept English/Chinese 属性仅留作兼容迁移，已从编辑器隐藏，不再是显示来源。
- 保留这些控件名：PageTitle、PageBody、BodyScroll、PageLanguage、PageAccept、PageCancel、AcceptLabel、CancelLabel。事件和显示状态靠名字绑定；运行时不覆盖 Designer 文案。
- 首次语言页不显示取消按钮。协议需明确点击“我同意”，不要求滚动到底；滚动条已支持长文。

`WBP_MainMenu` → Class Defaults → Main Menu：

- Pages：可替换三个页面的 Widget Class。
- First Run → Preview First Run：反复预览首次启动流程，**不写入同意记录**。默认关闭。
- First Run → Agreement Version：正式协议更新需要重新同意时，递增此值。当前为 1。
- New Game → New Game Map / Stage：当前 L2Bar / Stage_Bar_Intro。

## 信息页如何复用

保留现有 WBP_InfoInGame / DT_InfoPages：它负责游戏中的教学、按键提示和暂停/恢复。

菜单的协议、确认与其他长文信息共用 VTGMenuSubPage，页面自身不改变暂停、不跳关；拥有它的菜单通过 OnAccepted / OnCancelled 决定下一步。
以后添加普通长文页，可以复制 WBP_UserAgreement（或创建它的子蓝图）修改内容，用 Create Widget / Add To Viewport 显示，并绑定回调；关闭和输入归还由调用者处理。特殊协议的版本记录仍由 MainMenu 管理。

没有将 Tutorial 与协议的流程强行合并：共用相同视觉规范，分别保留“关闭教学”和“明确同意协议”的行为。

## 验证与维护

工具：

```
-run=VTGMainMenuFlow -Apply
-run=VTGMainMenuFlow -RuntimeTest -AllowCommandletRendering -PreviewDir=<绝对目录>
```

Apply 只在页面资产缺失时创建并填默认文案；现有正文不会重置。工具会规范语言字段/滚动阴影样式，因此自己改过这些样式后不必重跑 Apply。

已通过 Development Editor 构建、蓝图编译、独立进程重新加载、按钮顺序与新游戏旧蓝图接线断开检查、无存档折叠、首次流程阻止直接新游戏、真实页面中英文填字和语言切换、语言→协议→返回→再次同意的按钮回调、隔离 QA ini 的同意版本写入。中英文实际 UMG 预览位于 Saved/QA/MainMenuFlow/Preview。

验证不删除或写入玩家存档；QA 设置单独写入 Saved/QA/MainMenuFlow/GameUserSettings.ini。完整 PIE 中的场景跳转、序列演出和手柄交互还需实际游玩验收。

原 WBP_MainMenu 备份：Scripts/MainMenuFlow/Backup/WBP_MainMenu.uasset。

## 2026-11-24 字号与起身 Sequence 修正

- Choose Language 下拉选项通过 OnGenerateWidgetEvent 明确生成白色文字，包含展开列表和当前选项，字体沿用 Designer 的 PageLanguage.Font。
- 主菜单三个子页的正文、按钮、语言选项各减 2；Choose Language 标题 36→32，其他标题 36→34；MAIN MENU 面包屑仍为 16。暂停的语言设置、退出确认子页所有字号减 2（包括动态语言选项），暂停主页面按钮不变。
- 新游戏确认完成（无存档则直接点击新游戏）后移除弹窗并隐藏菜单，停止原 MainMenu Sequence，播放 LS_MainMenu_SaSitToStand。OnFinished 事件后才进入既有 Loading，再进入 L2Bar / Stage_Bar_Intro。不再直接跳过 Sequence，也没有靠固定秒数猜播放长度。
- WBP_MainMenu → Class Defaults → Main Menu / New Game / New Game Sequence 可更换起身资产。重复点击有保护，只播放/加载一次；页面销毁会解绑并停止播放器。
- 字号迁移工具：`-run=VTGMainMenuFlow -Polish -Apply`；不带 Apply 只回读验证。迁移记录在资产元数据中，重复执行不会继续减字号，也不覆盖已有正文、位置或图片。
- 本次页面备份：Scripts/MainMenuPolish/Backup；预览：Saved/QA/MainMenuPolish/Preview。
- 验证：Development Editor 编译；独立进程读回字体；真实下拉行生成白字；暂停子页字体；两个新游戏入口使用真实 Sequence Player 的完成事件后才各触发一次 travel。QA 的 travel 通过专用测试子类计数，未真的切换地图、未改玩家存档。完整主菜单场景下的角色绑定和镜头观感仍需 PIE 实玩验收。

## 可编辑菜单与统一多语言入口（当前版本）

当前资产位置：

| 资产 | 位置 | 入口 |
|---|---|---|
| WBP_MainMenu | /Game/Widget/MainMenu/MainMenu | Designer 中选按钮里的文字 |
| WBP_PauseMenu | /Game/Widget | Designer 中选标题或按钮文字 |
| WBP_ChooseLanguage | /Game/Widget/MainMenu | PageTitle、PageBody、AcceptLabel |
| WBP_UserAgreement | /Game/Widget/MainMenu | PageTitle、PageBody、AcceptLabel、CancelLabel |
| WBP_NewGameConfirm | /Game/Widget/MainMenu | PageTitle、PageBody、AcceptLabel、CancelLabel |
| WBP_PauseLanguage | /Game/Widget/PauseMenu | LanguageHeading、DisplayLanguageLabel、LanguageHelp、LanguageBackLabel |
| WBP_PauseExitConfirm | /Game/Widget/PauseMenu | ExitHeading、ExitQuestion、ExitToMainMenuLabel、ExitToDesktopLabel、ExitWarning、ExitBackLabel |

统一操作：打开蓝图 → Designer → 选择文字控件 → Details / Text → Origin 编写原文 → 展开“多语言译文”填写 English / 简体中文 → **保存蓝图并点击“保存并应用译文”**。运行时保留这些 FText 的身份，由本地化资源切换显示，不再用固定中英文覆盖。

- 语言选项的名称在对应页面 Class Defaults → Language Names 中编辑；Map 的 key 是语言代码，不能翻译或随意修改 key，只改 FText 值。暂停语言页的切换失败提示在 Class Defaults → Language / Text → Change Language Error。
- 暂停主页面的 Pause Settings / Language Page Class 与 Exit Page Class 已指向新增的两个可编辑子页。可以替换为它们的子蓝图；按钮绑定名需保留。
- 暂停子页的背景、字号、布局现在也可直接在 Designer 修改。语言选项行使用 LanguageSelection 的 Font，仍为白字。
- Designer 的文字与排版编辑不会被重建；首次协议门槛、确认按钮、起身 Sequence 完成后才 Loading 的行为保留。
- 多语言入口按父类识别，不依赖菜单路径；这次移动的旧翻译 context 已迁移，保留原译文与复核状态。现存 C++ 加载路径与维护工具已同步更新。
- 译文文件：Localization/ManualTranslations.json；编译结果：Content/Localization/Vertigo。
- 迁移工具：`-run=VTGEditableMenus -Apply`；不带 Apply 仅验证。已完成迁移的页面不会被再次填回默认正文。备份：Saved/Backups/EditableMenus。


本轮验证通过：Development Editor 构建；独立进程重载七个菜单资产；Vertigo.Localization.LoadingPauseInline（含真实 Designer Text、语言名称 Map 和错误提示的就地译文保存/编译）；实际暂停子页与主菜单中英切换；Designer 文案不被运行时覆盖；两条新游戏入口各播放一次起身 Sequence 并在完成后才请求加载。双语预览位于 Saved/QA/EditableMenus/Preview。未执行完整场景的 PIE 游玩验收。

## 共用设置页（2026-11-24）

主菜单的 `Button_1` 与暂停菜单的 `B_Language` 保留控件名，显示文字均为可本地化的 Settings / 设置。两个入口的 Settings Page Class 指向同一个 `/Game/Widget/Settings/WBP_Settings`；主要文字直接在该资产 Designer 的 Text 下编辑 Origin 和多语言译文。

设置页包含语言入口、Screen / 显示入口、鼠标灵敏度、总音量和返回。语言按钮复用 `/Game/Widget/MainMenu/WBP_ChooseLanguage`，在设置上下文中显示 Settings 的面包屑；返回先回到设置页，再回到主菜单或暂停菜单。首次启动的选语言、协议流程保持原入口。原 `WBP_PauseLanguage` 保留供兼容，新的设置流程不会另外创建它。

鼠标灵敏度为 0.25～3 倍，1 倍保留现有手感，修改立即生效并自动保存到本机 GameUserSettings.ini 的 `[/Script/Vertigo.VTGMouseSettings] Sensitivity`。倍率附加在第三人称、射击与无人机的 Mouse2D 视角映射上，保留原轴比例，不修改手柄与指针速度，也不写入剧情存档。以后扩展控制设置时可以移动这一控件并继续复用同一偏好和输入修饰器。

邮件 `WB_TabWidget_Mail` 的 `TextBlock`（Incoming New message from）和 `NoMessage` 已接入 Designer Text 的折叠多语言区，保留原文本键；已填写中英文并编译资源。

维护工具：`-run=VTGSharedSettings -Apply`，修改前备份到 `Saved/Backups/SharedSettings/<本次编号>`；日常编辑不用重跑 Apply。`-run=VTGSharedSettings -Verify` 使用隔离的 QA 用户设置检查两个入口、语言页返回、灵敏度计算与保存、再次打开及邮件中文；加 `-AllowCommandletRendering -Output=<目录>` 可生成中英文与小尺寸设置页预览。预览存于 `Saved/QA/SharedSettings`。完整场景中的实际鼠标手感和手柄导航仍需 PIE 游玩验收。

设置页新增显示模式：Fullscreen / 全屏、Windowed / 窗口化、Borderless Windowed / 无边框窗口。选择后通过 UGameUserSettings 应用窗口模式并保存，不修改画质设置。`Config/DefaultGameUserSettings.ini` 为首次运行设置全屏及桌面分辨率，已有玩家保存的模式优先；以后选择窗口化后不会被默认全屏强制覆盖。

PIE 忽略显示模式：下拉框在 PIE 中禁用，回调也检查 PIE world，禁止切换和写入窗口偏好。独立运行及打包游戏才应用此项。编辑器本身的窗口模式不受影响。

显示模式行与灵敏度行经过重新排布，设置页仍保留同一个框架和返回按钮。显示模式标签在 Designer Text 下编辑，三个选项名称在 Class Defaults → Settings / Text → Display Mode Names 中编辑译文；Map key 是内部标识，不翻译。新增显示模式的资产升级命令为 `-run=VTGSharedSettings -DisplayModeLayout -Apply`，只修改设置页及翻译资源，备份到 `Saved/Backups/DisplayModeSettings`。独立窗口诊断为 `VTG.Settings.VerifyWindowModes`（仅编辑器构建、需显式执行），用隔离的 `-UserDir` 启动独立游戏后检查默认全屏、三种模式的实际窗口状态及持久化，然后退出。

本次验证：Development Editor 构建通过；SharedSettings 验证正常退出，覆盖 PIE world 的模式切换回调不生效；独立游戏使用隔离用户目录，实际窗口模式依次为 Fullscreen(0) → Windowed(2) → WindowedFullscreen(1) → Fullscreen(0)，重新加载偏好后仍为全屏。日志为 `Saved/Logs/WindowModesStandalone.log`。中英文页面及 1280×720、1024×576 预览已检查，位于 `Saved/QA/DisplayModeSettings`。

## 显示子页（2026-11-26）

Settings 一级页使用 Screen / 显示按钮，显示模式和画质统一放在 WBP_Settings 的 ScreenContent 子页面中。返回按钮、Esc 或手柄 B 先关闭展开的下拉菜单，再返回设置一级页，最后才退出设置。主菜单和暂停菜单使用同一套逻辑。

画质提供 Low / Mid / High / Epic / Cinematic（低 / 中 / 高 / 史诗 / 电影级），对应 UE 整体画质级别 0～4。首次启动默认 High，由 Config/DefaultGameUserSettings.ini 的 ScalabilityGroups 定义；已有的玩家偏好保持有效。修改后立即应用并保存。外部配置混用了不同档位时显示 Custom / 自定义，直到玩家选择预设。显示模式继续提供全屏、窗口化、无边框窗口，PIE 内禁止改变编辑器窗口模式。

文案仍可在 Designer 编辑；选项译名位于 Class Defaults → Settings / Text → Quality Names。ScreenContent 默认折叠，编辑其子控件时可临时设为可见，保存前恢复折叠。资产升级命令为 -run=VTGSharedSettings -ScreenLayout -Apply，备份位于 Saved/Backups/ScreenSettings。回归命令为 -run=VTGSharedSettings -Verify -AllowCommandletRendering -RenderOffscreen -Output=<目录>，覆盖默认 High、两个设置入口、子页返回、画质预设应用与保存以及中英文截图。