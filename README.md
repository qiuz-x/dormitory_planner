# Dormitory Planner

用 C++11 生成第 163–168 题的宿舍安排。第 163–167 题均通过课程检查器。课程原版检查器确认第 168 题的五年总罚分为 **121821**，罚分越低越好。每题提交对应目录的 `output1.json`。

## 第 168 题的结果

本轮从 122000 降到 121821，净省 **179 分**。新生顺序断点从 1484 减至 1461，室友偏好和重复不满意也有改善。部分调整增加了搬迁和楼层费用，合并时以五年净收益为准。

| 计分项 | 本轮节省的罚分 |
| --- | ---: |
| 新生顺序 | 161 |
| 室友偏好和重复不满意 | 179 |
| 同伴距离 | 15 |
| 搬迁及超出搬迁预算 | −129 |
| 院系额外占用楼层 | −35 |
| 变更分房通知 | −12 |
| **合计** | **179** |

[生成器](planner.cpp)逐年更新在籍名单和转系信息，先确定楼栋，再安排房间。第 168 题在可行方案上继续优化。

1. [跨年换房](problem_168/corridor.h)把连续住在同一间房的几年一起移动，逐年检查容量和室友组合。
2. [局部搜索](problem_168/optimizer.h)优先修复新生顺序、同伴距离和住房通知。遇到局部最优时，尝试退火、[延迟接受](experiments/guided.cpp)和[多间房的床位循环](problem_168/bed_cycles.h)。
3. [候选合并](problem_168/pool.h)把涉及同一学生或同一学年同一房间的变动放在一起试算。各分支可以保留不同的同分布局，合并时用原始权重核算收益。

本轮增加了[反向换床](experiments/inbound.cpp)和[参考布局引导](experiments/guided.cpp)。前者从腾出的床位倒推接替者，后者从另一份可行方案寻找能修复断点的房间。最后一次改进用换床环接回一个断点，省 7 分，同伴距离多花 6 分，净省 1 分。

最终成绩来自多轮搜索和合并。单次运行的结果随起点和随机种子变化。[实验手册](experiments/README.md)记录了各方法的适用场景、运行参数和小规模对照。

## 编译与生成

在仓库根目录用 PowerShell 运行。需要支持 C++11 的 g++。假设课程题包已解压到仓库的上一级目录。示例只向 `build/` 写文件。

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++11 -O3 planner.cpp -o build/planner.exe
g++ -std=c++11 -O3 problem_168/merge.cpp -o build/merge.exe
g++ -std=c++11 -O2 course-tools/tools/check_plan.cpp -o build/check_plan.exe

foreach ($n in 163..167) {
    ./build/planner.exe "../problem_$n/input.json" "build/$n.json"
    ./build/check_plan.exe "../problem_$n/input.json" "build/$n.json"
}
```

第 168 题可以从原始输入生成初始方案，再从任意可行方案继续搜索。下例先生成初始解，再使用种子 17 优化一轮，最后合并并验分。

```powershell
$scenario = "../problem_168/input.json"
./build/planner.exe $scenario build/start.json 0 - 0
./build/planner.exe $scenario build/next.json 17 build/start.json 1
./build/merge.exe $scenario build/start.json build/merged.json build/next.json
./build/check_plan.exe $scenario build/merged.json
```

## 复验最终方案

原始输入、逐人分房结果、候选数据和搜索备份均保留在本地。仅有题包时可按上一节从头生成。要精确复现 121821，还需要对应版本的 `choices.json`。它记录最后两份候选中相同的安排及有分歧的房间选项。

以下命令用 [merge.cpp](problem_168/merge.cpp) 重建结果，再与本地提交文件比较。课程原版检查器应输出 `ok penalty=121821`，散列比较应返回 `True`。

```powershell
$case = "../problem_168"
./build/merge.exe "$case/input.json" "$case/choices.json" build/final.json
../problem_163/tools/check_plan.exe "$case/input.json" build/final.json
(Get-FileHash build/final.json).Hash -eq (Get-FileHash "$case/output1.json").Hash
```

该版本提交文件的 SHA-256 为 `ddb3ddb782f1f71d8611eaccdd095e1c316a232feacddca370056215250aa3c4`。

## 回归测试

[测试入口](tests/run.py)使用 Python 3 调用 g++ 和课程检查器，编译产物写入临时目录。

| 命令 | 覆盖范围 |
| --- | --- |
| `python -B tests/run.py` | 小规模匹配穷举和约束检查 |
| `python -B tests/run.py --full` | 增加自建校园的换床、维修、楼层、新生队列和合并测试，无需题包 |
| `python -B tests/run.py .. --full` | 再检查六道原题和随机练习数据。有本地候选时也核对最终重放结果 |
