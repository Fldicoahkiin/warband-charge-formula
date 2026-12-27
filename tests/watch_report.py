"""把 watch 记录的速度曲线和插件日志里的撞击逐次对照，确认公式真的改变了掉速。

用法：python tests/watch_report.py <watch 的 CSV> <charge_formula.log>    通过返回 0
配置里要有 log_hits = 1 和 rear = 0，并且一场战斗中各档 keep 都有足够的撞击。

擦边撞上会多保留一些速度，所以判断两点：没有一次明显少于 keep；最常见的比例就是 keep。
"""
import collections
import re
import sys

TOLERANCE = 0.03
MIN_HITS = 8


def main():
    curves = collections.defaultdict(list)
    for line in open(sys.argv[1], encoding="ascii"):
        time, horse, speed = line.split(",")
        curves[horse].append((int(time), float(speed)))
    kept = collections.defaultdict(list)
    for line in open(sys.argv[2], encoding="utf-8", errors="replace"):
        stamp = re.match(r"(\d+):(\d+):(\d+)\.(\d+) hit horse=(\w+)", line)
        if not stamp:
            continue
        hours, minutes, seconds, millis = map(int, stamp.groups()[:4])
        time = ((hours * 60 + minutes) * 60 + seconds) * 1000 + millis
        before = [v for t, v in curves[stamp[5]] if time - 40 <= t < time]
        after = [v for t, v in curves[stamp[5]] if time <= t <= time + 14]
        if before and after:
            kept[float(re.search(r"keep=(\S+)", line)[1])].append(after[0] / before[-1])
    failed = not kept
    for keep, ratios in sorted(kept.items()):
        exact = sum(abs(r - keep) < TOLERANCE for r in ratios)
        bins = collections.Counter(round(r / TOLERANCE / 2) for r in ratios)
        usual = abs(bins.most_common(1)[0][0] * TOLERANCE * 2 - keep) <= TOLERANCE * 2
        ok = len(ratios) >= MIN_HITS and usual and sum(r < keep - 2 * TOLERANCE for r in ratios) <= len(ratios) * 0.1
        failed |= not ok
        print(f"{'ok  ' if ok else 'FAIL'} keep {keep:.2f}: {len(ratios)} hits, {exact} at {keep:.2f} ± {TOLERANCE}, lowest {min(ratios):.2f}, median {sorted(ratios)[len(ratios) // 2]:.2f}")
    return int(failed)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.exit(main())
