# Dormitory Planner

一个用 C++11 实现的宿舍分配课程项目。第 163–167 题要求为每个在籍学生生成满足约束的房间安排。第 168 题在可行方案之间比较五个秋季的总罚分，越低越好。

**当前最佳为 136310**，已通过课程检查器。相对项目记录中的参考成绩 128217，还差 8093 分。参考成绩仅用于衡量差距。第 168 题本地提交文件为 `problem_168/output1.json`。仓库公开算法、检查工具和汇总成绩。逐人房间安排及原始题目数据保存在本地。

## 各题成果与提交

| 题号 | 场景 | 规划期 | 本地检查结果 | 提交文件 |
| --- | --- | --- | --- | --- |
| 163 | 首次秋季分房 | 1 年 | 可行 | `problem_163/output1.json` |
| 164 | 房间与床位约束 | 1 年 | 可行 | `problem_164/output1.json` |
| 165 | 连续多届入住 | 5 年 | 可行 | `problem_165/output1.json` |
| 166 | 维修期间安置 | 5 年 | 可行 | `problem_166/output1.json` |
| 167 | 调整已发出的住房安排 | 5 年 | 可行 | `problem_167/output1.json` |
| 168 | 多年住房优先级优化 | 5 年 | 可行，总罚分 136310 | `problem_168/output1.json` |

在对应题目的提交页上传该行的文件。使用 ZIP 提交时，把该题的 `output1.json` 放在压缩包根目录。核验时选用同一题下载包中的 `input.json`。

## 当前算法

通用生成器逐年更新在籍名单和转专业信息，先按院系、性别、固定安排和可用容量确定楼栋，再把学生或指定室友组放入具体房间。分配时考虑原房续住、无障碍需求、空床要求和个人搬迁上限。第 168 题还要在这些硬约束内权衡室友问卷、入住顺序、维修和院系占用楼层等成本。[生成器](planner.cpp) · [课程检查器与计分实现](course-tools/tools/check_plan.cpp)

得到 136310 的最后一步从一个 **136315** 的可行方案出发，与另一个候选逐人比较多年房间安排。若两人的改动会在同一年使用同一房间，就把这些改动放在一起考虑。在较小的组合里枚举哪些学生采用候选安排，检查床位并重算相关罚分，本次复现检查了 34308 个可行子集，最终降低 5 分，生成的 JSON 与已保存答案逐字节一致。这一步的源码在仓库中，两份起始方案保存在项目的本地快照。[最佳方案生成代码](problem_168/best/planner.cpp) · [组合搜索](problem_168/best/ranking_search.h)

## 第 168 题的瓶颈

当前方案有 422 次搬离仍开放的房间，每次罚 60 分，共 25320 分。这 422 次的原房全部可以追溯到规划开始前的住宿记录。

| 年份 | 楼内搬迁，原房仍开放 | 跨楼搬迁，原房仍开放 |
| --- | ---: | ---: |
| 2026 | 213 | 206 |
| 2027 | 3 | 0 |
| 2028–2030 合计 | 0 | 0 |

**首年跨楼这一项已经达到下界 206。** 首年每个院系都有男女生，宿舍楼按性别划分，每个院系最多使用两栋楼。于是同一院系、同一性别的学生只能分到一栋楼。对每组选取能保留最多原开放房间住户的允许楼栋，即使放宽床位容量限制，合计也至少要搬 206 人。这个下界只覆盖首年跨楼搬离开放原房这一项。[可运行的统计和下界计算](problem_168/search/return_chains/planner.cpp)

| 已做的实验 | 正式输入上的结果 |
| --- | --- |
| 围绕 216 次楼内搬迁，联合搜索返房学生、原室友和腾床者的多年安排 | 没有降低总罚分 |
| 在入学或原房关闭的节点试排 132 个跨楼时间窗口，细化六个候选的具体房间 | 最接近的候选为 136362，比最佳多 52 分 |
| 同时重排三个房间的室友，或成组匹配多年的床位 | 最佳仍为 136310 |

下一步优先研究**连续多年的院系楼层分布**。当前各院系在同一栋楼额外占用的楼层累计为 1119 个楼层·年，每个罚 35 分，共 39165 分。若能在原房关闭时，把必须重新安置的老生和新生一起分配，让某院系连续三年少占一层，仅楼层项就能省 105 分。是否值得采用还要看搬迁、入住顺序和室友冲突等项目合计后的实际变化。

## 编译、检查与复现

以下 PowerShell 命令在仓库根目录运行，需要支持 C++11 的 `g++`。按题号解压课程下载包，让输入位于 `problem_<题号>/input.json`。核验已保存答案时，将自己的 `output1.json` 放在对应输入旁边。JSON 头文件已随源码提供。

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++11 -O2 course-tools/tools/check_plan.cpp -o build/check_plan.exe
g++ -std=c++11 -O2 -I . planner.cpp -o build/planner.exe

# 生成第 165 题，并独立检查。替换题号即可生成其他功能题。
./build/planner.exe problem_165/input.json build/165.json
./build/check_plan.exe problem_165/input.json build/165.json

# 检查已保存的第 168 题提交，预期输出以 ok penalty=136310 开头
./build/check_plan.exe problem_168/input.json problem_168/output1.json
```

复现 136315 → 136310 的最后一步还需要两份本地文件。将 136315 的存档放在 `problem_168/best/start-136315.json`，把当时配套的另一个候选放在 `problem_168/best/alternative.json`。生成结果写入 `build`。

```powershell
g++ -std=c++11 -O2 -I . problem_168/best/planner.cpp -o build/best168.exe
./build/best168.exe problem_168/input.json build/reproduced.json 42 problem_168/best/start-136315.json problem_168/best/alternative.json
./build/check_plan.exe problem_168/input.json build/reproduced.json
```

要复查上表中的搬迁来源和下界，可单独运行诊断程序。

```powershell
g++ -std=c++11 -O2 -I . problem_168/search/return_chains/planner.cpp -o build/diagnose.exe
./build/diagnose.exe problem_168/input.json problem_168/output1.json report
```
