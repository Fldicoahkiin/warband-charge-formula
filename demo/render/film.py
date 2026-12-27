"""读取录制器写出的 .film 逐帧数据和插件日志，并把世界坐标投影到录像画面。"""
import bisect
import re
from pathlib import Path

import numpy as np


class Film:
    def __init__(self, folder, name):
        folder = Path(folder)
        self.video = folder / f"{name}.mp4"
        self.sound = folder / f"{name}.wav"
        self.cuts, self.shots = [], []
        shot = None
        for line in open(folder / f"{name}.film", encoding="utf-8"):
            tag, *part = line.rstrip("\n").split("|")
            if tag == "C":
                self.cuts.append(float(part[0]))
            elif tag == "S":
                shot = Shot(float(part[0]), part[1], part[2])
                self.shots.append(shot)
            elif tag == "T":
                shot.charge[int(part[0])] = int(part[1])
            elif tag == "H":
                shot.hits.append(Hit(float(part[0]) - shot.start, int(part[1]), int(part[2])))
            elif tag == "F":
                shot.add_frame(float(part[0]) - shot.start, part[1:])
        for shot in self.shots:
            shot.finish()
        self._read_log(folder / f"{name}.log")

    def shot(self, name):
        return [s for s in self.shots if s.name == name][-1]

    def _read_log(self, path):
        """按时刻把插件日志里的每次撞击对应到镜头。两边的时钟差一个常数，取能让最多撞击对上的差值。"""
        rows = []
        for line in open(path, encoding="utf-8", errors="replace"):
            stamp = re.match(r"(\d+):(\d+):(\d+\.\d+) hit ", line)
            if stamp:
                time = (int(stamp[1]) * 60 + int(stamp[2])) * 60 + float(stamp[3])
                rows.append((time, {k: float(v) for k, v in re.findall(r"(\w+)=(\S+)", line[line.index("charge="):])}))
        hits = [(shot.start + hit.t, shot.charge[hit.horse], hit) for shot in self.shots for hit in shot.hits]
        times = np.array([time for time, _ in rows])
        score = lambda d: sum(np.abs(times - t - d).min() < 0.03 for t, _, _ in hits)
        offset = max((time - t for time in times for t, _, _ in hits[:12]), key=score)
        for t, charge, hit in hits:
            near = [(abs(time - t - offset), log) for time, log in rows if log["charge"] == charge and abs(time - t - offset) < 0.05]
            if near:
                hit.log = min(near, key=lambda item: (item[0] > 0.03, abs(item[1]["horse_speed"] - hit.before)))[1]
        print(f"{sum(h.log is not None for _, _, h in hits)} / {len(hits)} 次撞击在日志里找到", flush=True)
        # 其余的是骑手用武器打中的，或速度太低、公式没有参与的
        for shot in self.shots:
            shot.hits = [h for h in shot.hits if h.log]


class Hit:
    def __init__(self, t, horse, victim):
        self.t, self.horse, self.victim, self.log = t, horse, victim, None
        self.before = self.after = 0.0


class Shot:
    def __init__(self, start, name, formula):
        self.start, self.name, self.formula = start, name, formula
        self.charge, self.hits, self.times, self.cameras, self.casts = {}, [], [], [], []

    def add_frame(self, t, part):
        self.times.append(t)
        self.cameras.append(np.array([float(v) for v in part[0].split(",")]))
        cast = {}
        for item in part[1:]:
            number, kind, *values = item.split(",")
            cast[int(number)] = (kind, np.array([float(v) for v in values]))
        self.casts.append(cast)

    def finish(self):
        """在受击前后几帧里找落差最大的相邻两帧，作为撞击前后的速度。"""
        for hit in self.hits:
            i = bisect.bisect_left(self.times, hit.t)
            span = range(max(1, i - 3), min(len(self.times) - 1, i + 4))
            speeds = {k: self.casts[k][hit.horse][1][4] for k in range(span.start - 1, span.stop)}
            k = max(span, key=lambda k: speeds[k - 1] - speeds[k])
            hit.before, hit.after, hit.t = speeds[k - 1], speeds[k], self.times[k]

    def at(self, t):
        """t 时刻的镜头和人马，相邻两帧线性插值。"""
        i = min(max(bisect.bisect_right(self.times, t) - 1, 0), len(self.times) - 2)
        k = min(max((t - self.times[i]) / (self.times[i + 1] - self.times[i]), 0), 1)
        camera = self.cameras[i] * (1 - k) + self.cameras[i + 1] * k
        cast = {}
        for number, (kind, before) in self.casts[i].items():
            after = self.casts[i + 1].get(number, (kind, before))[1]
            moved = np.abs(after[:3] - before[:3]).max() < 1
            cast[number] = kind, before * (1 - k) + after * k if moved else before
        return camera, cast

    def speed(self, horse, t):
        i = min(max(bisect.bisect_right(self.times, t) - 1, 0), len(self.times) - 1)
        return float(self.casts[i][horse][1][4])

    def velocity(self, number, t, dt=0.06):
        a, b = self.at(t - dt)[1].get(number), self.at(t)[1].get(number)
        if a is None or b is None:
            return np.zeros(3)
        v = (b[1][:3] - a[1][:3]) / dt
        return v if np.linalg.norm(v) < 20 else np.zeros(3)


class Camera:
    """针孔投影。焦距以像素计，1920×1080 画面、75° 视角时为 793。"""

    def __init__(self, camera, focal=793.0, cx=960.0, cy=539.6):
        self.origin, fwd, up = camera[:3], camera[3:6], camera[6:9]
        self.y = fwd / np.linalg.norm(fwd)
        self.x = np.cross(self.y, up)
        self.x /= np.linalg.norm(self.x)
        self.z = np.cross(self.x, self.y)
        self.focal, self.cx, self.cy = focal, cx, cy

    def local(self, point):
        d = np.asarray(point, float) - self.origin
        return np.array([d @ self.x, d @ self.y, d @ self.z])

    def point(self, p):
        c = self.local(p)
        if c[1] < 0.1:
            return None
        return self.cx + self.focal * c[0] / c[1], self.cy - self.focal * c[2] / c[1]

    def line(self, a, b):
        a, b = self.point(a), self.point(b)
        return (a, b) if a and b else None
