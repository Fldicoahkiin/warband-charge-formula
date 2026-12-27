# 战团坐骑冲撞公式

**中文** · [English](README.en.md) · [演示视频](https://www.bilibili.com/video/BV1Sk2JzME8a/) · [公式参考](docs/formula.md) · [给 AI 的说明](AGENTS.md)

《骑马与砍杀：战团》里，坐骑撞倒一个人会掉速，掉多少由引擎写死：**只看冲撞和骑术，不看速度，最多保留 70%**。这个插件把它换成你自己写的公式，冲撞、相对速度、骑术都可以用。

```ini
; charge_formula.ini
[settings]
use = energy

; 撞倒一个人消耗固定的动能：冲得越快、坐骑越重，掉速越少；太慢就撞不穿
[formula energy]
cost   = 500
energy = charge * speed ^ 2
keep   = energy > cost ? sqrt(1 - cost / energy) : 0
```

保存后下一次撞击就生效，不用重启游戏。

![同一匹战马全速撞过一列步兵：左边原版公式，速度一路往下掉；右边用上面的公式，撞倒的人差不多，速度基本保持](docs/assets/compare.webp)

上面是[演示视频](https://www.bilibili.com/video/BV1Sk2JzME8a/)的开头，原片可以在[发布页](https://github.com/Fldicoahkiin/warband-charge-formula/releases)下载。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/keep-zh-dark.svg">
  <img alt="两种公式下，保留比例随相对速度的变化。原版是水平线，energy 随速度上升" src="docs/assets/keep-zh-light.svg" width="100%">
</picture>

- 支持**原版 1.174** 和 **WSE2**（32 位、64 位），所有模组通用，不需要改模组文件。
- 只在单机生效，联机时自动不介入。
- 不修改游戏程序，卸载后和安装前完全一样。

<a id="安装"></a>
## 安装

1. 从[发布页](https://github.com/Fldicoahkiin/warband-charge-formula/releases)下载压缩包并解压。
2. 把战团的游戏文件夹（`mb_warband.exe` 所在的那个）拖到 `install.cmd` 上。
3. 打开游戏文件夹里的 `charge_formula.ini`，把 `use = vanilla` 改成 `use = energy`，保存。
4. 进游戏骑马撞人。

默认的 `vanilla` 和原版完全相同，所以第 3 步之前感觉不到变化。自带四个公式：

| 名字 | 效果 |
|---|---|
| `vanilla` | 原版算法 |
| `linear` | 冲撞每 1 点多保留 1%，速度每 1 m/s 多保留 4%，最容易改 |
| `energy` | 速度不够撞不穿，够快就一路撞过去 |
| `heavy_cavalry` | 同 `energy`，并且冲撞 20 以上的重马不会人立急停 |

没有效果时看游戏文件夹里的 `charge_formula.log`，对照[排错](#排错)。

<a id="写公式"></a>
## 写自己的公式

公式要算出 `keep`：撞倒一个人之后，坐骑保留多少速度，0 是当场停下，1 是一点不减。

| 变量 | 含义 | 常见值 |
|---|---|---|
| `charge` | 坐骑面板上的冲撞，含前缀加成 | 原版 8～36 |
| `speed` | 坐骑和对方的相对速度，m/s。迎面跑来的更大，逃跑的更小 | 2～13 |
| `riding` | 骑手的骑术 | 0～10 |
| `horse_speed` `victim_speed` | 双方各自的速度，m/s | |
| `vanilla` | 原版公式的结果 | 0～0.7 |

可以用四则运算、乘方、比较、`条件 ? a : b`，以及 `min` `max` `clamp` `lerp` `sqrt` 等函数，也可以分几行写。几个例子：

```ini
keep = clamp(0.25 + 0.014 * charge + 0.014 * riding, 0, 0.9)   ; 原版，上限放宽到 90%
keep = charge / (charge + 12)                                  ; 按质量分配动量
keep = speed < 5 ? 0.2 : vanilla                               ; 慢跑时很难挤过人群
```

还可以给出第二个结果 `rear`，它管引擎的另一条规则：一次撞击掉速超过 5.2 m/s、并且剩下不到 4.1 m/s，坐骑就人立停住。写 `rear = 0` 关掉它，速度就完全听公式的。

完整的语法和更多配方见[公式参考](docs/formula.md)。

调公式时把 `log_hits` 改成 `1`，每次撞击的全部数值会写进日志：

```text
hit horse=58290108 charge=32 speed=7.04503 horse_speed=7.04503 victim_speed=0 riding=5 has_rider=1 vanilla=0.7 -> keep=0.7 rear=1
```

<a id="支持的版本"></a>
## 支持的版本

| 程序 | 实测 |
|---|---|
| 原版 `mb_warband.exe` | 1.174 |
| WSE2 64 位 `mb_warband_wse2_x64.exe` | 1.1.4.6、1.1.5.0、1.1.5.7、1.1.5.8、1.1.5.9 |
| WSE2 32 位 `mb_warband_wse2.exe` | 1.1.1.8、1.1.4.6、1.1.5.0、1.1.5.7、1.1.5.8、1.1.5.9 |

插件启动时在程序里查找公式，不依赖版本号，WSE2 的新版本通常可以直接使用。找不到时什么都不改，日志里会写明。

<a id="原理"></a>
## 原理

坐骑撞到敌兵时，引擎先算出「完全被挡住」之后的速度，再按一个系数在原速度和它之间取值。插件启动时在内存里找到算出这个系数的位置，插入一次回调，把系数换成你的公式的结果。撞倒的人不再参与碰撞，所以每人只算一次，结果和帧率无关。

加载靠代理 DLL：战团本来就会加载声音库 fmod，安装时把它换成同名的代理，代理把声音函数全部转给改名保留的原版，并带起插件。

引擎的完整处理过程、定位方法、方案取舍和扩展方法见[设计说明](docs/design.md)。

<a id="排错"></a>
## 排错

| 现象 | 处理 |
|---|---|
| 没有 `charge_formula.log` | 插件没有加载，或者游戏文件夹不允许写入。重新运行 `install.cmd`；WSE2 更新会放回自带的 fmod，更新后要重装 |
| `this program is not supported` | 这个版本的程序里找不到公式，游戏按原样运行。请带上日志和版本号提 issue |
| `charge_formula.ini: line …` | 公式写错了，按提示的行和列修改。修好之前用上一次正确的公式 |
| `charge_formula.ini was not found` | 配置文件不在游戏文件夹里，从压缩包的 `config` 复制一份 |
| 坐骑还没撞上人就突然停住 | 被长矛一类的长柄武器刺中了。这是引擎的另一条规则，不受公式影响 |
| 启动时提示缺少 `charge_formula_x64.dll`、`fmodex.dll` 等文件 | 手动删文件时没有把 fmod 还原。重新安装，或运行卸载 |

**卸载**：在解压出的文件夹里打开终端，运行

```bat
.\install.cmd "D:\Games\MountBlade Warband" -Uninstall
```

改过的 `charge_formula.ini` 会留下，不需要时自己删掉。也可以手动还原：删掉 `fmodex.dll`、`fmodex_wse2.dll`、`fmodex64.dll`，把对应的 `*_original.dll` 改回原名，再删掉 `charge_formula` 开头的文件。

<a id="和其他模组一起用"></a>
## 和其他模组一起用

- 模组改了坐骑的冲撞属性，公式直接读到改后的值。
- 可以和[载具物理](https://github.com/Fldicoahkiin/warband-vehicle-physics)装在同一个游戏里，两者占用的 DLL 不同。
- 随模组发放时，附上整个压缩包，并把里面的 `config\charge_formula.ini` 换成你写好的。玩家已经有 `charge_formula.ini` 时，安装不会覆盖它，请提醒他们先删掉旧的。

<a id="从源码构建"></a>
## 从源码构建

需要 Visual Studio 2022 和 CMake 3.24 以上，没有其他依赖：

```bash
cmake --preset win-x64
cmake --build --preset win-x64
ctest --preset win-x64
```

32 位把 `win-x64` 换成 `win-x86`。公式、配置和定位部分在 macOS 与 Linux 上也能编译和测试，见[开发说明](docs/development.md)。

<a id="文档"></a>
## 文档

| 文档 | 内容 |
|---|---|
| [公式参考](docs/formula.md) | 语法、变量、函数、配方、报错 |
| [设计说明](docs/design.md) | 引擎的处理过程、定位与插入、取舍、怎样扩展 |
| [开发说明](docs/development.md) | 构建、测试、目录结构、发布 |
| [参考资料](docs/references.md) | 外部来源和各自支撑的内容 |

<a id="许可证"></a>
## 许可证

[MIT](LICENSE)。仓库不含游戏、WSE2 或 fmod 的文件，与 TaleWorlds、WSE2 作者没有关联。
