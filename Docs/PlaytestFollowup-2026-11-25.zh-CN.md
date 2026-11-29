# 2026-11-25 Playtest 修复与自动存档分槽

## 最终自动存档规则

| 槽 | 用途 | 覆写触发 |
|---|---|---|
| 10 | 地图 / stage 入口自动档 | 进入游玩地图，或调用 SetCurrentStage 切换 stage |
| 11 | 剧情检查点 | StoryCheckpoint(SubStage) 或 SaveFlagCheckpoint(CheckpointId) |
| 1–9 | 玩家手动档 | 玩家明确点 Save |
| 0 | 战斗重试检查点 | 既有战斗 checkpoint 流程 |

10/11 不再轮换，各自更新。两个自动档在列表最上方，较新者靠上；行高 96，手动行 80，增加 20%。玩家不能在自动槽点 Save；即使页面暂时取不到 GameInstanceSubsystem，后备规则也保护两个自动槽。槽 0 单独称为 COMBAT CHECKPOINT，保留原死亡重试用途。

每条通道各有排队请求、完成标记和等待状态。同通道的新请求替换旧请求，不同通道互不取消。写盘仍等待剧情、对白、战斗和 Loading 遮罩结束等安全条件。主菜单禁止所有写盘，其他非游玩地图可通过 DefaultGame.ini 配置：

```ini
[/Script/Vertigo.VTGSaveCoordinator]
+StoryAutoSaveExcludedMaps=UtilityMapShortName
```

StoryCheckpoint 设置 SubStage 并保存到 11；SaveFlagCheckpoint 不改 SubStage，适合先设置 bool 等进度，再明确留下检查点。不是每次临时 bool 变化都写盘。手动档与玩家已有文件没有被清理。旧 10/11 仍可读取，下次相应触发将按新规则覆盖。

编辑器自动存档开关仍适用，打包版照常启用。最新真实游玩日志已经记录公寓、警局、BeforeSigningContract、隧道、黑市入口和 BeforeAdult 等自动存档成功；此前仅查看 slot 1–4 看不到它们。

## 警局 Quest 与 Corvos

- NPC_146 的绑定清理事件改为 Finish 阶段，Start 阶段的 Ensure Quest State 先执行，避免清理对白后失去 OwningComp。后续资产编辑把目标 ID 改成了 `QuestState_2`；本轮按当前 Quest ID 修正事件及回归，不再使用旧的 `QuestState_4`。
- NPC_171 使用新的 NLS_L3_CorvosConv_CorvosLeave_Signed。开场求值时显示 Corvos，结束保留位置与姿态 A，不执行 185 分支的末帧隐藏。
- NPC_172 在重置位置 B 之前隐藏 Corvos。
- NPC_174 使用原 Signed Stairs Sequence，开场 Visibility 随姿态求值显示，末帧及 Restore State 后同帧隐藏。
- NPC_185 继续使用原 CorvosLeave，原处理保留。运行测试覆盖两条分支的显隐与结束状态。

## 黑市入口、文本与本地化

BeforeAdult 原先直接 Play；真实日志中 Sequence 和后续对白都在 Loading 揭幕之前启动。现在独立 BeforeAdultEntryGate 在揭幕时播放，先绑定 OnFinished 再请求播放，关闭该入口的 save-resume 自动抑制；PIE 无 Loading 时正常直接开始。

对白 UI 的 NPC / Player 新台词入口统一先收起旧展示框，再执行原显示逻辑；侧边文本恢复字体样式时补充 RefreshTextLayout。实际蓝图回归确认不会同时保留 story/action/monologue 等旧展示框。截图来自 NPC_16 的英文文本，处于用户描述的 NPC_13 开始后的对白链。

MainInvestigation 全资产运行时检查包含台词、提示、选项和 Alternative Lines：467 个非空文本身份，其中 444 个已复核英文全部匹配，中文语义字段无缺译或过期项。修复了 10 条原文变更后失效的译文、1 条选项及其提示，共 12 项。保留文本键和原文，只更新已复核译文与复核快照。

可重复运行的复核导入数据位于 Scripts/PlaytestFollowup/ReviewedTranslations.json。`VTGLocalization -ReviewedImport=Scripts/PlaytestFollowup/ReviewedTranslations.json` 会核对 Expected Origin；以后原文再次改变会拒绝旧复核数据，不会盲目确认。新增自动档 UI 的 8 项中文文本在同目录 SaveLabels.zh-Hans.json。

扩展测试发现对白结束调用 PlayedDialogue 时缺少对应 DataTask，真实日志也存在同样错误。已补 DT_PlayedDialogue，并把 Narrative/Task/DataTask 加入 Always Cook，保证打包时也可查找。

## 验证

C++ 编译通过。九项 commandlet 回归通过：PlaytestFollowup VerifyOnly、StoryAutoSave、TerminalSave VerifyOnly、CorvosRegression、VerifyEntryComponent、GameInstanceSnapshot、LevelProgress VerifyOnly、SaveDevMenu、DialogueRecordAudit。扩展的 Vertigo.Dialogue 自动化测试 14/14 通过，包含 History、LanguageFonts、SideTextFit 和对白/Note/Sequence 输入生命周期。

存档页面已实际渲染检查，预览为 Saved/QA/VertigoAutosaveRows.png。日志和本地化逐项核对结果在 Saved/QA/Followup_*.log、FollowupLocalizationAudit.json。原始资产备份在 Saved/QA/FollowupBefore，本地化备份在 Saved/QA/FollowupLocalizationBefore。

自动回归没有代替完整游玩：仍应在实际关卡复测 171→172→174 的镜头衔接、跨图 BeforeAdult、以及黑市入口该段对白的画面。未执行完整打包测试，未提交 Git，未删除玩家存档。
