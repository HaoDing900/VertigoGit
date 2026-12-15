# 剧情清单（VTG Story Checklist）

"做完这几件事（顺序随意），然后播一段结论"——摆一个件、填几个格子就能用。

结论会在**凑齐最后一件事的那段对白结束后**隔一小拍接上，不用定时器，也不会打断别的对白。

## 三步用法

1. **摆件**：Place Actors 里搜 `VTG Story Checklist`，拖进关卡，填 Details：

   | 格子 | 填什么 |
   |---|---|
   | 清单名 / Checklist Id | 全游戏唯一，例如 `L4.MainInvestigation` |
   | 要做完的事 / Items | 每件事一个名字，全游戏唯一，例如 `L4.MainDlg1` |
   | 结论对白 / Conclusion Dialogue | 对白资产。留空 = 不播对白 |
   | 起始节点 / Start From ID | 从哪个节点开始。留空 = 从头 |
   | 优先级 / Priority | 默认 0 |
   | 停顿 / Pause Before Conclusion | 上一段对白结束后隔多久接结论，默认 0.6 秒，最小 0.3 |
   | 关卡事件 / Level Manager Event | 可选。结论开始前在本关 BPLM 上调的事件名（不带参数） |

2. **打勾**：在"做完这件事"的那个对白节点上加事件 `VTG Check Story Item`，`Item Id` 填清单里的名字。
   不是对白触发的（比如交互、战斗结束），在蓝图里用 `Check Story Item` 节点。

3. 没有第三步。凑齐后它自己等画面空闲（没有对白、没有提示页、没暂停）再播。

## 蓝图里能用的节点

- `Check Story Item`：打勾。重复调用没影响。
- `Is Story Item Checked`：某件事做完没有。
- `Has Story Checklist Concluded`：结论播过没有。
- 清单件上的 `On Concluded`：结论开始的那一刻。

## 存档

打勾和"结论播过"都存在存档协调器的 PersistentInts 里（键名 `StoryItem.<名字>`、`StoryChecklist.<清单名>`），
读档、换图都不丢，New Game 会清掉。

如果存档正好卡在"凑齐了但结论还没播"，读档后进关卡会自动补播。

## 测试

控制台：

- `VTG.StoryChecklist`：打印本关每张清单的状态。
- `VTG.StoryChecklist check L4.MainDlg1`：手动打一个勾。
- `VTG.StoryChecklist reset L4.MainInvestigation`：清掉这张清单的勾，结论可以重播。

## 容易踩的地方

- Item 名字打错不会报错弹窗，只在 Output Log 里有一行黄字（"was ticked, but no VTG Story Checklist in this level lists it"）。
- 清单件必须和打勾发生在同一张地图里才会播结论。勾本身跨图有效，但播结论的是件。
- 结论对白第一句如果要锁镜头，停顿别低于 0.3 秒（已经限制了最小值）。

## 现在谁在用

- 黑市街 `BlackMarketStreet`：`L4.MainInvestigation`，三件事 `L4.MainDlg1/2/3`，结论从 NPC_267 开始。
  旧的 `ExamineIfAllL4MainDlgDone` → 10 秒 → `L4_FinalConclusion` 已经断开，节点还留在图里。
  三个旧布尔 `L4_MainDlgNDone` 没动，`UndergroundLeave` 还在读它们。

代码：`Source/Vertigo/Public/Story/VTGStoryChecklist.h`。
