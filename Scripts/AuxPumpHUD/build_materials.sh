#!/bin/sh
cd "$(dirname "$0")"
rm -f ../../Content/2DArt/UI/Combat/M_AuxPump_Trim.uasset ../../Content/2DArt/UI/Combat/M_AuxPump_Caustic.uasset
"G:/Epic/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "G:/Epic/Unreal projects/VertigoGit/Vertigo.uproject" -run=pythonscript -script="G:/Epic/Unreal projects/VertigoGit/Scripts/AuxPumpHUD/build_materials.py" -EnablePlugins=PythonScriptPlugin -AllowCommandletRendering -RenderOffscreen "-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False" -unattended -nosplash -nopause -nosound -stdout 2>&1 | grep -iE "error X|Failed to compile|LogPython: Error|\.usf"
cat build_materials.log; echo
