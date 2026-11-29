# 2026-11-24 Playtest 排查

## 自动存档

开发运行默认 VTG.AutoSaveInDevRuns=0，地图、stage、StoryCheckpoint 都受它控制。编辑器菜单 Vertigo → Save System → Autosave in editor runs 可以开启；Standalone 需在自己的控制台设置 `VTG.AutoSaveInDevRuns 1`。槽 0 战前检查点不受此开关影响。

另修复 PostLoadMap 取消目标图 BeginPlay 刚排队存档的生命周期错误。PreLoadMap 已经负责取消旧世界的工作，PostLoadMap 不应再次取消新世界的故事存档。

## Terminal

读信入口增加 Mail_CurrentDialogue 有效性判断，覆盖玩家 ReadMailThroughHUD、ReadMailSafe、Mail 页隐藏父终端之前，以及 TAB 的 HasNewMail 分支。没有邮件时仍走普通终端菜单。BeginDialogue 返回失败时恢复镜头与输入，并保留未读邮件字段，避免把失败当成已读。

这些是从资产与代码确认的防护修复；BlackMarketEntrance 在 New Mail 提示之前按 TAB 的原始输入时序仍需在实际游玩窗口复测。

## 公寓 Leave

修复代理状态与组件缓存不一致的路径：代理蓝图延迟更改 CanInteract? / IsInteractionEnabled 后，Refresh 会检查实际字段并恢复，而非只看 bPromptEnabled。自动回归主动制造字段覆盖，再验证不离开范围就能恢复。

未移动关卡的 Box。现有触发范围世界 X 约 263–692（胶囊接触另计），Detection=800、Confirm=500 不会扩大这个 Box。若希望整段出口都能互动，需按关卡设计扩大 Box(ChangeSizeHere)，并沿出口两端实测；当前自动回归无法证明这张地图的所有视角下图标都稳定。

## Corvos 退场

NPC_171 和 NPC_185 指向同一个 NLS_L3_CorvosConv_CorvosLeave。该资产增加末帧 Visibility 隐藏，并在 UVTGSequenceSettings.HideActorBindingsOnFinish 记下 Corvos binding。

通用 Sequence gate 在 OnPlay 缓存该 binding 的 actor，OnFinished 在最终 Restore State 后同帧隐藏。此举避免 Visibility 被全局 Restore State 恢复，也避免等待下一个对白节点。只隐藏，不销毁；自然完成路径有带 Restore State 的运行回归。中途强制 Stop 不等于自然完成，不会强行隐藏 actor。

## 隧道 T-pose

入口图原先在 PlayEntry 后才设置 StartPolicy=Immediate，不能改变已经建立的等待策略。现在在播放请求前配置 WithLoadingReveal，并显式开启 bEvaluateOpeningShotBeforeReveal，在 Loading 遮罩下 Jump 求值开场帧，揭幕再播放。Jump-enabled 的事件轨也会执行，此开关默认关闭，只对该入口开启。

需实机复测 L3PoliceStationToMaket 的进入画面；这里的自动检查验证调用次序、开场帧求值与不提前推进播放，不能替代逐帧观察真实角色动画。

## Destroy 的存档语义

本次没有修改。地图内摆放 actor 的销毁默认记录；玩家 pawn、BPLM 与配置排除类例外。存档恢复会应用目标图销毁记录，普通 OpenLevel 回访不会自动应用此前地图的销毁记录。

因此不能把“stage A 销毁后普通切回 stage B”与“读取在该图销毁后保存的档”混为一谈。临时退场建议 Hidden；永久删除继续 Destroy。若以后需要临时销毁，应增加明确的按次调用入口，而非全局关闭销毁记录或按 NPC 类整体豁免。

修复入口：`-run=VTGAlleyRepair -PlaytestRepair`；校验加 `-VerifyOnly`。资产修改前备份位于 Saved/QA/AlleyBefore、Saved/QA/PlaytestBefore；验证日志为 Saved/QA/Playtest_*.log。没有提交，也没有删除玩家存档。
