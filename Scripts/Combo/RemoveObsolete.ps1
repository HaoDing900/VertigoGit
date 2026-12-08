# Combo v2: delete the source files it retired (see Docs/Combat/Decisions.zh-CN.md, section 7).
# They are left as one-line stubs so the project compiles even before this runs.
$Root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$Files = @(
  "Source/Vertigo/Private/Combat/VTGDamageable.cpp",
  "Source/Vertigo/Public/Combat/VTGAttackData.h",
  "Source/VertigoEditor/Private/VTGRepairMeleeCommandlet.cpp",
  "Source/VertigoEditor/Private/VTGRepairMeleeCommandlet.h",
  "Source/VertigoEditor/Private/VTGAttackFacingCommandlet.cpp",
  "Source/VertigoEditor/Private/VTGAttackFacingCommandlet.h"
)
foreach ($File in $Files) {
  $Path = Join-Path $Root $File
  if (Test-Path $Path) { git -C $Root rm -q --cached -- $File 2>$null; Remove-Item $Path; Write-Host "removed $File" }
}
