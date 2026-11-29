# VERTIGO 首次启动流程参考

同一份本地用户配置、同一协议版本下，首次启动顺序为：**语言选择 → Demo 内部测试说明 → Disclaimer and User Agreement → 主菜单**。后续启动复用语言和接受记录，直接开放主菜单。

## 首次与后续启动

| 项目 | 首次或尚未接受协议 | 已接受当前版本后 |
| --- | --- | --- |
| 显示语言 | 先打开语言选择页，点击继续 | 自动使用上次选择，可在设置中修改 |
| Demo 内部测试说明 | 语言页之后；返回可重选语言，继续进入协议；说明开发进度、未完成项目及音乐来源 | 不再显示 |
| 声明与用户协议 | 内部测试说明之后；单页滚动，含内容提示、原创声明、版权与 AI 使用限制 | 不再显示 |
| 接受与退出 | 接受后记住协议版本并开放主菜单；退出不记为接受 | 直接进入主菜单 |
| 主菜单操作 | 接受之前不能开始新游戏或继续存档 | 正常可用；有有效存档才显示继续 |

## 容易混淆的情况

- 退出协议后再次启动，仍需完成上述流程。
- 协议版本升级或本地用户配置被清除，会重新显示语言与协议流程。当前协议版本为 2，替换原占位协议。
- 本次仅插入临时说明，未提高协议版本；已经接受版本 2 的玩家不会再次被打断。要测试完整流程，启用 `bPreviewFirstRun`；要让所有玩家重新经过流程，再提高 `AgreementVersion`。
- 新游戏前的确认取决于是否存在存档；起身 Sequence 属于开始新游戏的流程。这两项不是只在首次启动出现。
- 同意记录不在游戏存档槽中；读档不会代替接受协议。

## 维护位置

- 页面均在 `/Game/Widget/MainMenu/`：`WBP_ChooseLanguage`、`WBP_InternalTestNotice`、`WBP_UserAgreement`；正文、字号和布局保存在 Widget Designer 中。
- 入口：`UVTGMainMenu`；`AgreementVersion` 控制重新接受，`bPreviewFirstRun` 可预览首次流程且不写入接受记录。
- 开关位于 `/Game/Widget/MainMenu/MainMenu/WBP_MainMenu` 的 Class Defaults：`Show Internal Test Notice` 关闭后，语言页直接进入协议；`Internal Test Page Class` 指定临时说明页。正常发布前可关闭此开关。
- 本地配置：`GameUserSettings.ini` 中的 `[Vertigo.Localization] TextLanguage` 和 `[Vertigo.FirstRun] AcceptedAgreementVersion`。

## 修改文字与本地化

两页文字都可修改，运行时不会用硬编码正文覆盖 Designer。

| 页面 | Designer 中选择的 TextBlock |
| --- | --- |
| 内部测试说明 | `PageTitle` 标题、`PageBody` 正文、`Breadcrumb` 顶部标记、`AcceptLabel` 继续、`CancelLabel` 返回 |
| 协议 | `PageTitle` 标题；`AgreementSection0_0`、`AgreementSection1_0`、`AgreementSection2_0` 三个章节标题；`PageBody` 第一章正文、`AgreementSection1_1`、`AgreementSection2_1` 后两章正文；`AgreementAcknowledgement` 底部确认句；`AcceptLabel`、`CancelLabel` 按钮 |

1. 打开 Widget Blueprint 的 Designer，选择对应 TextBlock，在详情中修改 **Origin**。
2. 展开 **多语言译文（展开编辑）**，修改 English / 简体中文，点击 **保存并应用译文**，再保存 Widget。
3. 改过 Origin 后，重新核对两种译文并保存，避免译文因源文改变而失效。折叠译文区域只影响编辑器显示，不会关闭本地化。

新增说明页的 Origin 是中文，简体中文译文与 Origin 一致；英文已译为内部测试、手动存档系统调试、Credits page、Voice acting 和 Music sources。协议继续保留英文 Origin 与中文译文。若以后改动说明页 Origin，也请同时更新简体中文译文以保持一致。

临时说明只有“返回／继续”，不会写入接受记录；只有协议的“接受”才完成首次启动。关闭临时说明开关也不会跳过协议。
