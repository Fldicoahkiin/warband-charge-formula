<#
.SYNOPSIS
  录制演示镜头：运行 film.lua 并同时录屏、录音，得到同名的 .mp4、.wav、.film 和 .log。
.DESCRIPTION
  画面用 ffmpeg 的 gdigrab 录主显示器，声音用 loopback.exe 录系统混音（先按 demo/README.md 编译）。
  录制从启动游戏开始，开头包含菜单；.film 里的时间与录像差一个常数，由 demo/render 按画面对齐。
.EXAMPLE
  .\demo\recorder\record.ps1 -GameDir 'D:\Games\MountBlade Warband' -Out D:\footage
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $GameDir,
    [Parameter(Mandatory)] [string] $Out,
    [string] $Name = 'film',
    [int] $Seconds = 420,
    [string] $BinDir,
    # 录屏的范围：宽、高、左、上，单位像素。叠加层按 1920×1080、不缩放的画面计算投影，屏幕更大时取游戏画面正中的一块
    [int[]] $Region = @(1920, 1080, 0, 0)
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$root = Split-Path (Split-Path $here -Parent) -Parent
$ffmpeg = (Get-Command ffmpeg).Source
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path
if (Get-Process mb_warband* -ErrorAction SilentlyContinue) { throw '战团正在运行，先退出。' }

$screen = Start-Process $ffmpeg -PassThru -WindowStyle Hidden -ArgumentList '-y', '-v', 'error', '-f', 'gdigrab', '-framerate', 60, '-draw_mouse', 0,
    '-offset_x', $Region[2], '-offset_y', $Region[3], '-video_size', "$($Region[0])x$($Region[1])", '-i', 'desktop', '-t', $Seconds,
    '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '17', '-pix_fmt', 'yuv420p', "`"$Out\$Name.mp4`""
$sound = if (Test-Path "$here\loopback.exe") { Start-Process "$here\loopback.exe" -PassThru -WindowStyle Hidden -ArgumentList $Seconds, "`"$Out\$Name.wav`"" }
else { Write-Warning '没有 loopback.exe，不录声音。先编译 loopback.c。' }

$done = $false
try {
    $options = @{ GameDir = $GameDir; Scenario = 'film'; ScenarioFile = "$here\film.lua"; FormulaFile = "$here\formulas.ini"; Seconds = $Seconds; Scene = 6; Region = 5; Hour = 13 }  # 沙漠，没有树挡镜头
    if ($BinDir) { $options.BinDir = $BinDir }
    & "$root\tests\e2e\run.ps1" @options
    $status = $LASTEXITCODE
    Copy-Item (Join-Path $GameDir 'Modules\charge_formula_e2e\lua\film.txt') "$Out\$Name.film"
    Copy-Item (Join-Path $GameDir 'charge_formula.log') "$Out\$Name.log"
    $done = $true
}
finally {
    # 正常结束时等录像写完；中途出错就停掉自己启动的录制
    foreach ($p in $screen, $sound) { if ($p -and -not $p.HasExited) { if ($done) { $p.WaitForExit() } else { Stop-Process -Id $p.Id -Force } } }
}
exit $status
