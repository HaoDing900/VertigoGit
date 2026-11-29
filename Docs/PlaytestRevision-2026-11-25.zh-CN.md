# Playtest 后续修正

## 存档

本轮实际游玩日志 `Vertigo-backup-2026.11.25-20.57.41.log` 中，黑市、隧道、Yard、Clinic 的自动存档都明确记录 `VTG.AutoSaveInDevRuns is 0`。因此旧的 L3Alley 槽内容没有被覆盖；过去其他运行的成功写入不能证明这轮已保存。

菜单现在持久化本机本项目选择，Standalone 也读取它；本项目偏好已开启。控制台可临时覆盖，Commandlet 不读写此偏好，打包版没有此开发门禁。进入新图/stage 写 10，substage/明确 bool checkpoint 写 11，手动 1–9；主菜单不保存。

存档 UI 左标题 13pt bold、地点日期 15pt、文字组居中；右标题 17pt bold、只读说明 15pt/50% opacity、正文 19pt。行固定 96/80，文字在行内缩小适配并裁剪，正文可滚动。

## Opening Sequence 接入

`ShoppingCenter_Yard` 原有空 `VTGLevelEntrySequence` 组件未指定 Sequence；初始化直接接入对白。新增 `YardIntroGate`，明确指定 `LS_L5ClinicYard_IntroMay`；先绑定完成回调，再请求播放；loading 完全消失后起播，结束后继续原先对白。读档走原先恢复路径，避免重播开场覆盖恢复状态。

手动接入：在 BPLM 添加 **VTG Level Entry Sequence** 组件。简单开场指定 `Entry Sequence` 并开启 `Play On Begin Play`；若由 stage 分支控制，关闭自动播放，在该分支调用 `Play Entry`。需要完成后接剧情时，先 `Create Entry Player`，绑定返回 Player 的 `On Finished`，再 `Play Entry Player`，把返回 Player 连接到 `In Player`。原来的直接 `Play` 必须移除，避免抢跑；同一个开场只用一个组件。

`Start Policy`：推荐 **After Loading Screen Disappears**，整段在遮罩消失后播放；**When Loading Starts Revealing** 从淡出开始播放，最初画面会参与淡出；**Immediate** 不等 loading。无 loading 时三种都会立即开始。

`Evaluate Opening Shot Before Reveal` 默认关闭，仅需要提前摆好首帧姿势/镜头的场景显式开启；隧道保留开启。它会求值首帧，Jump 事件也可能执行。`Skip On Save Resume` 默认关闭；需要跳过读档开场时显式开启或在 stage 分支用 `Did Enter From Load` 控制。上述开关都在组件 Details 的 **Entry Sequence** 分类。

## Quest 与本地化

Police NPC_146 原来仍指向已失效的 `QuestState_4`，已按当前 Quest 配置修正到 `QuestState_2`。

Clinic NPC_356 本来就是 `QuestState_3`；但 NPC_232 的按钮提示事件指向 `QuestState_6`（Success），会提前结束任务。232/356 统一指向按钮目标 State 3；真正完成按钮任务经 branch 78 才到 State 6。运行验证还发现 branch 78 使用空参数 LooseTask，无法通过正常完成入口推进；改为独立 `DT_ClinicExamButton` / `Pressed`，在 BPLM 实际按钮消费路径通知完成，避免无关任务误触发。已完成任务不会被重复对白强行回滚。Ensure Quest State 增加 requested/current/completion/result 日志，区分目标设置、实际推进与保留已完成状态。

全 `/Game/Narrative/Dialogues/Levels` 收集后有 10 条原文变化导致旧译文停用，已逐条复核更新；另恢复 1 条已有准确译文但未勾选应用的任务文本。复核导入文件为 `Scripts/PlaytestFollowup/LevelsReviewed-2026-11-25.json`，UI 新标签译文为 `SaveDetailLabels.zh-Hans.json`。运行 `VTGLocalization -GatherPath=/Game/Narrative/Dialogues/Levels -RecoverReviewedDialogue` 可以刷新并编译；原文变更仍需复核，不能把所有旧译文无条件标为同步。

额外补齐 `L5Clinic_Still` 21 条从未填写英文的台词，并按完全相同原文恢复其他 key 的已有译文，合计 47 条导入，文件 `ClinicAndRekeyedReviewed-2026-11-25.json`。诊所 Still 中文漏译计数为 0，目录已有英文译文的过期计数为 0。目录历史收集记录中仍有 161 条中文内容从未填写英文，包含其他关卡台词、提示、名称和旧 generated-template 条目；不应把“已有译文同步完成”当作“整个游戏所有新增文字已翻译”。清单位于 `Saved/QA/LevelsNeverTranslated.json`，需要按当前资产逐项核对后单独翻译。
