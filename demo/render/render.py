"""把录像和逐帧数据合成演示视频。

  python3 render.py stills <素材目录> <输出目录>    每个片段出一张静帧，用来检查排版
  python3 render.py video  <素材目录> <输出.mp4>

素材目录里有 film.mp4、film.wav、film.film、film.log，由 demo/recorder 录得。需要 ffmpeg、numpy、skia-python。
"""
import json
import math
import re
import subprocess
import sys
from pathlib import Path

import numpy as np
import skia

import cards
from draw import *
from film import Camera, Film
from shots import Card, Compare, Play, SEQUENCE, Study

W, H, FPS = 1920, 1080, 60
COLUMN_X, COLUMN_W = 1466, 430
AUDIO_LAG = 0.17
ZOOM = 1080 / 994  # 只取录像正中 1766×994 放大到整屏，裁掉右下角的血条
LANE_COLORS = [ORANGE, CYAN, GREEN, PINK]
# 静音后再解码，避免和游戏一起占满内存；编码参数保证各片段能直接拼接
INTERMEDIATE = ["-c:v", "libx264", "-preset", "veryfast", "-crf", "14"]
MASTER = ["-c:v", "libx264", "-preset", "medium", "-crf", "19"]


def canvas(pixels):
    return skia.Surface(pixels, colorType=skia.kBGRA_8888_ColorType, alphaType=skia.kPremul_AlphaType).getCanvas()


def align(film):
    """录像时间减数据时间。镜头切换在两边都看得见，取能让最多切换点对上的差值。"""
    saved = film.video.with_suffix(".offset")
    if saved.exists():
        return json.loads(saved.read_text())
    log = subprocess.run(["ffmpeg", "-v", "info", "-i", str(film.video), "-vf", "scale=320:-1,select='gt(scene,0.06)',showinfo", "-f", "null", "-"],
                         capture_output=True, text=True, stdin=subprocess.DEVNULL).stderr
    seen = np.array([float(t) for t in re.findall(r"pts_time:([\d.]+)", log)])
    cuts = np.array(film.cuts)
    best = max((sum(np.abs(seen - (c + d)).min() < 0.05 for c in cuts), -abs(d), d) for d in (seen[:, None] - cuts[None, :]).ravel())
    near = [seen[np.abs(seen - (c + best[2])).argmin()] - c for c in cuts if np.abs(seen - (c + best[2])).min() < 0.05]
    offset = float(np.median(near))
    print(f"{len(near)} / {len(cuts)} 个切换点对上，偏移 {offset:.3f} s", flush=True)
    if len(near) < max(3, len(cuts) // 2):
        sys.exit("录像和数据对不上")
    saved.write_text(json.dumps(offset))
    return offset


class Source:
    """按顺序解出一段录像，随取随给。慢放时同一帧会停留几步。"""

    def __init__(self, film, offset, shot, start, seconds):
        at = shot.start + offset + start
        self.first = math.ceil(at * FPS - 1e-6) / FPS - at + start  # 解出的第一帧的时刻
        self.process = subprocess.Popen(["ffmpeg", "-v", "quiet", "-ss", f"{at:.4f}", "-t", f"{seconds + 0.4:.3f}", "-i", str(film.video),
                                         "-vf", f"fps={FPS},crop=1766:994,scale={W}:{H}:flags=lanczos", "-f", "rawvideo", "-pix_fmt", "bgra", "-"], stdout=subprocess.PIPE, stdin=subprocess.DEVNULL)
        self.have, self.raw = -1, None

    def at(self, index):
        while self.have < index:
            data = self.process.stdout.read(W * H * 4)
            if len(data) < W * H * 4:
                break
            self.raw, self.have = data, self.have + 1
        if self.raw is None:
            raise RuntimeError("没有解出画面")
        image = np.frombuffer(self.raw, np.uint8).reshape(H, W, 4).copy()
        image[..., 3] = 255
        return image, self.first + self.have / FPS

    def close(self):
        self.process.stdout.close()
        self.process.terminate()
        self.process.wait()


def paragraph(cv, string, x, y, width, size=21, rgb=GREY, leading=31):
    for row in wrap(string, size, width):
        text(cv, row, x, y, size, rgb)
        y += leading
    return y


def heading(cv, title, body, tag, tone, alpha=1.0):
    rows = wrap(body, 21, COLUMN_W - 40)
    h = 104 + 31 * len(rows)
    panel(cv, COLUMN_X, 28, COLUMN_W, h, 0.72 * alpha)
    text(cv, tag, COLUMN_X + 20, 62, 18, tone, 500, alpha)
    text(cv, title, COLUMN_X + 20, 98, 28, WHITE, 600, alpha)
    paragraph(cv, body, COLUMN_X + 20, 134, COLUMN_W - 40)
    return 28 + h + 10


def study_window(shot):
    """慢放从第一次撞击前一点开始，到第二次撞击之后；多条路线时覆盖每条路线的第一次。"""
    firsts = {}
    for hit in sorted(shot.hits, key=lambda h: h.t):
        firsts.setdefault(hit.horse, hit.t)
    if len(shot.charge) > 1:
        return min(firsts.values()) - 0.28, max(firsts.values()) + 0.5
    times = sorted(h.t for h in shot.hits)
    last = times[1] if len(times) > 1 and times[1] - times[0] < 1.2 else times[0] + 0.35
    return times[0] - 0.3, last + 0.3


def compare_frame(clip, shots, images, now):
    """左右各取原画面中间 960 像素。"""
    out = np.empty((H, W, 4), np.uint8)
    out[:, :960], out[:, 960:] = images[0][:, 480:1440], images[1][:, 480:1440]
    cv = canvas(out)
    line(cv, ((960, 0), (960, H)), WHITE, 0.9, 3)
    w = 1200
    panel(cv, 960 - w / 2, 24, w, 112, 0.72)
    text(cv, clip.title, 960, 68, 32, WHITE, 600, align="c")
    text(cv, clip.happens, 960, 112, 21, GREY, align="c")
    for side, (shot, label) in enumerate(zip(shots, clip.labels)):
        tone, x = (BLUE, ORANGE)[side], 960 * side + 40
        horses = list(shot.charge)
        knocked = sum(h.t <= now for h in shot.hits)
        panel(cv, x, H - 238, 880, 206, 0.72)
        text(cv, label, x + 26, H - 192, 30, tone, 600)
        if len(horses) == 1:
            speed = shot.speed(horses[0], now)
            text(cv, "%.1f" % speed, x + 26, H - 122, 60, WHITE, 600)
            text(cv, "m/s", x + 36 + width_of("%.1f" % speed, 60, 600), H - 122, 24, GREY)
        else:
            speeds = [shot.speed(h, now) for h in horses]
            text(cv, "%.1f" % (sum(speeds) / len(speeds)), x + 26, H - 122, 60, WHITE, 600)
            text(cv, "m/s，平均", x + 36 + width_of("%.1f" % (sum(speeds) / len(speeds)), 60, 600), H - 122, 24, GREY)
        text(cv, "撞倒 %d 人" % knocked, x + 26, H - 66, 28, WHITE, 500)
        gx, gy, gw, gh = x + 330, H - 214, 520, 160
        times = np.arange(clip.start, clip.end, 1 / 30)
        top = 11.0
        px = lambda t: gx + gw * (t - clip.start) / (clip.end - clip.start)
        py = lambda v: gy + gh * (1 - min(v, top) / top)
        line(cv, ((gx, gy + gh), (gx + gw, gy + gh)), WHITE, 0.3, 1)
        for horse in horses:
            points = [(px(t), py(shot.speed(horse, t))) for t in times if t <= now]
            if len(points) > 1:
                path = skia.Path()
                path.addPoly([skia.Point(*p) for p in points], False)
                cv.drawPath(path, stroke(tone, 3 if len(horses) == 1 else 1.6, 1 if len(horses) == 1 else 0.6))
        text(cv, "坐骑的速度", gx + gw, gy + gh + 26, 17, DIM, align="r")
    return out


def label(cv, x, y, rows, rgb, placed):
    """一小块文字，第一行加粗。和 placed 里已有的重叠时往上挪。"""
    w = max(width_of(r, 19 if i else 22, 400 if i else 600) for i, r in enumerate(rows)) + 28
    h = 16 + 27 * len(rows)
    x, y = min(max(x - w / 2, 12), COLUMN_X - w - 12), max(y - h, 12)
    for left, top, right, bottom in sorted(placed, key=lambda r: -r[1]):
        if x < right and left < x + w and y < bottom and top < y + h:
            y = top - h - 6
    placed.append((x, y, x + w, y + h))
    panel(cv, x, y, w, h, 0.62, 8)
    for i, row in enumerate(rows):
        text(cv, row, x + 14, y + 28 + 27 * i, 19 if i else 22, GREY if i else rgb, 400 if i else 600)


def play_frame(clip, shot, image, now):
    heading(canvas(image), clip.title, clip.happens, "正常速度", GREEN)
    return image


def study_frame(clip, shot, image, shown, window, counts):
    cv = canvas(image)
    view, cast = shot.at(shown)
    camera = Camera(view, focal=793 * ZOOM)
    horses = list(shot.charge)
    colors = dict(zip(horses, LANE_COLORS))
    victims = {h.victim for h in shot.hits if h.t <= shown + 0.4}
    for horse in horses:
        body = cast[horse][1]
        base = body[:3] + [0, 0, 1.0]
        ahead = np.array([-math.sin(body[3]), math.cos(body[3]), 0])
        arrow(cv, camera.line(base + ahead * 1.3, base + ahead * (1.3 + shot.speed(horse, shown) * 0.22)), colors[horse], 0.95, 3.5)
    for number in victims:
        if number in cast and not any(h.victim == number and h.t <= shown for h in shot.hits):
            v = shot.velocity(number, shown)
            base = cast[number][1][:3] + [0, 0, 1.2]
            if np.linalg.norm(v) > 0.6:
                arrow(cv, camera.line(base, base + v * 0.22), YELLOW, 0.95, 3)
    placed = []
    for hit in shot.hits:
        age = shown - hit.t
        if 0 <= age < 0.42 and hit.log and hit.victim in cast:
            at = camera.point(cast[hit.victim][1][:3] + [0, 0, 2.3])
            if at:
                label(cv, at[0], at[1] - 10, ["公式给出 %.0f%%" % (100 * hit.log["keep"]), "%.1f → %.1f m/s" % (hit.before, hit.after)], colors[hit.horse], placed)

    y = heading(cv, clip.title, clip.explains, "%d / %d　慢放 %g 倍" % (*counts, clip.rate), YELLOW)
    single = len(horses) == 1
    for horse, name in zip(horses, clip.names):
        past = [h for h in shot.hits if h.horse == horse and h.t <= shown and h.log]
        rows = [("冲撞", "%d" % shot.charge[horse], ""), ("速度", "%.1f" % shot.speed(horse, shown), "m/s")]
        if past:
            log = past[-1].log
            rows.append(("撞击时的相对速度", "%.1f" % log["speed"], "m/s"))
            if single:
                rows.append(("骑术", "%d" % log["riding"], ""))
                rows.append(("原版会保留", "%.0f" % (100 * log["vanilla"]), "%"))
            rows.append(("公式给出", "%.0f" % (100 * log["keep"]), "%"))
        y += card(cv, COLUMN_X, y, COLUMN_W, name, colors[horse], rows) + 10
    if single and past and shot.formula == "energy":
        log = past[-1].log
        energy = log["charge"] * log["speed"] ** 2
        panel(cv, COLUMN_X, y, COLUMN_W, 104, 0.72)
        text(cv, "能量 = %d × %.1f² = %.0f" % (log["charge"], log["speed"], energy), COLUMN_X + 20, y + 40, 20, WHITE)
        text(cv, "√(1 − 500 / %.0f) = %.2f" % (energy, log["keep"]) if energy > 500 else "不足 500，保留 0", COLUMN_X + 20, y + 78, 20, WHITE)
        y += 114
    if y < H - 200:
        times = np.arange(window[0], window[1], 1 / 90)
        series = [(colors[h], [(t, shot.speed(h, t)) for t in times]) for h in horses]
        graph(cv, COLUMN_X, H - 198, COLUMN_W, 170, "速度", "m/s", series if single else [(c, p) for c, p in series], shown, window, (0, 11), fmt="%.1f" if single else "%.0f")
    return image


def plan(film):
    """给慢放片段算出时间范围，返回 (片段, 用到的镜头, 起点, 秒数)。"""
    out = []
    for clip in SEQUENCE:
        if isinstance(clip, Card):
            out.append((clip, [], 0, clip.seconds))
        elif isinstance(clip, Compare):
            out.append((clip, [film.shot(clip.left), film.shot(clip.right)], clip.start, clip.end - clip.start))
        elif isinstance(clip, Study) and clip.end <= clip.start:
            shot = film.shot(clip.shot)
            start, end = study_window(shot)
            out.append((clip, [shot], start, end - start))
        else:
            out.append((clip, [film.shot(clip.shot)], clip.start, clip.end - clip.start))
    return out


def frames(film, offset, entry, counts, only=None):
    clip, shots, start, seconds = entry
    if isinstance(clip, Card):
        for step in [round(only * seconds * FPS)] if only is not None else range(round(seconds * FPS)):
            image = np.zeros((H, W, 4), np.uint8)
            getattr(cards, clip.name)(canvas(image), step / FPS, seconds)
            yield image
        return
    sources = [Source(film, offset, shot, start, seconds) for shot in shots]
    total = round(seconds / clip.rate * FPS)
    try:
        for step in range(total):
            if only is not None and step != round(only * total):
                continue
            taken = [s.at(int(step / FPS * clip.rate * FPS + 1e-6)) for s in sources]
            shown = taken[0][1]
            if isinstance(clip, Compare):
                yield compare_frame(clip, shots, [t[0] for t in taken], shown)
            elif isinstance(clip, Study):
                yield study_frame(clip, shots[0], taken[0][0], shown, (start, start + seconds), counts)
            else:
                yield play_frame(clip, shots[0], taken[0][0], shown)
    finally:
        for s in sources:
            s.close()


def sound(film, offset, entry, path):
    clip, shots, start, seconds = entry
    length = seconds / getattr(clip, "rate", 1)
    if not shots:
        source, effects = ["-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo"], "anull"
    else:
        # 左右对照时只放右边的声音
        at = shots[-1].start + offset + start + AUDIO_LAG
        source = ["-ss", f"{at:.3f}", "-t", f"{seconds + 0.3:.3f}", "-i", str(film.sound)]
        slow = "" if clip.rate == 1 else f",atempo=0.5,atempo={clip.rate / 0.5:g}"
        effects = f"aresample=48000{slow},afade=t=in:d=0.04,afade=t=out:st={length - 0.05:.3f}:d=0.05,apad"
    subprocess.run(["ffmpeg", "-y", "-v", "error", *source, "-af", effects, "-t", f"{length:.5f}", "-ac", "2", str(path)], check=True, stdin=subprocess.DEVNULL)


def video(film, offset, out):
    work = Path(out).with_suffix("")
    work.mkdir(parents=True, exist_ok=True)
    entries, clock, chapters, parts = plan(film), 0.0, [], []
    studies = [e for e in entries if isinstance(e[0], Study)]
    for i, entry in enumerate(entries):
        clip = entry[0]
        picture, wav = work / f"{i:02d}.mkv", work / f"{i:02d}.wav"
        length = round(entry[3] / getattr(clip, "rate", 1) * FPS) / FPS
        # 已有的片段直接沿用，改了清单或画法后先删掉它们
        if not picture.exists():
            partial = picture.with_suffix(".part.mkv")
            encoder = subprocess.Popen(["ffmpeg", "-y", "-v", "error", "-f", "rawvideo", "-pix_fmt", "bgra", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-",
                                        *INTERMEDIATE, "-pix_fmt", "yuv420p", str(partial)], stdin=subprocess.PIPE)
            for image in frames(film, offset, entry, (studies.index(entry) + 1 if entry in studies else 0, len(studies))):
                encoder.stdin.write(image.tobytes())
            encoder.stdin.close()
            if encoder.wait():
                sys.exit(f"{picture} 编码失败")
            partial.rename(picture)
            print(picture.name, clip.title, flush=True)
        sound(film, offset, entry, wav)
        if clip.title and not isinstance(clip, Study):
            chapters.append("%d:%02d %s" % (clock // 60, clock % 60, clip.title))
        clock += length
        parts.append((picture, wav))
    for k, name in enumerate(("video", "audio")):
        (work / f"{name}.txt").write_text("".join(f"file '{p[k].resolve()}'\n" for p in parts))
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "concat", "-safe", "0", "-i", str(work / "video.txt"), "-f", "concat", "-safe", "0", "-i", str(work / "audio.txt"),
                    "-vf", f"fade=t=out:st={clock - 0.7:.3f}:d=0.7", "-af", "volume=12dB,alimiter=limit=0.9", *MASTER, "-pix_fmt", "yuv420p",
                    "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", str(out)], check=True, stdin=subprocess.DEVNULL)
    (work / "chapters.txt").write_text("\n".join(chapters) + "\n", encoding="utf-8")
    print("\n".join(chapters), "\n总长 %.1f s" % clock)


def stills(film, offset, out):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    entries = plan(film)
    studies = [e for e in entries if isinstance(e[0], Study)]
    for i, entry in enumerate(entries):
        for image in frames(film, offset, entry, (studies.index(entry) + 1 if entry in studies else 0, len(studies)), 0.6):
            skia.Image.fromarray(image, colorType=skia.kBGRA_8888_ColorType).save(str(out / f"{i:02d}.png"), skia.kPNG)


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in ("stills", "video"):
        sys.exit(__doc__)
    material = Film(sys.argv[2], "film")
    {"stills": stills, "video": video}[sys.argv[1]](material, align(material), sys.argv[3])
