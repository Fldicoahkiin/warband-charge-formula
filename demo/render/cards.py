"""文字说明卡：引擎的规则、怎样写公式、片尾。"""
from draw import *

BACK = (13, 18, 26)


def show(t, at):
    return min(1, max(0, (t - at) / 0.35))


def base(cv, title, t):
    cv.clear(color(BACK))
    text(cv, title, 160, 150, 52, WHITE, 600, show(t, 0))


def code(cv, x, y, rows, alpha=1.0, size=30, leading=48):
    for row in rows:
        body, _, note = row.partition(";")
        w = text(cv, body, x, y, size, WHITE, 400, alpha, family=MONO)
        if note:
            text(cv, note.strip(), x + w + (12 if body else 0), y, size - 3, GREEN, 400, alpha)
        y += leading
    return y


def rule(cv, t, seconds):
    base(cv, "引擎怎样算掉速", t)
    a = show(t, 0.4)
    text(cv, "坐骑撞倒一个敌方步兵后，保留的速度由一个系数决定：", 160, 250, 32, GREY, 400, a)
    text(cv, "0.25 + 0.014 × 冲撞 + 0.014 × 骑术", 160, 345, 46, WHITE, 600, a)
    text(cv, "最小 0，最大 0.7", 160, 415, 32, WHITE, 400, a)
    for i, (name, body) in enumerate((("只看冲撞和骑术", "全速冲锋和小跑撞人，损失的比例相同"), ("最多保留 70%", "冲撞 32 的战马已经到顶，连撞三人只剩约三分之一"),
                                      ("写死在程序里", "模组文件改不了，原版 1.174 和 WSE2 都是这样"))):
        b = show(t, 2.5 + i * 2.2)
        text(cv, name, 160, 560 + i * 110, 36, ORANGE, 600, b)
        text(cv, body, 560, 560 + i * 110, 32, WHITE, 400, b)
    text(cv, "插件在程序算出这个系数的地方，把它换成你写的公式的结果。", 160, 940, 32, CYAN, 500, show(t, 9))


def write(cv, t, seconds):
    base(cv, "写自己的公式", t)
    text(cv, "游戏目录里的 charge_formula.ini，保存后下一次撞击就生效，不用重启游戏", 160, 215, 28, GREY, 400, show(t, 0.3))
    a = show(t, 0.8)
    panel(cv, 140, 260, 1640, 330, 0.9)
    code(cv, 180, 322, ["[settings]", "use = energy", "", "[formula energy]", "cost   = 500                                         ; 撞倒一个人的消耗",
                        "energy = charge * speed ^ 2", "keep   = energy > cost ? sqrt(1 - cost / energy) : 0 ; 保留的速度比例"], a, 26, 42)
    for i, (name, body) in enumerate((("charge", "坐骑面板上的冲撞"), ("speed", "双方的相对速度，m/s"), ("riding", "骑手的骑术"),
                                      ("horse_speed, victim_speed", "双方各自的速度"), ("vanilla", "原版公式的结果"))):
        b = show(t, 4 + i * 0.7)
        text(cv, name, 180, 668 + i * 54, 28, ORANGE, 400, b, family=MONO)
        text(cv, body, 720, 668 + i * 54, 28, WHITE, 400, b)
    text(cv, "支持四则运算、乘方、比较、条件，以及 min、max、clamp、lerp、sqrt 等函数", 180, 960, 28, GREY, 400, show(t, 8.5))


def end(cv, t, seconds):
    cv.clear(color(BACK))
    a = show(t, 0.1)
    text(cv, "战团坐骑冲撞公式", 960, 380, 72, WHITE, 600, a, "c")
    text(cv, "原版 1.174 与 WSE2，单机", 960, 460, 34, GREY, 400, a, "c")
    text(cv, "github.com/Fldicoahkiin/warband-charge-formula", 960, 600, 38, CYAN, 500, show(t, 0.8), "c")
    text(cv, "源码与文档，MIT 协议", 960, 660, 28, GREY, 400, show(t, 0.8), "c")
