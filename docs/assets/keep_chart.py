"""画 README 里的图：两种公式下，保留比例随相对速度怎样变化。

用法：python3 docs/assets/keep_chart.py    在本文件旁边生成 keep-<语言>-<深浅>.svg
"""
import math
from pathlib import Path

W, H = 900, 344
PANEL_W, TOP, BOTTOM = 330, 78, 292
RIDING, COST, LOW, HIGH = 4, 500, 3, 10
THEMES = {
    "light": dict(ink="#191919", soft="#666666", grid="#e7e7e7", axis="#c2c2c2", ramp=("#84b9f3", "#338ced", "#1b64be", "#0e3d7e")),
    "dark": dict(ink="#efefef", soft="#9c9c9c", grid="#303030", axis="#474747", ramp=("#1757ac", "#257de0", "#6aabf1", "#b6d5f8")),
}
WORDS = {
    "zh": dict(title="撞倒一个人之后，坐骑保留多少速度", panels=("原版公式（骑术 4）：和速度无关", "energy 公式：越快保留越多"), x="相对速度，m/s",
               horses=((8, "草原马 8"), (12, "骏马 12"), (16, "萨兰德马 16"), (32, "战马 32")), alt="原版公式是四条水平线，战马停在 70%；energy 公式是四条上升的曲线，速度越快、冲撞越高，保留越多"),
    "en": dict(title="Speed a horse keeps after knocking one man down", panels=("Original rule (riding 4): speed does not matter", "energy formula: faster keeps more"), x="Relative speed, m/s",
               horses=((8, "Steppe 8"), (12, "Courser 12"), (16, "Sarranid 16"), (32, "Charger 32")), alt="The original rule gives four flat lines with the charger capped at 70%; the energy formula gives four rising curves, where faster and heavier horses keep more"),
}


def vanilla(charge, _):
    return min(max(0.25 + 0.014 * (charge + RIDING), 0), 0.7)


def energy(charge, speed):
    e = charge * speed ** 2
    return math.sqrt(1 - COST / e) if e > COST else 0


def chart(words, theme):
    y = lambda v: BOTTOM - (BOTTOM - TOP) * v
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" role="img" font-family="system-ui,-apple-system,\'Segoe UI\',\'PingFang SC\',\'Microsoft YaHei\',sans-serif">',
           f'<title>{words["alt"]}</title>', f'<text x="44" y="26" font-size="17" font-weight="600" fill="{theme["ink"]}">{words["title"]}</text>']
    for index, (title, formula) in enumerate(zip(words["panels"], (vanilla, energy))):
        left = 44 + index * 445
        x = lambda v: left + PANEL_W * (v - LOW) / (HIGH - LOW)
        out.append(f'<text x="{left}" y="56" font-size="14" fill="{theme["soft"]}">{title}</text>')
        for tick in (0, 0.25, 0.5, 0.75, 1):
            out.append(f'<line x1="{left}" x2="{left + PANEL_W}" y1="{y(tick):.1f}" y2="{y(tick):.1f}" stroke="{theme["grid"] if tick else theme["axis"]}"/>')
            out.append(f'<text x="{left - 8}" y="{y(tick) + 4:.1f}" font-size="12" text-anchor="end" fill="{theme["soft"]}">{tick * 100:.0f}%</text>')
        for tick in range(LOW, HIGH + 1):
            out.append(f'<text x="{x(tick):.1f}" y="{BOTTOM + 19}" font-size="12" text-anchor="middle" fill="{theme["soft"]}">{tick}</text>')
        out.append(f'<text x="{left + PANEL_W / 2}" y="{BOTTOM + 41}" font-size="12" text-anchor="middle" fill="{theme["soft"]}">{words["x"]}</text>')
        for (charge, name), color in zip(words["horses"], theme["ramp"]):
            steps = [LOW + i * 0.02 for i in range(round((HIGH - LOW) / 0.02) + 1)]
            path = "L".join(f"{x(s):.1f} {y(formula(charge, s)):.1f}" for s in (steps if index else (LOW, HIGH)))
            end = y(formula(charge, HIGH))
            out.append(f'<path d="M{path}" fill="none" stroke="{color}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"/>')
            out.append(f'<circle cx="{left + PANEL_W}" cy="{end:.1f}" r="4" fill="{color}"/>')
            out.append(f'<text x="{left + PANEL_W + 9}" y="{end + 4:.1f}" font-size="12" fill="{theme["ink"]}">{name}</text>')
    return "\n".join(out + ["</svg>"]) + "\n"


if __name__ == "__main__":
    for language, words in WORDS.items():
        for mode, theme in THEMES.items():
            Path(__file__).with_name(f"keep-{language}-{mode}.svg").write_text(chart(words, theme), encoding="utf-8")
