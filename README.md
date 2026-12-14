# Dormitory Planner

一个用 C++11 实现的宿舍分配课程项目。第 163–167 题要求为每个在籍学生生成满足约束的房间安排。第 168 题在可行方案之间比较五个秋季的总罚分，越低越好。

**第 168 题本地最佳为 134785**，已通过课程检查器。与上次发布的 136310 相比，罚分减少了 1525。相对项目记录中的参考成绩 128217，还差 6568 分。参考成绩仅用于衡量差距。第 168 题本地提交文件为 `problem_168/output1.json`。仓库公开算法、检查工具和汇总成绩。逐人房间安排及原始题目数据保存在本地。

## 各题成果与提交

| 题号 | 场景 | 规划期 | 本地检查结果 | 提交文件 |
| --- | --- | --- | --- | --- |
| 163 | 首次秋季分房 | 1 年 | 可行 | `problem_163/output1.json` |
| 164 | 房间与床位约束 | 1 年 | 可行 | `problem_164/output1.json` |
| 165 | 连续多届入住 | 5 年 | 可行 | `problem_165/output1.json` |
| 166 | 维修期间安置 | 5 年 | 可行 | `problem_166/output1.json` |
| 167 | 调整已发出的住房安排 | 5 年 | 可行 | `problem_167/output1.json` |
| 168 | 多年住房优先级优化 | 5 年 | 可行，总罚分 134785 | `problem_168/output1.json` |

在对应题目的提交页上传该行的文件。使用 ZIP 提交时，把该题的 `output1.json` 放在压缩包根目录。核验时选用同一题下载包中的 `input.json`。

## 当前算法

通用生成器逐年更新在籍名单和转专业信息，先按院系、性别、固定安排和可用容量确定楼栋，再把学生或指定室友组放入具体房间。分配时考虑原房续住、无障碍需求、空床要求和个人搬迁上限。第 168 题还要在这些硬约束内权衡室友问卷、入住顺序、维修和院系占用楼层等成本。[生成器](planner.cpp) · [课程检查器与计分实现](course-tools/tools/check_plan.cpp)

第 168 题从可行方案出发，按连续住宿的时间段调整房间。每个学生每年的楼栋保持不变，允许同一栋楼内的多间房跨楼层、跨学年一起重排。

1. [整栋楼的循环匹配](problem_168/search/floor_flow/planner.cpp)先选出需要腾空的院系楼层或维修房间，用匈牙利算法为住户组匹配接收房间，再处理受影响的室友。
2. [同届序列重排](problem_168/search/run_dp/planner.cpp)和[跨年动态规划](problem_168/best/planner.cpp)把学号序列分成几条队列，沿走廊逐间选择入住组合。跨年版允许入住和离开年份不同，逐年核算床位，并用已确定的顺序断点估计剩余代价。
3. [短程退火](problem_168/best/stay.cpp)允许中途增分，搜索结束时回到这一段中罚分最低的方案。[合并程序](problem_168/best/combine.cpp)按学生和共用的房间、学年给不同候选的改动分组，只保留能降低总罚分的组合。

## 第 168 题的进展

| 阶段 | 总罚分 |
| --- | ---: |
| [上次发布的轨迹组合搜索](problem_168/search/trajectory_merge/planner.cpp) | 136310 |
| 连续住宿段重排、短程退火与多分支合并 | 135522 |
| 整栋楼匹配并重新安排受影响的室友 | 135502 |
| 同届序列与混住院系联合调整 | 135301 |
| 跨年动态规划及分支合并 | 135007 |
| 在新布局上再做三轮短程搜索 | 134857 |
| 合并动态规划和退火的改动 | **134785** |

从 135522 到 134785 的最后一轮开发共减少 737 分。下表中负数表示罚分减少。

| 计分项 | 调整前 | 调整后 | 罚分变化 |
| --- | ---: | ---: | ---: |
| 新生入住顺序断点 | 2259 | 2177 | −574 |
| 院系额外楼层·年 | 1119 | 1114 | −175 |
| 调整已发安排 | 140 | 136 | −48 |
| 同伴距离计数 | 1030 | 1056 | +78 |
| 问卷相关项目合计 | | | −18 |

清空某个院系在一层的全部床位，才能省下这一层的费用。整栋楼匹配减少了 5 个楼层·年，省下 175 分，但同时增加了 155 分的其他费用。后续跨年重排主要改善了新生的入住顺序。相同种子和参数下，三轮短程搜索从 135522 出发降低了 21 分，从 135007 出发降低了 150 分。

当前仍有 421 次搬离开放房间和 7 项延期维修。首年跨楼搬离开放房间的下界为 206 人，[诊断程序](problem_168/search/return_chains/planner.cpp)提供计算方法。该下界只覆盖首年跨楼这一项。后续可以把院系的楼栋选择也纳入多年联合搜索。当前搜索限制了每层保留的状态数量，无法保证全局最优。

## 编译、检查与复现

以下 PowerShell 命令在仓库根目录运行，需要支持 C++11 的 `g++`。按题号解压课程下载包，让输入位于 `problem_<题号>/input.json`。核验已保存答案时，将自己的 `output1.json` 放在对应输入旁边。JSON 头文件已随源码提供。

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++11 -O2 course-tools/tools/check_plan.cpp -o build/check_plan.exe
g++ -std=c++11 -O2 -I . planner.cpp -o build/planner.exe

# 生成第 165 题，并独立检查。替换题号即可生成其他功能题。
./build/planner.exe problem_165/input.json build/165.json
./build/check_plan.exe problem_165/input.json build/165.json

# 检查已保存的第 168 题提交，预期输出以 ok penalty=134785 开头
./build/check_plan.exe problem_168/input.json problem_168/output1.json
```

### 从自己的可行解继续搜索

在仓库根目录运行以下命令。输入和起始方案须来自同一题目实例，结果写入已忽略的 `build` 目录。

```powershell
g++ -std=c++11 -O3 -I . problem_168/best/planner.cpp -o build/calendar.exe
./build/calendar.exe problem_168/input.json problem_168/output1.json build/candidate.json 61 5 2 280 2 2
./build/check_plan.exe problem_168/input.json build/candidate.json
```

三个路径后的参数依次为随机种子、队列数上限、搜索轮数、每间房处理完后保留的状态数上限、每间房可调整的人数幅度和选人模式。模式 0 选择在当前学年开始的住宿段，模式 1 选择入学时就住进该房间的学生，模式 2 允许其他可移动的住宿段。

### 复现 134785 的最后一次合并

精确复现需要本地保存的三份候选。将 `alternateDP.json`、`alternateSA.json`、`baseline.json` 放在 `problem_168/backups/134785/` 下。这些文件包含学生安排，仓库中未提供。三个候选必须使用相同的楼栋分配。

```powershell
g++ -std=c++11 -O3 -I . problem_168/best/combine.cpp -o build/combine.exe
$dir = "problem_168/backups/134785"
./build/combine.exe problem_168/input.json "$dir/alternateDP.json" build/reproduced.json "$dir/alternateSA.json" "$dir/baseline.json"
./build/check_plan.exe problem_168/input.json build/reproduced.json
```
