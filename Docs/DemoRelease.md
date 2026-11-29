# VTG Demo 发布检查

## 发布入口

`Config/DemoReleaseMaps.txt` 是独立维护的 15 张入口地图清单，包含 Main Menu、下水道和 L6 Tunnel。同一地图的多个 Stage 不重复列入。

实际 Cook 入口仍由 `Config/DefaultGame.ini` 的 `MapsToCook` 控制。修改地图流程时同步更新两处；不要用 `CookAll` 代替地图清单。

素材展示地图保留在工程中，通过 Cook 规则排除。正式关卡用到的模型、材质、动画和蓝图继续作为依赖进入包。Level Instance 或子关卡必须按实际引用判断，不能仅凭名称排除。

## 只读检查

先编译 `VertigoEditor Win64 Development`，再运行：

```powershell
& 'G:\Epic\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' `
  'G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject' `
  -run=VTGAlleyRepair -DemoReleaseAudit -unattended -nop4 -nosplash -NullRHI
```

报告：`Saved/QA/DemoReleaseAudit.txt`。

- 验证 15 张入口地图存在且为 World、全部列入 Cook、没有 NeverCook 冲突，以及主菜单启动配置。
- 从入口地图、AlwaysCook 目录、运行时代码路径和配置路径追踪 Asset Registry 包依赖；报告额外地图和指向 NeverCook 的依赖。
- 代码路径扫描是保守候选集，包括源码中受条件编译控制的路径。拼接路径不能完全静态解析，字体另行展开；它不能证明资源已实际进入最终包。
- `manifestErrors=0` 只代表入口配置通过。`excludedEdges` 和动态资源仍需检查，必须再执行实际 Cook 和打包运行验证。

## 本轮检查

- 15 张入口地图校验通过。
- 修正了下水道遗漏和 NeverCook 冲突。
- 为依赖图之外的 7 张测试、展示和非 demo 地图补齐 NeverCook 规则；现有 `-VerifyCookMaps` 检查为 `errors=0`。
- 保守扫描覆盖 11,649 个包，未发现入口之外的 World 依赖。
- `PhaseChange_Seq` 软引用 `ShieldBoss_Map`，后者为已排除的素材展示地图；需要结合 Cook 结果判断，不能为消除警告直接放行展示地图。
- 独立游戏编译发现字幕轨道调用编辑器专用 `FText::ChangeKey`；现已用 `WITH_EDITOR` 隔离，保留已有字幕资产的文本与键。
- Development BuildCookRun 的独立游戏编译已通过；用户继续修改前已主动停止 Cook。未完成封包，也没有发布或上传候选包；已完成的 DDC/着色器缓存保留。
- 停止前，`Tools/Test-DemoCook.ps1` 已通过：15 张入口地图、12 项指定动态资源都出现在 Cook 输出中，未发现额外的项目地图或插件地图。这是中间产物检查，不能视为完整 Cook 或打包验收。
- 检查中已确认 12 项指定动态资源出现在 Cook 输出中，不需要为它们额外强制烘焙整个素材目录。
- 默认输入配置仍引用只含元数据的 `IMC_Default` 包，产生加载警告；本轮没有替换玩家输入映射。

## 本地 Development 候选包

```powershell
& 'G:\Epic\UE_5.3\Engine\Build\BatchFiles\RunUAT.bat' BuildCookRun `
  '-project=G:\Epic\Unreal projects\VertigoGit\Vertigo.uproject' `
  -noP4 -unattended -platform=Win64 -clientconfig=Development `
  -build -cook -stage -pak -iostore -package -archive -nodebuginfo `
  '-archivedirectory=G:\Epic\Unreal projects\VertigoGit\Saved\ReleaseCandidates\DemoDevelopment' `
  -utf8output
```

本轮日志：`Saved/Logs/DemoDevelopment-BuildCookRun.log`。

Cook 完成后验证实际输出：

```powershell
& .\Tools\Test-DemoCook.ps1
```

该检查要求入口清单中的 15 张地图全部存在，额外地图需复核，并检查信息页、存档名称表、战斗音乐表、加载页和四种中文字体共 12 项运行时资源。它只验证 Cook 输出，不替代容器完整性与游戏运行测试。不要在 Cook 尚未完成时把缺失文件视为失败结论。

候选包必须从主菜单验证所有地图切换；同地图的回访 Stage 也要覆盖。之后验证字幕、字体、信息页、战斗音乐和存读档，再验证 Shipping。编辑器可运行或 C++ 编译通过均不代表打包验收通过。

## ImgMedia 原始帧检查

ImgMedia 的 PNG 序列不是 cooked Texture2D。`Config/DemoMediaSequences.txt` 的有效媒体目录由游戏模块按 NonUFS RuntimeDependencies 暂存，保留相对路径；弃用的 BowerbirdClappingInDark 不在清单中。

封包后运行 `Tools/Test-DemoMediaFiles.ps1 -PackageRoot <成品的Windows目录>`，检查当前 8 组、1,239 张 PNG 及逐帧 SHA256；再在成品中验证媒体能实际解码播放。不能只检查 MediaSource / MediaPlayer `.uasset` 是否存在。
