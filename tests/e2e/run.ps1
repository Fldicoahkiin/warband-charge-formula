<#
.SYNOPSIS
  实战测试：建一个测试模组，自动开新战役、进入战斗，让骑兵撞人并量出速度变化，与公式对照。
.DESCRIPTION
  从 -Module 复制出测试模组 charge_formula_e2e，把插件装进游戏目录再启动 WSE2。原模组不会被改动，
  结束后游戏目录里原有的 charge_formula.ini 会放回去。
  测试期间游戏占用屏幕、鼠标和键盘。需要桌面会话，不能在 SSH 或服务里运行。
  返回 0 表示全部通过，1 表示有失败，2 表示没有跑完。
.EXAMPLE
  .\tests\e2e\run.ps1 -GameDir 'D:\Games\MountBlade Warband'
.EXAMPLE
  .\tests\e2e\run.ps1 -GameDir 'D:\Games\MountBlade Warband' -Arch x86
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $GameDir,
    [string] $Module = 'Native',
    [ValidateSet('x64', 'x86')] [string] $Arch = 'x64',
    [string] $Scenario = 'formula',
    [string] $ScenarioFile,
    [string] $FormulaFile,
    [int] $Seconds = 420,
    # 战场的场景编号、地形类型、地形种子与时刻，默认是原版的平原、正午前
    [int] $Scene = 4,
    [int] $Region = 3,
    [int] $Seed = 1,
    [int] $Hour = 10,
    # 原版物品编号，进战场前给玩家穿上
    [int[]] $Outfit = @(),
    # 测试自己编译的 DLL 时传 .\build，默认用 dist 里的
    [string] $BinDir,
    # 主菜单「新游戏」的位置，占窗口宽、高的比例
    [double[]] $NewGameButton = @(0.144, 0.414)
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$root = Split-Path (Split-Path $here -Parent) -Parent
. "$here\input.ps1"

$lab = 'charge_formula_e2e'
$exe = Join-Path $GameDir $(if ($Arch -eq 'x64') { 'mb_warband_wse2_x64.exe' } else { 'mb_warband_wse2.exe' })
$source = Join-Path $GameDir "Modules\$Module"
$target = Join-Path $GameDir "Modules\$lab"
$lua = "$target\lua"
$log = "$lua\e2e.log"
$pluginLog = Join-Path $GameDir 'charge_formula.log'
$ini = Join-Path $GameDir 'charge_formula.ini'
if (-not $FormulaFile) { $FormulaFile = "$here\formulas.ini" }
if (-not (Test-Path -LiteralPath $exe)) { throw "找不到 $exe" }
if (-not (Test-Path -LiteralPath "$source\module.ini")) { throw "找不到模组 $source" }
if (Get-Process mb_warband* -ErrorAction SilentlyContinue) { throw '战团正在运行，先退出。' }

function Install-Lab {
    if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
    Copy-Item -LiteralPath $source $target -Recurse
    if (Test-Path -LiteralPath $lua) { Remove-Item -LiteralPath $lua -Recurse -Force }
    New-Item -ItemType Directory "$lua\msfiles" -Force | Out-Null
    $case = "return { scenario = `"$Scenario`", scene = $Scene, region = $Region, seed = $Seed, hour = $Hour, outfit = { $($Outfit -join ', ') }, party_template = 6, own = { { 44, 10 }, { 37, 10 } }, enemies = { { 37, 24 }, { 38, 12 } } }"
    [IO.File]::WriteAllText("$lua\e2e_case.lua", $case)
    Copy-Item "$here\driver.lua" "$lua\main.lua"
    Copy-Item $(if ($ScenarioFile) { $ScenarioFile } else { "$here\scenarios\$Scenario.lua" }) "$lua\e2e_scenario.lua"
    Copy-Item "$here\header_operations.py" "$lua\msfiles\header_operations.py"
    $options = @{ GameDir = $GameDir }
    if ($BinDir) { $options.BinDir = $BinDir }
    & "$root\tools\install.ps1" @options | Out-Null
}

# 游戏一直开着日志，要允许对方同时写。
function Read-Shared([string] $Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return '' }
    $stream = [IO.File]::Open($Path, 'Open', 'Read', 'ReadWrite')
    try { (New-Object IO.StreamReader($stream, [Text.Encoding]::UTF8)).ReadToEnd() } finally { $stream.Dispose() }
}

# 场景脚本请求换公式时，改写游戏目录里的配置，再告诉它换好了。
$script:answered = 0
$formulas = [IO.File]::ReadAllText($FormulaFile)
function Set-Formula([string] $Name) {
    [IO.File]::WriteAllText($ini, [regex]::Replace($formulas, '(?m)^use = .*$', "use = $Name"))
}
function Answer-Requests([string] $Text) {
    $last = [regex]::Matches($Text, 'E2E FORMULA (\d+) (\w+)') | Select-Object -Last 1
    if (-not $last -or [int] $last.Groups[1].Value -le $script:answered) { return }
    Set-Formula $last.Groups[2].Value
    Start-Sleep -Milliseconds 600   # 插件每半秒看一次文件
    $script:answered = [int] $last.Groups[1].Value
    [IO.File]::WriteAllText("$lua\e2e_formula.txt", "$script:answered")
}

# $Stall 大于 0 时，日志这么多秒没有新内容就算游戏停住。
function Wait-Log([string] $Pattern, [int] $Timeout, [int] $Stall = 0) {
    $until = (Get-Date).AddSeconds($Timeout)
    $size = -1; $grown = Get-Date
    while ((Get-Date) -lt $until) {
        $text = Read-Shared $log
        if ($text -match $Pattern) { return $true }
        if ($text -match 'E2E ERROR') { throw "脚本报错，见 $log" }
        if ($game.HasExited) { throw "游戏退出了，代码 $($game.ExitCode)" }
        Answer-Requests $text
        if ($text.Length -ne $size) { $size = $text.Length; $grown = Get-Date }
        elseif ($Stall -gt 0 -and ((Get-Date) - $grown).TotalSeconds -gt $Stall) { throw "日志 $Stall 秒没有新内容。" }
        Start-Sleep -Milliseconds 100
    }
    return $false
}

# 主菜单与对话按钮的位置，占窗口宽、高的比例。
$button = @{ NewGame = $NewGameButton; Continue = 0.333, 0.668; Dialog = 0.486, 0.656; Attack = 0.486, 0.859 }
function Press([string] $Name) { Send-GameClick $game $button[$Name][0] $button[$Name][1] }

function Enter-Battle {
    if (-not (Wait-Log 'E2E ready' 90)) { throw '游戏没有启动到主菜单' }
    Start-Sleep 6
    Set-GameFront $game
    Press NewGame; Start-Sleep 9
    for ($i = 0; $i -lt 8 -and -not (Wait-Log 'character creation skipped' 2); $i++) { Press Continue }
    # 大地图上按住空格让时间走动，遭遇才会触发
    for ($i = 0; $i -lt 6 -and -not (Wait-Log 'map ready' 3); $i++) { Send-GameKey $game 0x39 1500 }
    for ($i = 0; $i -lt 8 -and -not (Wait-Log 'E2E scenario' 6); $i++) {
        Press Dialog; Start-Sleep 2; Press Attack; Start-Sleep 2; Press Continue
    }
    if (-not (Wait-Log 'E2E scenario' 60)) { throw '没有进入战斗' }
}

$game = $null
$status = 2
$saved = if (Test-Path -LiteralPath $ini) { [IO.File]::ReadAllBytes($ini) }
try {
    Install-Lab
    Set-Formula 'vanilla'
    $settings = Join-Path ([IO.Path]::GetTempPath()) $lab
    New-Item -ItemType Directory -Force $settings | Out-Null
    [IO.File]::WriteAllText("$settings\rgl_config.ini", "[General]`r`nbFirstRun=false`r`n")
    $game = Start-Process $exe -WorkingDirectory $GameDir -PassThru -ArgumentList "--module $lab --no-intro --config-path `"$settings\\`""
    Enter-Battle
    if (Wait-Log 'E2E RESULT \d+ passed' $Seconds 60) {
        $result = [regex]::Match((Read-Shared $log), 'E2E RESULT (\d+) passed, (\d+) failed')
        $status = if ([int] $result.Groups[1].Value -gt 0 -and $result.Groups[2].Value -eq '0') { 0 } else { 1 }
    }
    # 原版公式算出的值要和引擎自己算的一致，说明冲撞和骑术读对了
    $text = Read-Shared $pluginLog
    if ($text -match 'ERROR|ini:') { Write-Warning '插件日志里有错误'; $status = 1 }
    $wrong = 0; $compared = 0; $use = ''
    foreach ($line in $text -split "`r?`n") {
        if ($line -match "using formula '(\w+)'") { $use = $Matches[1] }
        elseif ($use -eq 'vanilla' -and $line -match 'vanilla=(\S+) -> keep=(\S+)') {
            $compared++
            if ([Math]::Abs([double] $Matches[1] - [double] $Matches[2]) -gt 1e-5) { $wrong++ }
        }
    }
    Write-Host "原版公式与引擎对照：$compared 次，不一致 $wrong 次"
    if ($wrong -or ($Scenario -eq 'formula' -and -not $compared)) { $status = 1 }
}
catch { Write-Warning $_.Exception.Message }
finally {
    if ($game -and -not $game.HasExited) { Stop-Process -Id $game.Id -Force; $game.WaitForExit() }
    if ($saved) { [IO.File]::WriteAllBytes($ini, $saved) }
    $kept = Join-Path ([IO.Path]::GetTempPath()) $lab
    foreach ($file in $log, $pluginLog) { if (Test-Path -LiteralPath $file) { Copy-Item -LiteralPath $file "$kept\$Module-$Arch-$(Split-Path $file -Leaf)" -Force } }
    Write-Host "日志副本：$kept"
    (Read-Shared $log) -split "`r?`n" | Where-Object { $_ -match 'PASS|FAIL|ERROR|RESULT|field' } | ForEach-Object { Write-Host $_ }
    (Read-Shared $pluginLog) -split "`r?`n" | Where-Object { $_ -match 'charge_formula|ready|supported|ERROR' } | ForEach-Object { Write-Host $_ }
}
Write-Host ('{0}：{1} {2} {3}' -f @('通过', '失败', '没有跑完')[$status], $Module, $Arch, $Scenario)
exit $status
