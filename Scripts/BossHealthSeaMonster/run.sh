#!/bin/sh
# ASSIGN=1 sh run.sh  -> also assign to the boss
cd "$(dirname "$0")"
# rebuild the generated master from nothing: in place, its parameter defaults would stay one build behind
rm -f ../../Content/Widget/BossHealthBar/M_BossHealth_SeaMonster.uasset
"G:/Epic/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "G:/Epic/Unreal projects/VertigoGit/Vertigo.uproject" -run=pythonscript -script="G:/Epic/Unreal projects/VertigoGit/Scripts/BossHealthSeaMonster/apply.py" -EnablePlugins=PythonScriptPlugin -AllowCommandletRendering -RenderOffscreen "-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False" -unattended -nosplash -nopause -nosound -stdout > Shots/run.log 2>&1
cat Shots/result.txt; echo
powershell.exe -NoProfile -ExecutionPolicy Bypass -File compare.ps1
