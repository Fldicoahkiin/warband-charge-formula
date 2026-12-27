<#
.SYNOPSIS
  把两种架构的 DLL、安装脚本、默认配置和文档打成发布包 dist\charge_formula-<版本>.zip。
.DESCRIPTION
  先构建：cmake --build --preset win-x64 与 win-x86。包里只有本仓库的文件。
#>
[CmdletBinding()]
param([string] $BinDir)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
if (-not $BinDir) { $BinDir = "$root\build" }
$version = [regex]::Match([IO.File]::ReadAllText("$root\CMakeLists.txt"), 'VERSION (\d+\.\d+\.\d+) LANGUAGES').Groups[1].Value
$name = "charge_formula-$version"
$stage = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('n'))
$target = "$stage\$name"
$files = @{ x64 = 'charge_formula_x64.dll', 'fmodex64.dll'; x86 = 'charge_formula_x86.dll', 'fmodex_wse2.dll', 'fmodex.dll' }
try {
    foreach ($arch in $files.Keys) {
        New-Item -ItemType Directory "$target\dist\$arch" -Force | Out-Null
        foreach ($file in $files[$arch]) { Copy-Item "$BinDir\$arch\Release\$file" "$target\dist\$arch" }
    }
    foreach ($item in 'install.cmd', 'README.md', 'README.en.md', 'AGENTS.md', 'LICENSE', 'config', 'docs') { Copy-Item "$root\$item" $target -Recurse }
    New-Item -ItemType Directory "$target\tools" | Out-Null
    Copy-Item "$root\tools\install.ps1" "$target\tools"
    New-Item -ItemType Directory "$root\dist" -Force | Out-Null
    $zip = "$root\dist\$name.zip"
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip }
    Compress-Archive -Path $target -DestinationPath $zip
    Write-Host "已生成 $zip"
}
finally { if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force } }
