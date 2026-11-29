# 环境贴图 2K 精简包

用户接受环境贴图降到 2K，并明确要求不保留本轮贴图备份。

对上次已验证成品实际使用的环境资源进行筛选，将 619 张超过 2K 的 Texture2D 的 Maximum Texture Size 设为 2048：EnvArt 513 张、Cyberpunk_Gigapack 65 张、Vehicles 41 张。仅选择 World / WorldNormalMap / WorldSpecular 和 Vehicle 对应纹理组；保留已有更低上限。

未修改角色、UI、字幕、2DArt、Movie、VFX 等目录，另外排除了 AlleyBowerBird 剧情涂鸦目录。本轮不改媒体格式、不删除内容、不改地图清单。修改的是贴图派生尺寸上限，导入的原始像素仍在资源内。

临时贴图备份已清理。619 项设置均已在新 Unreal 进程重新加载验证。工作区构建输入对比确认本轮只改动这 619 个环境资源。

脚本：

- `Scripts/Packaging/limit_environment_textures.py`：按上一成品清单筛选环境贴图，默认审计，设置 `VTG_APPLY_ENV_2K=1` 才保存。
- `Scripts/Packaging/verify_environment_2k.py`：重新加载检查已保存上限。
- `Scripts/Packaging/compare_environment_cook.py`：对比新旧 IoStore 内这 619 个资源的实际压缩字节数。

完整构建日志与逐资源检查结果保存在 `Saved/Logs/Vertigo_2026-11-26_Environment2K-BuildCookRun.log` 和 `Saved/QA/Environment2K-*`，不随游戏发布。

## 成品与体积

启动文件：`Saved/ReleaseCandidates/Vertigo_2026-11-26_Environment2K/Windows/Vertigo.exe`。

Windows Development 完整编译 / Cook / Stage / Archive 成功。共 1,697 个文件，7,025,747,348 字节（6.54 GiB）；上一版为 9,560,793,051 字节（8.90 GiB），减少 2,535,045,703 字节（2.36 GiB），即 26.52%。媒体原始 PNG 完整保留，未改变其格式、清晰度或帧数。

619 个调整过的资源在 IoStore 中合计从 3,492,751,635 字节降为 959,771,679 字节。616 个资源的实际压缩体积下降；3 张非标准尺寸隧道贴图的编码体积略增，已计入净节省量。逐资源结果见 `Environment2K-CookedSizeComparison.csv`。

## 验证

- 619 个 Maximum Texture Size 设置均在独立编辑器进程重新加载验证。
- Cook 开始到结束的输入快照无差异，构建输入保留用户已有工作区修改。
- 15 张地图与 13 项关键运行时资源检查通过。
- 8 组媒体共 1,239 张 PNG 文件名及 SHA256 均匹配。
- 成品 EXE 与工作区编译产物 SHA256 相同。
- 实际 PAK / IoStore 和外部文件检查没有开发日志、Markdown、PDB、开发脚本或 Codex / Claude / Git 目录。
- 交付目录没有预置玩家 Saved；运行验证使用独立 UserDir。
- 成品启动验证：8 个 cooked ImgMediaSource 均解码并推进播放时间，媒体 URL 全部指向本次 Environment2K 成品目录。
- 字幕运行检查通过，截图人工确认英文和中文均显示，UI 字体清晰。截图位于 `Saved/QA/Environment2K-Subtitles-User/Saved/Screenshots/Windows/Packaged_Subtitles.png`。
- 本轮未重新完整通关、逐帧审阅所有过场或验收音频；运行检查使用 `-nosound`。
