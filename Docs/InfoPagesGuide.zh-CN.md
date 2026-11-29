# Info Page 使用与控制指南

Info Page 是游戏内的提示／说明／Demo 结束页。**同一个 Widget 显示不同数据行：触发逻辑决定什么时候出现，Page ID 决定显示哪一页，表格内容决定显示哪些部分，按钮开关决定关闭后去哪里。**

## 先找这三个资产

| 资产 | 用途 |
| --- | --- |
| `/Game/Widget/InfoPage/DT_InfoPages` | 一行一页，填写标题、正文、按钮文字和按钮行为 |
| `/Game/Widget/InfoPage/DT_InfoPageLines` | 一行一条按键说明，通过 Page 字段归属到某页 |
| `/Game/Widget/InfoPage/WBP_InfoInGame` | 所有 Info Page 共用的背景、布局和控件 |

现成 Page ID：`Combat` 是战斗操作提示，`DemoEnd` 是 Demo 结束提示。Page ID 就是 `DT_InfoPages` 的行名，不是标题文字。

## 怎么显示一页

### 在 BPLM 或其他蓝图中直接显示

在需要出现页面的执行线上添加 **Show Info Page**，填写：

- **Page Id**：表格行名，例如 `DemoEnd`。
- **Z Order**：显示层级；普通情况可用默认值。需要盖在结束淡黑等 UMG 层之上时可用 `500`，当前 Demo 结束事件使用这个值。
- **Return Value**：创建出来的页面引用；之后若需要更新同一页，可保留这个引用。

```text
关卡触发事件 / 合适的 Stage 分支 / 独立 Sequence 的 On Finished
    → Show Info Page
         Page Id = DemoEnd
```

这个入口会创建 Widget 并加入视口，不需要再接一次 Create Widget 或 Add to Viewport。调用时玩家及 PlayerController 必须已存在。直接显示不会等待对白结束；还在 Narrative 对白中时，优先使用下一种入口。

### 在 Narrative 对白结束之后显示

1. 打开需要触发的 Dialogue，选择对应节点。
2. 在该节点的 **Events** 中添加 **VTG Show Info Page After Dialogue**。
3. 把 **Page Id** 填成需要的行名，例如 `DemoEnd`；通常放在整段对白的最后节点，运行时机用 **Start**。

**节点到达时只是登记请求，页面等当前整段对白真正结束、清理完毕后的下一个世界 tick 才显示。不是该节点一开始就弹，也不是只等这一句台词播完。**

如果这段对白以“启动另一段对白”的方式结束，该请求会取消，不会盖到新对白上。没有当前对白时则在下一 tick 显示。这个事件不负责等待一个仍在独立运行的 Sequence；独立过场需要接自己的完成回调。

## 怎么新增一页或增加一个环节

### 新增一种页面内容

以新增 `ClinicPrep` 为例；这是操作示例，需要你自己建行。

1. 打开 `DT_InfoPages`，新建行，行名设为 `ClinicPrep`。
2. 填写要显示的 Title、Body、Dismiss Label，决定是否开启 Return To Main Menu。
3. 如果只是说明文字，不需要改 `DT_InfoPageLines`。
4. 如果需要按键提示，在 `DT_InfoPageLines` 新建若干行，每行的 **Page 都填 `ClinicPrep`**。
5. 在新的剧情环节调用 Show Info Page，Page Id 填 `ClinicPrep`；或添加上述对白结束事件。
6. 保存表格、补齐并应用译文，进 PIE 核对。

**加一页内容通常不用复制 Widget，也不用改 C++。** 同一种内容在多个地点出现，可以复用同一个 Page ID；内容不同才新增数据行。

### 决定在哪个剧情环节出现

页面本身不会检测地图、Stage、Quest 或 bool。把调用放到你已有的条件分支中：

```text
对应 Stage / 触发器 / 剧情事件
    → Branch：是否应该显示？
         True → Show Info Page（需要的 Page Id）
```

要限制只出现一次，可在关卡逻辑中加 DoOnce；但它只管当前实例，不等于读档后也只出现一次。跨存档控制应使用已经纳入存档的进度标记。例如玩家的 `VTGPlayerProgressComponent.Flags` 可记录 `SeenClinicPrep`，按项目存档流程保存。

显示 Info Page 不会自动更新 Stage、Quest 或检查点，也不会自动写“已看过”标记。需要这些效果时，在触发环节中单独接进度逻辑。

增加两个先后出现的提示环节，可以分别放在两个实际触发点：

```text
阶段 A 完成 → 显示 Info A → 玩家点继续 → 恢复游玩
阶段 B 完成 → 显示 Info B → 玩家点继续 → 恢复游玩
```

如果你要的是“不恢复游玩，按一下就从 A 翻到 B”，则属于连续多页流程，见后面的说明；当前表格没有直接配置 Next Page 的字段。

## 哪些部分显示，哪些部分隐藏

在 `DT_InfoPages` 选中目标行：

| 字段 | 显示什么 | 显隐规则 |
| --- | --- | --- |
| Breadcrumb／面包屑 | 标题上方的小字，例如 INFO / COMBAT | 文本为空就折叠 |
| Title／标题 | 页面大标题 | 文本为空就折叠 |
| Body／正文 | 页面说明文字 | 文本为空就折叠 |
| Dismiss Label／关闭按钮文字 | 操作按钮的文字 | 留空只会让按钮没有字，不会隐藏按钮 |
| Return To Main Menu／返回主菜单 | 不显示为文字，用于控制按钮动作 | 开启返回主菜单，关闭则关闭本页 |

按键提示区另外看 `DT_InfoPageLines`：**没有任何行的 Page 匹配当前 Page ID 时，整个提示区会折叠。** 有匹配行就会生成提示；只清空 Label 不会删除那一整行。想不显示某条提示，应删除该提示行，或把它的 Page 改到其他页面。

按页隐藏文字时，清空对应字段的 Origin 原文并提交、保存。不要把“本地化开关”当作显隐开关，也不要仅把某种语言的译文清空来隐藏内容。运行时刷新会根据表格文本重新设置上述文字控件的可见性，Designer 中单独改它们的 Visibility 不能代替这个按页规则。

折叠的是对应控件，不会自动换成另一套页面布局；清空标题或正文不保证其他 Canvas 区块自动上移、扩大。需要重排时，修改共享 Designer 版式。

## 按键说明怎么加，显示顺序怎么定

打开 `DT_InfoPageLines`，每行配置：

| 字段 | 用法 |
| --- | --- |
| 行名 | 给这条提示一个独立 ID，例如 `ClinicPrep.Interact` |
| Page | 所属页面，例如 `ClinicPrep`；它才决定提示出现在哪一页 |
| Order | 从小到大显示；用 0、1、2 等不同数字明确顺序 |
| Action | 优先填写实际 Input Action，读取当前输入设备对应的有效绑定 |
| Key Override | 固定按键／后备按键；没有 Action 或查不到可用绑定时使用 |
| Label | 按键旁边的说明文字，可本地化 |

已有 Combat 页的三条提示是 `Combat.Attack`、`Combat.Block`、`Combat.Dodge`。有平台按键图标时显示图标，否则显示按键短名。

**这些行只是解释操作，不会创建输入绑定，也不会执行对应动作。** 操作本身仍由原来的 Input Action／游戏蓝图处理。

## 哪个按钮通向哪里

当前通用 Info Page 只有一个操作按钮，行为由当前数据行的 **Return To Main Menu** 决定：

| 开关 | 点击结果 | 建议按钮文字 |
| --- | --- | --- |
| 关闭 | 关闭页面，按现有流程恢复游戏暂停和输入 | Continue／继续游戏 |
| 开启 | 关闭页面、解除暂停、恢复游戏输入，再通过 loading 进入 `M_MainMenu` | Main Menu／回到主菜单 |

**Dismiss Label 只负责文字，不决定行为。** 仅把按钮改名成 Main Menu，但不开启 Return To Main Menu，点击仍然只会关闭页面。反过来，只要开启该开关，即使按钮写的是 Continue，也仍会返回主菜单。

当前没有“任意目标地图”“下一页”“上一页”或每页多个按钮的表格字段。需要这些行为时，应扩展按钮动作／页面流程，不能只改按钮文字。也不要在通用按钮上额外再接第二条 Open Level，让同一次点击同时执行两种跳转。

## 同一页换内容和连续多页的区别

Show Info Page 的 Return Value 可作为 Target，调用 **Set Info Page Id**，传入另一个已有行名，即可更新同一个 Widget 的文字、提示和后续按钮行为。

这适合由外部逻辑主动切换内容，**不等于已经有“点击下一页”的功能**。当前按钮仍执行上面的关闭／返回主菜单动作。若要 A → B → C 的点击翻页流程，需要增加对应的按钮动作或控制逻辑。

Info Page 打开后会暂停游戏，不要依靠普通游戏 Delay 或仍在运行的关卡 Sequence 自动继续下一环节。教学页的通常流程是：到达触发点 → 显示说明 → 玩家点击继续 → 恢复游戏。

## 怎么修改文字和本地化

在 `DT_InfoPages` 的 Breadcrumb、Title、Body、Dismiss Label，以及 `DT_InfoPageLines` 的 Label 字段中，使用现有文本修改和多语言控件。

1. 修改内容时，在 **Origin 原文**编辑框输入，提交并保存数据表。
2. 展开该字段的多语言区，填写／复核 English 与简体中文等目标语言。
3. 点击保存并应用译文，按手工本地化工具流程编译资源。
4. 在游戏中切换语言，检查实际显示和换行。

编辑界面里的控制与游戏显示是两回事：

| 编辑控件 | 实际作用 |
| --- | --- |
| Origin 原文编辑框 | 修改数据表保存的原文 |
| 多语言译文（展开编辑） | 展开／折叠译文编辑区；折叠不会停用已经保存并应用的翻译 |
| 同步未翻译字段跟随 Origin（保留已有译文） | 控制未翻译字段是否跟随原文变化，是项目级本地化设置，不是此页的显隐开关 |
| 保存并应用译文 | 保存译文并编译，使游戏语言资源使用更新后的内容 |

如果在原生 FText 属性中操作 Localize／可本地化选项，它控制该文本的本地化资格，也不负责隐藏控件。不要靠关闭编辑、折叠多语言区或取消本地化来隐藏页面内容；按页显隐使用前面的空字段／提示行匹配规则。

修改 Origin 后，旧译文需要重新复核。缺少译文或原文变更导致旧译文停用时，会回退 Origin。新建行时先填写并提交原文，再编辑翻译；如遇文本键冲突，按 `Docs/ManualLocalization.md` 处理，不要通过改 Page ID 来修翻译。

`Combat` 与 `DemoEnd` 已建立的本地化身份使用 `VTG.InfoPage` 命名空间，例如 `DemoEnd.Body`。Page ID、提示行名、Page、Action、Order 和 Return To Main Menu 是逻辑配置，不作为显示文字翻译。

## DemoEnd 现在具体怎么接

| 项目 | 当前配置 |
| --- | --- |
| 页面 | `DT_InfoPages` → `DemoEnd` |
| 标题 | VERTIGO Demo |
| 英文／原文正文 | This is the content of VERTIGO Demo. Thanks for playing. |
| 中文正文 | 以上就是 VERTIGO Demo 的内容。感谢游玩。 |
| 按钮 | Main Menu／回到主菜单 |
| Return To Main Menu | 开启 |
| 按键提示 | 没有匹配行，因此不显示提示区 |
| 自动触发 | L6 隧道对白的最后结束节点登记，整段对白结束后显示 |

自动入口的完整 Dialogue 路径：

`/Game/Narrative/Dialogues/Levels/L6Factory/L6Tunnel_ClinicToFactory/L6Tunnel_ClinicToFactory`

选中 `L6Tunnel_ClinicToFactory_DialogueNode_NPC_41`，在 Events 中能找到 **VTG Show Info Page After Dialogue**，Page Id=`DemoEnd`。这个节点在现有收尾淡黑与 2 秒等待之后。

- **只改文案**：改 DemoEnd 行的 Body 与对应译文，触发节点不动。
- **改按钮去向**：修改 DemoEnd 行的 Return To Main Menu；按钮文字也应配套修改。
- **换结束时机**：将这个事件从 NPC_41 移到新的合适节点；它仍会等待所在整段对白结束。
- **临时不弹**：从 NPC_41 的 Events 移除该事件，保留数据行供以后使用。不要只删数据行，否则残留调用仍会尝试打开一个找不到内容的页面。

## 全局外观和排查

背景、标题／正文／按钮的布局与样式在 `WBP_InfoInGame` 的 Designer 中统一调整，修改会影响所有复用页面。页面文字由表格填入，直接改 Designer 的示例 Text 会在运行时被覆盖。动态生成的按键提示字体与图标尺寸由 `VTGInfoInGamePage.cpp` 管理；当前表格没有每页独立字号、背景或布局字段。

保留 `CanvasPanel_25`（淡入动画目标）和 `Button_151`（按钮事件目标）的名称与绑定。需要换表路径时，在 Project Settings → Vertigo → VTG Info Pages 配置 Pages 和 Lines；通常不需要改。

| 现象 | 先检查 |
| --- | --- |
| 页面空白 | Page Id 是否对应 DT_InfoPages 的真实行名；玩家 Controller 是否已创建；表路径是否正确 |
| 标题／正文不见 | 当前行对应文本是否为空，当前语言资源是否为预期版本 |
| 某条按键说明没有显示 | 提示行的 Page 是否匹配页面行名，Action／Key Override 是否正确 |
| 按钮没有文字 | Dismiss Label 是否填写并应用了译文；空值不会隐藏按钮 |
| 按钮去向不对 | 检查 Return To Main Menu，不要只看 Dismiss Label |
| 对白还没结束就弹 | 是否误用了直接 Show Info Page；对白内应使用 After Dialogue 事件 |
| 提示重复或叠在一起 | 触发入口是否重复调用；Show Info Page 每次调用都会新建页面，不自动去重 |
| 看不到页面但游戏已暂停 | 检查 Z Order，页面是否被其他 UMG 淡黑／遮罩盖住 |
| 改表后已打开的页面还是旧内容 | 先保存表格、应用译文，再关闭并重新打开页面；传入相同 Page ID 不会强制重新刷新 |

