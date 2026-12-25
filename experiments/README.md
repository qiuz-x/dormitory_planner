# 第 168 题的搜索方法

[主程序](../planner.cpp)负责从题包生成可行方案。这里的程序从已有方案继续搜索，分别处理换床、新生顺序、楼层和维修。最终方案的分项变化和复验方法见[项目说明](../README.md)。

## 如何选择方法

| 观察到的问题 | 优先尝试 | 作用 |
| --- | --- | --- |
| 满房时两人互换总会变差 | [跨年床位循环](bed_cycles.cpp)、[联合换房](linked_cycles.cpp) | 让多间房同时腾床，按整组变化计分 |
| 接回一个断点又产生另一个 | [队列重排](queues.cpp)、[两列新生](intake_rows.cpp) | 一次重排一段走廊，保留队列内部的顺序 |
| 原方案周围只剩同分调整 | [引导搜索](guided.cpp)、[分支合并](branches.py) | 允许短期涨分，或从不同的同分方案继续搜索 |
| 某院系只剩几人占用一层 | [整组迁出](evacuate.cpp)、[回迁重排](gather.cpp) | 将最后几人一起迁走，才能减掉该层费用 |
| 一次封楼影响后续几年 | [封楼与回迁](closure.cpp)、[室友重组](reunion.cpp) | 一起考虑临时入住、回迁与旧室友关系 |
| 维修占用了稀缺房间 | [调整维修年份](reschedule.cpp) | 在允许的时间窗内另找可腾空的年份 |

### 运行一个实验

先按[编译说明](../README.md#编译与生成)生成 `build/start.json` 和检查器。以下命令在仓库根目录执行。要从其他可行方案继续搜索，修改 `$start`。

```powershell
$scenario = "../problem_168/input.json"
$start = "build/start.json"
g++ -std=c++11 -O3 experiments/bed_cycles.cpp -o build/bed_cycles.exe
./build/bed_cycles.exe $scenario $start build/cycles.json 43 2 fast staged
./build/check_plan.exe $scenario $start
./build/check_plan.exe $scenario build/cycles.json
```

下文各 C++ 实验的前三个参数依次为题目输入、起始方案和输出路径。表中列出的参数接在输出路径之后。示例中的年份、楼号和院系来自课程输入，换用自建数据时应按对应校园选择。接受停止文件路径的程序在发现该文件时提前退出。

## 跨年床位循环

同一人在同一间房连续居住的几年构成一段住宿。假设甲连续住两年，乙和丙分别住第一年和第二年。两间房每年都满员时，可以把甲的床位与乙、丙的床位整体交换。

[换床图](../problem_168/bed_cycles.h)先逐层处理入住和离开年份相同的住宿，再按整栋楼搜索。每个顶点代表可让出的床位，包括空床、一段住宿或两段首尾相接的住宿。边表示把一组住户移入下一间房。找到环后，按所有年份的实际得分决定是否接受。

- `fast` 略过部分首年从原房搬出的高代价候选，可能漏掉多人联动的收益。
- `staged` 按前几步已经省下的代价逐步增加候选边。某一步省 62 分，最后一步要花 30 分，整环仍能省 32 分。
- 两个关联学生同时搬动时，需要扣掉重复计算的费用。若他们分别从 a、c 搬到 b、d，关系费用为 E，两份单人估价之和需加上 `E(b,d) − E(b,c) − E(a,d) + E(a,c)`。
- 备用房刚好达标时，腾出和占用使用相同的估价，符号相反。维修按整个时间窗判断，只要有一年能同时腾空所有指定房间，就无需延期。

| 程序 | 附加参数示例 | 含义 |
| --- | --- | --- |
| [bed_cycles](bed_cycles.cpp) | `43 2 fast staged` | 种子、整栋楼的轮数和两个可选模式 |
| [inbound](inbound.cpp) | `43 2 12` | 种子、反向搜索轮数、换床环最多经过的房间数 |
| [linked_cycles](linked_cycles.cpp) | `771 4 12` | 种子、每个循环的房间上限、向前找路的入边上限 |
| [panel](../problem_168/panel.cpp) | `17 26` | 种子、局部房间数上限。先接回断点，再用换床环修复新增费用 |
| [parallel_halls](parallel_halls.cpp) | `17 6 24 1` | 种子、走廊半径、候选上限、轮数。将两段走廊逐间配对 |

[反向换床](inbound.cpp)从刚腾出的床位出发，逐步寻找能在对应年份住进来的学生。先按搬入代价筛选，再修正两名关联学生同时换房时重复计算的费用。换床环闭合后才核算实际罚分。同分方案可以作为下轮起点。

有些改进需要多个换床环同时发生。[联合换房](linked_cycles.cpp)把共享顺序或同伴关系的循环分组，枚举小组内的组合，再用实际计分复核。[四人穷举测试](../tests/test_bed_cycles.py)中，起始罚分为 7，任意单次交换至少罚 14，两次一起交换能降至 0。

## 新生顺序和局部搜索

[队列搜索](queues.cpp)按院系和入学年份排队。沿走廊逐间选人，记录每个队列已安排的人数，以及能与下一间房接上顺序的学生。每次选择都要检查这些人后续各年的床位。只保留部分候选状态能节省时间，也可能漏掉更好的解。

[两列重排](intake_rows.cpp)可以允许至多两名其他住户一起选房。例如相邻学号的新生住在 A、C 两间房，B 住着一名老生。若每年都能住下，可让老生移到 C，让后一名新生搬到 B。

| 程序 | 附加参数示例 | 含义 |
| --- | --- | --- |
| [queues](queues.cpp) | `757 9 64 1` | 种子、局部房间数、每步保留状态数、轮数 |
| [intake_rows](intake_rows.cpp) | `7398 2 build/stop all 1 2` | 种子、轮数、停止文件、楼号或全部、额外权重倍数、协助人数 |
| [guided](guided.cpp) | `101 11 700 16 1100 2` | 种子、房间数、每个温度尝试次数、路径长度、起始冲突数、暂时允许增加的断点等价数 |
| [guided](guided.cpp) | `101 11 700 16 1100 2 build/cycles.json` | 最后一个参数可指定同一输入下的另一份可行方案，用来寻找可替换的房间 |
| [guided](guided.cpp) | `17 history 540 8400 47 2` | 种子、延迟接受模式、每个温度尝试次数、窗口预算、历史长度、暂时允许增加的断点等价数 |

引导搜索临时提高断点、同伴距离或变更住房通知的费用，随后按原始权重修复受影响的房间。`history` 模式按楼栋保存近期分数。暂时涨分时，要同时满足历史分数和累计涨幅两个限制。结束时撤回未能抵消的损失。

指定参考方案时，优先处理另一份方案中代价较低的断点、同伴关系或分房通知。沿着住户在两份方案中的去向，把可能接替他们的房间加入搜索范围。每次仍按当前方案各年的实际容量和费用决定是否换房。

[八人对照](../tests/test_queues.py)枚举 40320 种分配，得出最小罚分 77。普通引导、参考布局引导和延迟接受都能在测试种子下从 119 降到 77。第 168 题最近两次改进中，参考布局引导在 ZJ5 接回一处断点，省了 7 分。之后 ZJ1 的换床环又省了 1 分。最后一次使用 `bed_cycles` 的 `398212374 2 fast` 参数，精确复验仍需当时保存的候选数据。

## 楼层、封楼和维修

一名学生独占某层的最后一个院系名额时，迁走他可能省下整层费用。若还有多名同系学生，需要把迁出方案作为整体评估。对重新开放的宿舍，还可以先按楼层匹配，再在每层内部调整室友。

| 程序 | 附加参数示例 | 适用方式 |
| --- | --- | --- |
| [evacuate](evacuate.cpp) | `353 4 24 92 0 14` | 种子、候选层数、每层轮数、房间上限、受新生顺序约束的比例上限（%）、修复轮数 |
| [gather](gather.cpp) | `4521 16000000` | 种子、抽样次数。尝试把回迁住户集中到本系已有楼层 |
| [reunion](reunion.cpp) | `17` | 按种子重排前后两年的房间，尽量保留原室友 |
| [reschedule](reschedule.cpp) | `59314 3100000 build/stop` | 种子、每个候选的抽样次数、停止文件。可加 `across` 跨层或 `candidate` 保留待修复结果 |
| [closure](closure.cpp) | `24971 14500000 build/stop 2028 ZJ6 1.25` | 种子、抽样次数、停止文件、临时入住年份、接收楼、初温 |
| [floor_swap](floor_swap.cpp) | `1 3 build/stop` | 种子、轮数、停止文件。对整层交换做最小费用匹配 |
| [intake_floor](intake_floor.cpp) | `17513 2600000 build/stop 2030 ZJ1 1.8 4` | 种子、抽样次数、停止文件、年份、楼号、初温、自动选组数。追加院系名时最后一个数字改为目标楼层序号 |
| [floor_zone](floor_zone.cpp) | `63445 3400000 build/stop 2027 ZJ5 2.83 3 Computing=6 Optics=5,6 Design=5` | 种子、每轮步数、停止文件、起始年、楼号、初温、轮数和各系允许的楼层序号 |

楼层从 1 开始编号，院系名带空格时将整个参数加引号。`floor_zone` 和带 `candidate` 的维修改期可能输出更高的罚分。保留起点，先修复新布局，再比较两份完整方案。

### 可选的楼层配额实验

只有 [floors.py](floors.py) 依赖 Python 的 `highspy`。整数规划先为院系和住宿时段选择楼层配额，再由 [repack.cpp](repack.cpp) 匹配住户、修复顺序和室友关系。没有净收益时撤销整组调整。

```powershell
g++ -std=c++11 -O3 experiments/repack.cpp -o build/repack.exe
python experiments/floors.py $scenario $start build/quotas.json ZJ1 1
./build/repack.exe $scenario $start build/floor.json build/quotas.json 1 180
./build/check_plan.exe $scenario build/floor.json
```

## 分支合并与验证

[分支脚本](branches.py)并行运行两条 C++ 搜索路径。同分时允许各自保留不同布局，再由 [merge.cpp](../problem_168/merge.cpp) 吸收独立改进。只有检查器确认更优时，脚本才向新的输出路径写入结果。

```powershell
python experiments/branches.py $scenario $start build/improved.json --rounds 2
g++ -std=c++11 -O2 tests/open_move_bound.cpp -o build/bound.exe
./build/bound.exe $scenario $start building
```

[搬迁下界](../tests/open_move_bound.cpp)分别按 `free`、`building`、`floor`、`room` 限制每人的选择。它放松了共享容量等约束，只能用来判断值得继续搜索的方向。

对照实验使用同一个起点和近似相同的计算时间。既要比较降分，也要统计变差、同分和改善的案例数。例如在 24 个自建校园上，按每处断点选择参考布局合计省 237 分，沿用单一参考布局合计省 300 分，两者用时都约 34 秒。因此没有把多参考版本加入常规搜索。

运行 `python -B tests/run.py --full` 可检查[最小费用匹配](../tests/test_matching.cpp)、[双队列](../tests/test_queues.py)、[多间房联动](../tests/test_halls.py)、[维修](../tests/test_reschedule.py)、[封楼](../tests/test_closure.py)、[跨楼跨年合并](../tests/test_merge.py)等回归用例。
