@echo off
setlocal
rem Combat: cleanup, build, inspect, apply + combo test, hit tests, registry. Log: Saved\VTGCombo\RunAll.log
cd /d "%~dp0..\.."
set "ROOT=%CD%"
set "UE=G:\Epic\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "BUILD=G:\Epic\UE_5.3\Engine\Build\BatchFiles\Build.bat"
set "PROJ=%ROOT%\Vertigo.uproject"
set "LOG=%ROOT%\Saved\VTGCombo\RunAll.log"
if not exist "%ROOT%\Saved\VTGCombo" mkdir "%ROOT%\Saved\VTGCombo"
echo [%date% %time%] start > "%LOG%"

tasklist /FI "IMAGENAME eq UnrealEditor.exe" | find /I "UnrealEditor.exe" >nul
if not errorlevel 1 (
  echo STOP: the Unreal editor is open. Close it and run again. >> "%LOG%"
  echo STOP: the Unreal editor is open. Close it and run again.
  pause
  exit /b 1
)

echo === 1 cleanup >> "%LOG%"
powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\Scripts\Combo\RemoveObsolete.ps1" >> "%LOG%" 2>&1

echo === 2 build >> "%LOG%"
call "%BUILD%" VertigoEditor Win64 Development -Project="%PROJ%" -WaitMutex >> "%LOG%" 2>&1
echo build exit=%ERRORLEVEL% >> "%LOG%"
if errorlevel 1 goto done

echo === 3 inspect >> "%LOG%"
"%UE%" "%PROJ%" -run=VTGCombo -Inspect -unattended -nopause -nosplash -NullRHI > "%ROOT%\Saved\VTGCombo\Inspect.log" 2>&1
echo inspect exit=%ERRORLEVEL% >> "%LOG%"

echo === 4 apply %VTG_APPLY_ARGS% + test >> "%LOG%"
"%UE%" "%PROJ%" -run=VTGCombo -Apply %VTG_APPLY_ARGS% -Test -unattended -nopause -nosplash -NullRHI > "%ROOT%\Saved\VTGCombo\Apply.log" 2>&1
echo apply exit=%ERRORLEVEL% >> "%LOG%"
findstr /C:"COMBO" "%ROOT%\Saved\VTGCombo\Apply.log" >> "%LOG%"

echo === 4b hit reaction tests (egg, stage1) >> "%LOG%"
"%UE%" "%PROJ%" -run=VTGEggCharge -unattended -nopause -nosplash -NullRHI > "%ROOT%\Saved\VTGCombo\Egg.log" 2>&1
echo egg exit=%ERRORLEVEL% >> "%LOG%"
findstr /C:"EGG TEST FAIL" /C:"EGG TEST failures" /C:"table" /C:"normal = " "%ROOT%\Saved\VTGCombo\Egg.log" >> "%LOG%"
"%UE%" "%PROJ%" -run=VTGCombatStage1 -Tests -unattended -nopause -nosplash -NullRHI > "%ROOT%\Saved\VTGCombo\Stage1.log" 2>&1
echo stage1 exit=%ERRORLEVEL% >> "%LOG%"
findstr /C:"FAIL" /C:"failures" "%ROOT%\Saved\VTGCombo\Stage1.log" >> "%LOG%"

echo === 5 registry >> "%LOG%"
"%UE%" "%PROJ%" -run=VTGCombatRegistry -unattended -nopause -nosplash -NullRHI > "%ROOT%\Saved\VTGCombo\Registry.log" 2>&1
echo registry exit=%ERRORLEVEL% >> "%LOG%"

:done
echo [%date% %time%] DONE >> "%LOG%"
echo Finished. Log: %LOG%
