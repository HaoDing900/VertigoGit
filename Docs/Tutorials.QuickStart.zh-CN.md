# 教程系统 · 傻瓜上手

只看这一页就能用。细节在 [Tutorials.zh-CN.md](Tutorials.zh-CN.md)，时机表在 [TutorialTiming.zh-CN.md](TutorialTiming.zh-CN.md)。

---

## 第 0 步：一关只做一次

1. **Place Actors** 里搜 **VTG Tutorial Director**，拖进关卡。
2. 打开这关的 **BPLM** → 找到 **Hard Initiate** 事件 → 接两个节点：
   **Get Tutorial Director** → **Open**

✅ 做完这两步，这关的教程就活了。
❌ 没做 = 这关什么教程都不弹。

> 为什么是 Hard Initiate：读检查点的时候它也会跑，OnStageBegin 不会。

---

## 第 1 步：先决定是哪种

| 我想要…… | 用 |
| --- | --- |
| 角落一行字，不打断玩家 | **小提示 Hint** |
| 停下来，认真讲一件事 | **卡片 Card** |

---

## 第 2 步 A：加一个小提示

只动一张表：**`DT_Tutorials`**（`/Game/Widget/InfoPage/`）

1. 加一行，**行名**起个名字，比如 `Sprint`。
2. **形式** → Hint
3. **提示文字** → 写要说的话
4. **按键动作** → 选那个 Input Action（比如 `IA_Sprint`）
5. （可选）**小图** → 选一张图

完事。

---

## 第 2 步 B：加一张卡片

动三张表，都在 `/Game/Widget/InfoPage/`：

1. **`DT_InfoPages`** 加一行，行名 `Tutorial.Sprint`
   - 面包屑：`TUTORIAL / SPRINT`
   - 标题、正文
   - 关闭按钮：`Continue`
   - （可选）**插图** + 插图宽度
2. **`DT_InfoPageLines`** 每个按键加一行
   - 所属页面：`Tutorial.Sprint`
   - 输入动作：`IA_Sprint`
   - 说明：`Sprint`
3. **`DT_Tutorials`** 加一行，行名 `Sprint`
   - 形式 → Card
   - 卡片页 → `Tutorial.Sprint`

---

## 第 3 步：决定什么时候弹（三选一）

还是在 **`DT_Tutorials`** 那一行里：

**① 让它自己等某件事** → **自动触发** 选一个，**延迟** 填秒数
- 第一次有敌人出现 / 第一次进战斗 / 第一次拿到武器 / 第一次遇到带壳敌人 / 第一次漏电 / 第一次完美闪避

**② 接在另一条后面** → 自动触发选 **接在另一条后面**，**接在后面** 填那一条的行名，**延迟** 填秒数

**③ 我自己决定时机** → 自动触发留 **无**，然后：
- 蓝图里：**Show Tutorial**（Id 填行名）
- 对话节点里：加事件 **VTG Show Tutorial**（会等对话说完才弹）

改完 👉 去 [TutorialTiming.zh-CN.md](TutorialTiming.zh-CN.md) 更新那一行。

---

## 第 4 步：试一下

按 Play，按 `~` 打开控制台：

| 输入 | 作用 |
| --- | --- |
| `VTG.Tutorial reset` | 全部当没看过 |
| `VTG.Tutorial Sprint` | 马上弹这一条 |
| `VTG.Tutorial seen Attack` | 当作 Attack 看过了（跳到下一条） |
| `VTG.Tutorial open` | 这关没摆 Director 也能试 |

---

## 不弹？按顺序查

1. 这关摆了 Director 吗？BPLM 里 **Open** 了吗？
2. 看过了？（看过的不会再弹）→ `VTG.Tutorial reset`
3. Director 的 **本关教程 Allowed Tutorials** 填了名单但没有它？（空着 = 全部允许）
4. 屏幕被占着？对话、过场、别的卡片、暂停时都会等。
5. 还不行 → Output Log 搜 **`[VTGTutorial]`**，它会写原因。

---

## 三条规矩

- 🚫 **文字里别写按键名**（"按 E"）。按键交给图标，写"切换武器"就行。换手柄、改键都不用改字。
- 🚫 **别改 `E_MeleeType` 的显示名**（SmolHammer）。想改武器盘上显示的字，去 `WBP_Action` → Class Defaults → **武器外观 Weapons**。
- ✅ 新文字是英文；中文最后统一在本地化面板补。
