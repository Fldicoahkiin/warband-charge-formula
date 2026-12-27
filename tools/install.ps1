<#
.SYNOPSIS
  把坐骑冲撞公式装进一份战团目录，或用 -Uninstall 还原。
.DESCRIPTION
  目录里有哪个程序就装哪一套：原版 mb_warband.exe、WSE2 的 mb_warband_wse2.exe 与 mb_warband_wse2_x64.exe。
  重复运行等于更新，已有的 charge_formula.ini 会保留。
.EXAMPLE
  .\tools\install.ps1 -GameDir 'D:\Games\MountBlade Warband'
.EXAMPLE
  .\tools\install.ps1 -GameDir 'D:\Games\MountBlade Warband' -Uninstall
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $GameDir,
    # 自己编译的 DLL 所在的文件夹，默认用 dist，没有时用 build
    [string] $BinDir,
    [switch] $Uninstall
)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
$targets = @(@(
    @{ Exe = 'mb_warband.exe'; Fmod = 'fmodex'; Arch = 'x86' }
    @{ Exe = 'mb_warband_wse2.exe'; Fmod = 'fmodex_wse2'; Arch = 'x86' }
    @{ Exe = 'mb_warband_wse2_x64.exe'; Fmod = 'fmodex64'; Arch = 'x64' }
) | Where-Object { (Test-Path -LiteralPath "$GameDir\$($_.Exe)") -and (Test-Path -LiteralPath "$GameDir\$($_.Fmod).dll") })
if (-not $targets) { throw "$GameDir 里没有战团程序，请选 mb_warband.exe 所在的文件夹。No Warband program here; choose the folder with mb_warband.exe." }

$running = Get-Process mb_warband* -ErrorAction SilentlyContinue | Where-Object { $_.Path -and (Split-Path $_.Path) -eq (Resolve-Path -LiteralPath $GameDir).Path.TrimEnd('\') }
if ($running) { throw '战团正在运行，先退出游戏。Warband is running; close it first.' }

# 代理 DLL 的导出项写着「转发到 …_original」，以此与游戏自带的 fmod 区分。
function Test-Proxy([string] $Path) {
    [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($Path)).Contains('_original.FMOD_System_Create')
}

function Get-Built([string] $Arch, [string] $File) {
    $folders = if ($BinDir) { "$BinDir\$Arch", "$BinDir\$Arch\Release" } else { "$root\dist\$Arch", "$root\build\$Arch\Release" }
    $found = $folders | ForEach-Object { "$_\$File" } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (-not $found) { throw "找不到 $Arch 版的 $File，请解压完整的压缩包，或先构建。$File ($Arch) is missing; unpack the whole archive or build it first." }
    $found
}

$ini = "$GameDir\charge_formula.ini"
foreach ($t in $targets) {
    $fmod = "$GameDir\$($t.Fmod).dll"
    $original = "$GameDir\$($t.Fmod)_original.dll"
    $plugin = "charge_formula_$($t.Arch).dll"
    $isProxy = Test-Proxy $fmod

    if ($Uninstall) {
        if ($isProxy) {
            if (-not (Test-Path -LiteralPath $original)) { throw "缺少 $original，无法还原。用 Steam 的「验证游戏文件完整性」或重装 WSE2 取回 $($t.Fmod).dll。The original fmod is missing; restore $($t.Fmod).dll with Steam (verify integrity) or by reinstalling WSE2." }
            Remove-Item -LiteralPath $fmod
            Move-Item -LiteralPath $original $fmod
        }
        elseif (Test-Path -LiteralPath $original) { Remove-Item -LiteralPath $original }
        if (Test-Path -LiteralPath "$GameDir\$plugin") { Remove-Item -LiteralPath "$GameDir\$plugin" }
        Write-Host "已还原 / restored: $($t.Exe)"
        continue
    }

    # 先确认两个文件都在，再动游戏目录
    $newPlugin = Get-Built $t.Arch $plugin
    $newProxy = Get-Built $t.Arch "$($t.Fmod).dll"
    # 游戏更新会放回原版 fmod，这时以新的为准
    if (-not $isProxy) { Copy-Item -LiteralPath $fmod $original -Force }
    elseif (-not (Test-Path -LiteralPath $original)) { throw "缺少 $original。用 Steam 的「验证游戏文件完整性」或重装 WSE2 取回 $($t.Fmod).dll 后再安装。The original fmod is missing; restore $($t.Fmod).dll with Steam (verify integrity) or by reinstalling WSE2, then install again." }
    Copy-Item -LiteralPath $newPlugin "$GameDir\$plugin" -Force
    Copy-Item -LiteralPath $newProxy $fmod -Force
    Write-Host "已安装 / installed: $($t.Exe)"
}

$shipped = "$root\config\charge_formula.ini"
if ($Uninstall) {
    if (Test-Path -LiteralPath "$GameDir\charge_formula.log") { Remove-Item -LiteralPath "$GameDir\charge_formula.log" }
    if (Test-Path -LiteralPath $ini) {
        if ((Get-FileHash -LiteralPath $ini).Hash -eq (Get-FileHash -LiteralPath $shipped).Hash) { Remove-Item -LiteralPath $ini }
        else { Write-Host "保留了你改过的配置 / kept your settings: $ini" }
    }
}
elseif (Test-Path -LiteralPath $ini) { Write-Host "保留了已有的配置 / kept your settings: $ini" }
else {
    Copy-Item -LiteralPath $shipped $ini
    Write-Host "在这里改公式 / edit your formula here: $ini"
}
