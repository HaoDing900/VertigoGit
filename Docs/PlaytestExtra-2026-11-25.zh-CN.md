# Playtest 后续第七至十一项

## 存档文字

两个自动存档行固定使用标题 13pt bold、正文 15pt，不再各自通过 ScaleBox 按长短缩放；继续保持 96 高度、居中、换行和行内裁剪。手动行保留原先适配方式。

## Quest State 精确定位

`VTG Ensure Quest State` 的 State ID 下拉来自所选 Quest 的真实 State；纯数字 `2` 可解析为 `QuestState_2`。无效 ID 明确报错并列出有效值，不会悄悄开到其他状态。事件卡片显示将激活的目标描述，避免把 Branch 编号误认为 State ID。

新增 `Force Requested State`：开启后，即使旧档已到过目标状态，也明确进入所填 ID；已经结束的 Quest 从该 State 重启。警局 NPC_146 已开启并指定 State 2。关闭时保留后续/已完成进度，适合诊所 NPC_232 这类可重复提醒。State 激活后若任务或事件立即推进，会额外记录警告，区别于 ID 选择错误。

Quest 编译器现在先按可见图重新构建 State→Branches 和 Branch→DestinationState，再生成运行模板；Persistent Tasks 在普通连线之后同步。故意把警局 branch 的缓存目标改成 State 3 后，编译回归能按图修复为 State 2；运行回归也验证了已经到过 2、当前在 3 时，146 的明确请求能回到 2。

State 和 Branch 是独立编号。当前警局 `QuestState_2` 启动的出边是 `QuestBranch_3`，目标文字为“前往停车位置，并离开警局”。要启动某条 Branch 的任务，应进入其左侧来源 State；进入右侧 Destination State 会越过该任务。

## 动画脚步衰减

Corvos 示例两个 PlaySound notify 引用的是无衰减的立体声 Wave。对脚步资源目录中被动画直接引用、且没有自定义衰减的两个 Wave，接入 `/Game/SFX/SaFootstep/Settings/SA_CinematicFootsteps`。已有自定义衰减保持原设定。

共用设置：球形、Spatialize、Logarithmic，内半径 80 cm，向外衰减 1200 cm，约 12.8 m 外为零。可直接在该 Sound Attenuation 资产中调半径。距离计算回归验证了原点音量 1、50 m 处为 0；实际播放仍以游戏 Audio Listener 位置为准。

## 首次协议页

`WBP_UserAgreement` 替换占位协议，版本升为 2。使用语言页同一背景图与字体，单页滚动；主标题 28、分节标题 20、正文 17、确认说明 16、按钮 20。英文和 Origin 使用用户给定英文，中文使用用户给定中文，均保存在 Designer 的 FText 中并编译本地化。

底部确认说明与 ACCEPT/EXIT 固定显示。接受之前主菜单不可操作；接受记录在本地用户配置，退出不接受。原占位版本 1 的用户会重新看到新版本流程。首次与后续启动对照见 `FirstLaunchReference.zh-CN.md`。

参考页：https://chatgpt.com/space/page_f78992c1c6488191af12f522e78dd532

## 验证

- Editor Development 编译通过。
- `VTGAlleyRepair -PlaytestExtra -VerifyOnly`：资产、两个 Corvos notify、距离曲线、协议页面字段。
- `VTGAlleyRepair -QuestGraphCompileRegression`：故意损坏的目标缓存从 3 修回图上的 2。
- `VTGMailSequencePolish -CorvosRegression`：警局 1→2、已到过 2 后 3→2；诊所 356/232 保持 3，按钮通知后才到 6；原 Corvos 可见性分支仍通过。
- `VTGMainMenuFlow -RuntimeTest -FirstRunOnly`：中英实际页面、接受前禁止进入、退出不接受、接受版本持久化、再次启动跳过、版本升级重新引导。写入隔离 QA ini。
- `VTGAlleyRepair -TerminalSave -VerifyOnly`：存档 UI、保护槽、输入焦点与主菜单加载页通过；中英协议顶部/底部和长短地点混合的 AutoSave 截图已核对。

协议截图在 `Saved/QA/FirstRunFinal`；存档截图为 `Saved/QA/SaveLayout_Final.png`。未执行完整玩家路线通关或重新打包发行版本。
