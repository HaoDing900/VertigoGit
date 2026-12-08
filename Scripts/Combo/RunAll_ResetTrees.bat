@echo off
rem Same as RunAll, but rebuilds the combo trees from the specs in VTGComboCommandlet.cpp (window bars untouched).
set "VTG_APPLY_ARGS=-ResetTrees"
call "%~dp0RunAll.bat"
