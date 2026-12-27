# 开发说明

- [构建](#构建)
- [测试](#测试)
- [目录结构](#目录结构)
- [发布](#发布)

<a id="构建"></a>
## 构建

游戏里用的 DLL 需要 Windows、Visual Studio 2022（C++ 桌面开发）和 CMake 3.24 以上：

```bash
cmake --preset win-x64
cmake --build --preset win-x64
```

```bash
cmake --preset win-x86
cmake --build --preset win-x86
```

产物在 `build/x64/Release` 和 `build/x86/Release`。警告按错误处理。

公式、配置、变量表和定位器不依赖 Windows，在 macOS 与 Linux 上用 `dev` 预设构建，自带内存和未定义行为检查：

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

<a id="测试"></a>
## 测试

| 测试 | 检查什么 | 怎样运行 |
|---|---|---|
| 单元测试 | 语法、报错位置、配置解析、自带公式与原版一致、定位器的各种失败情况；Windows 上还有跳板对寄存器和 x87 栈的保护 | `ctest --preset <预设>` |
| 定位检查 | 真实的游戏程序里能否找到公式 | `build/x64/Release/locate.exe <exe>...` |
| 安装测试 | 安装、重复安装、WSE2 更新后重装、卸载，文件逐字节还原 | `tests\install_test.ps1` |
| 实战测试 | 启动 WSE2，让骑兵换着马和公式撞人，读出撞击前后的速度，与公式应有的比例对照 | `tests\e2e\run.ps1 -GameDir <游戏目录>` |

实战测试会建一个测试模组 `charge_formula_e2e`，自动开新战役并进入战斗，每一轮改写一次配置文件，所以同时验证了不重启就生效。它占用屏幕、鼠标和键盘，要在桌面会话里运行，大约两分钟。默认测 64 位，32 位加 `-Arch x86`。

原版没有脚本接口，分两步测，配置里都要写 `log_hits = 1`：

1. **读数**：用 `vanilla` 公式打一场骑兵较多的自定义战斗，日志里每次撞击的 `keep` 应当等于引擎给出的 `vanilla`。
2. **效果**：换成固定比例的公式（例如 `keep = 0.5` 和 `rear = 0`），战斗中从游戏外面记录每匹马的速度，再与日志逐次对照：

```bat
build\x86\Release\watch.exe <进程号> 50 speeds.csv
python tests\watch_report.py speeds.csv charge_formula.log
```

<a id="目录结构"></a>
## 目录结构

```text
src/          插件，各文件的职责见设计说明
loader/       代理 DLL 和三张转发表
config/       默认的 charge_formula.ini
tools/        安装脚本、打包脚本、定位检查、转发表生成器
tests/        单元测试、安装测试
tests/e2e/    实战测试
demo/         演示视频的录制与合成
docs/         文档
```

转发表由游戏自带的 fmod 生成，换了 fmod 版本才需要重做：

```bash
python tools/gen_forwards.py loader/forwards_fmodex64.h fmodex64.dll
```

<a id="发布"></a>
## 发布

1. 改 `CMakeLists.txt`、`src/plugin.cpp` 和 `src/version.rc` 里的版本号。
2. 两种架构都构建并通过单元测试，在支持列表里的每个游戏版本上跑一遍实战测试。
3. 运行 `tools\package.ps1`，得到 `dist\charge_formula-<版本>.zip`。它只含本仓库的文件，不含游戏、WSE2 或 fmod 的文件。
4. 用这个压缩包在干净的游戏目录里安装一次，再上传到发布页。

WSE2 出新版时，先用 `locate` 检查两个程序。能找到就跑实战测试并更新 README 的支持列表，找不到时见[设计说明](design.md#怎样扩展)。
