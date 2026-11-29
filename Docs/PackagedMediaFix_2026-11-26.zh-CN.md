# Aqua / L2TunnelCine 媒体漏包修复

## 原因与范围

MediaPlayer、MediaSource、MediaTexture、材质和 Sequence 已烘焙，但 ImgMedia 实际读取的 PNG 原始帧没有随包发布。导入成 Texture2D 的 `.uasset` 不能替代图片序列文件。

本轮补齐 Aqua 与当前 L2TunnelCine 主／子 Sequence 使用的 8 组媒体，合计 1,239 张 PNG、1,569,165,295 字节。

| 媒体 | 帧数 |
|---|---:|
| Bar Aqua | 152 |
| DoubleLightTunnel | 151 |
| DoubleLightTunnel Reversed | 161 |
| ExplosionAbstract | 54 |
| UnderDarkSeaSurface | 121 |
| BurningWarehouse | 241 |
| WinkToTunnel | 97 |
| TunnelToBurningTunnel | 262 |

按用户说明，BowerbirdClappingInDark 属于弃用片段，不加入原始帧清单或播放验证。原编辑器资产与已有残留资源引用未改动。

## 持久配置

- `Config/DemoMediaSequences.txt`：维护相对工程根目录的原始帧目录。
- `Source/Vertigo/Vertigo.Build.cs`：将清单中各目录的 `*.png` 声明为 NonUFS RuntimeDependencies，保留 `Content/...` 路径；不把目录内导入的 `.uasset` 当原始文件复制。
- `Tools/Test-DemoMediaFiles.ps1`：检查成品文件名集合，并逐帧比较源文件与成品 SHA256。
- MediaSource 本身的 `Content/...` 相对路径无需改动；在成品中解析到该游戏包的 Vertigo/Content 目录。

## 最终成品

`Saved/ReleaseCandidates/Vertigo_2026-11-26_MediaFix/Windows/Vertigo.exe`

Windows Development；1,697 个文件、9,560,793,051 字节，约 8.90 GiB。包含之前的字幕、Sewer 自动档、Loading 布局与过场头部修复，以及当前工作区的用户修改。

先完成全量 Cook，再在仅调整暂存清单和开发验证代码时复用该 Cook 更新封包。检查确认全量 Cook 开始后没有内容资产变化；最终 66,711 项构建输入也没有变化。成品 EXE 与最新编译产物 SHA256 一致。

## 成品验证

- 8 组、1,239 张原始 PNG 文件名和 SHA256 全部匹配。
- 使用最终成品启动隔离进程，逐个打开 8 个 cooked ImgMediaSource；每个源都产生实际 MediaTexture 图像尺寸并推进播放时间超过 0.2 秒。
- Aqua 解码为 512×512；正、反向隧道均为 832×480；其他媒体也全部通过。成功日志中的 URL 都指向 `Vertigo_2026-11-26_MediaFix/Windows/Vertigo/Content/...`。
- 弃用片段的原始帧目录在成品中不存在。
- 15 张地图、13 项关键运行时资源检查通过。
- 实际 PAK / IoStore 清单及外部文件检查均无开发日志、Markdown、PDB、Codex/Claude/Git 目录或项目开发脚本。成品没有预置玩家 Saved 目录。
- 本轮验证媒体读取与解码，没有重新完整通关或逐帧观看整个 L2TunnelCine；音频未验收。

日志与检查结果均留在工程 `Saved/QA`：`MediaFix-Playback.log`、`MediaFix-FrameVerification.csv`、`MediaFix-CookVerification.txt`、`MediaFix-InputDifferences.csv`。
