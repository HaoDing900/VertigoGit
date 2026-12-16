# Sa 的走 / 跑速度

## 按关卡调

打开那一关的 BPLM → **Class Defaults** → 分类 **Sa Speed** → **Sa Speed Multiplier**。

- 1 = 正常速度，0.85 = 慢 15%，范围 0.5–1.5。腿部动画和脚步声自动跟着变。
- 走和跑用同一个倍率；蹲走、闪避、攻击不受影响。
- 小于 1 时，战斗中自动回到 1。大于 1 时战斗中照样生效。
- 运行中选中关卡里的 BPLM 直接改，立刻生效（只用来试手感，停掉就没了，试好了填回 Class Defaults）。
- 别在关卡里摆着的那个 BPLM 上改：那样会盖住 Class Defaults，以后改蓝图就不起作用了。

现在不是 1 的：SaApartment、AdultStore、Clinic、BlackMarket。数值以各自的 BPLM 为准。

## 所有关卡一起调（基线）

基线写在 `BP_Player_Sa` 事件图里，两个 `Sa Speed In This Map` 节点的 Base Speed。
**不能只改这两个数**：BlendSpace 的速度轴、采样点、播放速度要按同样比例改，不然滑步。
改 `VTGLocoSpeedCommandlet.cpp` 顶部的 `WalkSpeed` / `RunSpeed` / `Baseline`，BlendSpace 由 `-run=VTGLocoSpeed -Apply` 写。

## 隐患

- **一张图只能有一个 BPLM 说了算。** 有两个时，后启动的那个生效（日志搜 `VTG SA PACE`）。
- **没有 BPLM 的图**就是 1。
- 倍率不进存档，也不跨图。值在开场时交给 `UVTGSaPaceSubsystem`，所以 BPLM 中途自毁也不影响。
- **别的蓝图不要直接写 Sa 的 MaxWalkSpeed**，会绕过倍率；要写就先过 `Sa Speed In This Map`。
- `-run=VTGLocoSpeed -Apply` 会把上面四张图的倍率写回代码里的值，手调过之后别直接跑。

## 已废弃

`Unused_NoRunning!SlowDownWalk`（原 `NoRunning!SlowDownWalk`）：没有任何东西再读它，设成什么都没效果。
以前它为 true 时会换一套走跑速度、换 BlendSpace、并挡住闪避，三处都拔掉了。
`Unused_BS_Sa_NoRunningLegacy`：没有引用。

验证：`-run=VTGLocoSpeed -Test`。
