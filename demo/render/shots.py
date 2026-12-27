"""剪辑清单。时间是相对镜头开始的秒数。

Compare 左右对照两个镜头，正常速度；Play 整屏正常速度，右侧只写事件；
Study 整屏慢放，标出速度、公式的输入和结果；Card 是文字说明。
"""
from dataclasses import dataclass, field


@dataclass
class Compare:
    title: str
    happens: str
    left: str
    right: str
    start: float
    end: float
    labels: tuple = ("原版公式", "自定义公式")
    rate: float = 1.0


@dataclass
class Play:
    title: str
    happens: str
    shot: str
    start: float
    end: float
    rate: float = 1.0


@dataclass
class Study:
    title: str
    explains: str
    shot: str
    start: float
    end: float
    names: list = field(default_factory=list)  # 坐骑的名字，按路线顺序
    rate: float = 0.25


@dataclass
class Card:
    name: str
    title: str
    seconds: float


VANILLA = "原版：保留比例 = 0.25 + 0.014 × 冲撞 + 0.014 × 骑术，最多 0.7。速度不参与计算。"
ENERGY = "撞倒一个人消耗固定的动能。冲得越快、坐骑越重，掉速越少。"
SEQUENCE = [
    Compare("全速撞一列步兵", "同一匹战马（冲撞 32），以 8.5 m/s 撞向一列 8 个步兵。", "column_vanilla", "column_energy", 2.0, 8.8),
    Card("rule", "引擎怎样算掉速", 12),
    Study("全速撞一列步兵 · 原版", VANILLA, "column_vanilla", 0, 0, ["战马"]),
    Study("全速撞一列步兵 · 自定义", ENERGY, "column_energy", 0, 0, ["战马"]),
    Compare("放慢到小跑", "还是这匹战马，限速到 4.7 m/s。原版保留的比例不变，自定义公式掉速更多。", "slow_vanilla", "slow_energy", 4.0, 10.8),
    Study("放慢到小跑 · 自定义", "动能随速度的平方变化，速度减半，动能只剩四分之一。", "slow_energy", 0, 0, ["战马"]),
    Play("四种坐骑", "草原马、骏马、军马、战马各撞一列 5 个步兵，用同一个公式。", "horses", 1.6, 8.8),
    Study("四种坐骑", "冲撞越高，同样的速度下保留得越多。", "horses", 0, 0, ["草原马", "骏马", "军马", "战马"]),
    Play("迎面与追击", "两匹骏马，一个步兵迎面走来，一个背身逃跑。", "relative", 1.4, 6.5),
    Study("迎面与追击", "公式用的是相对速度：迎面时两者相加，追击时相减。", "relative", 0, 0, ["骏马，对方迎面", "骏马，对方逃跑"]),
    Compare("人立急停", "引擎的另一条规则：掉速超过 5.2 m/s 且剩下不到 4.1 m/s，坐骑人立停住。公式可以关掉它。", "rear_on", "rear_off", 1.6, 7.0, ("rear = 1", "rear = 0")),
    Compare("六骑冲四排步兵", "军马与战马各三匹，并排冲过四排步兵。", "wall_vanilla", "wall_energy", 1.6, 9.0),
    Card("write", "写自己的公式", 16),
    Card("end", "", 7),
]
