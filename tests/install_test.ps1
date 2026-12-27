<#
.SYNOPSIS
  安装测试：在临时目录里摆出一份假的游戏目录，检查安装、更新和卸载。不需要游戏。
.DESCRIPTION
  返回 0 表示全部通过。
#>
[CmdletBinding()]
param([string] $BinDir)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
$game = Join-Path ([IO.Path]::GetTempPath()) ('charge-formula-' + [guid]::NewGuid().ToString('n'))
$options = @{ GameDir = $game }
if ($BinDir) { $options.BinDir = $BinDir }
$failed = 0
function Check([bool] $Ok, [string] $What) {
    if ($Ok) { Write-Host "ok   $What" } else { Write-Host "FAIL $What"; $script:failed++ }
}
function Install { & "$root\tools\install.ps1" @options 6>$null }
function Uninstall { & "$root\tools\install.ps1" @options -Uninstall 6>$null }
function Read-Text([string] $Name) { [IO.File]::ReadAllText("$game\$Name") }
function Test-InstallFails {
    try { Install; $false } catch { $true }
}

$programs = @{ 'mb_warband.exe' = 'fmodex.dll'; 'mb_warband_wse2.exe' = 'fmodex_wse2.dll'; 'mb_warband_wse2_x64.exe' = 'fmodex64.dll' }
New-Item -ItemType Directory $game | Out-Null
try {
    Check (Test-InstallFails) '空文件夹被拒绝'

    foreach ($exe in $programs.Keys) {
        [IO.File]::WriteAllText("$game\$exe", 'program')
        [IO.File]::WriteAllText("$game\$($programs[$exe])", "original $($programs[$exe])")
    }
    $before = Get-ChildItem $game | Sort-Object Name | ForEach-Object { "$($_.Name) $((Get-FileHash $_.FullName).Hash)" }

    Install
    foreach ($fmod in $programs.Values) {
        $kept = $fmod.Replace('.dll', '_original.dll')
        Check ((Read-Text $kept) -eq "original $fmod") "$fmod 改名保留"
        Check ((Read-Text $fmod).Contains('_original.FMOD_System_Create')) "$fmod 换成代理"
    }
    Check ((Test-Path "$game\charge_formula_x64.dll") -and (Test-Path "$game\charge_formula_x86.dll")) '两种架构的插件都装上'
    Check ((Read-Text 'charge_formula.ini').Contains('use = vanilla')) '放入默认配置'

    [IO.File]::WriteAllText("$game\charge_formula.ini", 'mine')
    Install
    Check ((Read-Text 'charge_formula.ini') -eq 'mine') '重复安装保留改过的配置'
    Check ((Read-Text 'fmodex64_original.dll') -eq 'original fmodex64.dll') '重复安装不把代理当成原版'

    [IO.File]::WriteAllText("$game\fmodex64.dll", 'newer fmodex64.dll')
    Install
    Check ((Read-Text 'fmodex64_original.dll') -eq 'newer fmodex64.dll') '游戏更新后以新的 fmod 为准'

    [IO.File]::WriteAllText("$game\fmodex64.dll", 'original fmodex64.dll')
    Uninstall
    Check ((Read-Text 'charge_formula.ini') -eq 'mine') '卸载保留改过的配置'
    Copy-Item "$root\config\charge_formula.ini" "$game\charge_formula.ini"
    Install
    Uninstall
    $after = Get-ChildItem $game | Sort-Object Name | ForEach-Object { "$($_.Name) $((Get-FileHash $_.FullName).Hash)" }
    Check (-not (Compare-Object $before $after)) '卸载后与安装前逐字节相同'

    Install
    Remove-Item "$game\fmodex64_original.dll"
    Check (Test-InstallFails) '原版 fmod 丢失时拒绝继续'
}
finally { Remove-Item -LiteralPath $game -Recurse -Force }
Write-Host "$failed failures"
exit [int] ($failed -gt 0)
