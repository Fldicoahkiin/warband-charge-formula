# 演示视频

演示视频由两步做成：在游戏里录像，同时逐帧记下镜头、人马的位置和速度；再按记录把数值画到录像上。

## 录制

Windows 上需要 ffmpeg，游戏目录里有 WSE2 64 位。显示器至少 1920×1080，缩放 100% 时叠加层才对得上。

```bat
cl /utf-8 /O2 demo\recorder\loopback.c /Fe:demo\recorder\loopback.exe ole32.lib
powershell -File demo\recorder\record.ps1 -GameDir "D:\Games\MountBlade Warband" -Out D:\footage
```

得到四个文件：

| 文件 | 内容 |
|---|---|
| `film.mp4` | 整个屏幕的录像，开头包含菜单 |
| `film.wav` | 系统声音 |
| `film.film` | 每帧的镜头、人马位置和速度，以及每次撞击 |
| `film.log` | 插件日志，每次撞击的公式输入和结果 |

镜头写在 `demo/recorder/film.lua` 的 `shots` 表里：用哪个公式、哪些坐骑、步兵站在哪里、机位怎么走。

## 合成

需要 ffmpeg、Python、numpy 和 skia-python：

```bash
uv run --with skia-python --with numpy python demo/render/render.py stills <素材目录> build/stills
```

```bash
uv run --with skia-python --with numpy python demo/render/render.py video <素材目录> build/demo.mp4
```

剪辑顺序和说明文字在 `demo/render/shots.py`，文字卡在 `cards.py`。录像和逐帧数据的时间差由镜头切换点自动对齐，结果存在素材目录的 `film.offset`。改了画法后，删掉 `build/demo/` 里对应的片段再合成。
