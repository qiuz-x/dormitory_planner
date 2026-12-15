# Dormitory Planner

第 163–167 题均已通过课程检查器。第 168 题的五年总罚分为 **124996**，比上一次发布的 134785 减少 9789 分，越低越好。每题提交对应的 `problem_题号/output1.json`。

仓库保留 C++11 生成器、优化与合并代码、课程检查器，以及能复用的[实验思路](experiments/README.md)和[测试](tests/run.py)。原始数据、逐人分房结果和最终合并所需的候选数据只保存在本地。

## 编译和运行

以下 PowerShell 命令在仓库根目录运行。假设解压的 `problem_163` 至 `problem_168` 文件夹与仓库同级，所有新结果都写入 `build`。

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++11 -O3 planner.cpp -o build/planner.exe
g++ -std=c++11 -O3 problem_168/merge.cpp -o build/merge.exe
g++ -std=c++11 -O2 course-tools/tools/check_plan.cpp -o build/check_plan.exe

$n = 165
./build/planner.exe "../problem_$n/input.json" "build/$n.json"
./build/check_plan.exe "../problem_$n/input.json" "build/$n.json"
```

[生成器](planner.cpp)逐年处理在籍名单和转专业信息。先按院系、性别和同住要求分楼，再考虑床位、固定安排、无障碍需求和搬迁上限分房。改动 `$n` 即可切换题目。

## 第 168 题

从原始输入运行时，生成器先构造可行解，默认再优化一轮。也可以用自己的可行解继续搜索。下例用种子 17 搜索一轮，最后将两份候选的独立改进合并。

```powershell
$inputFile = "../problem_168/input.json"
./build/planner.exe $inputFile build/start.json 0 - 0
./build/planner.exe $inputFile build/next.json 17 build/start.json 1
./build/merge.exe $inputFile build/start.json build/merged.json build/next.json
./build/check_plan.exe $inputFile build/merged.json
```

[优化器](problem_168/optimizer.h)轮流尝试修复新生顺序断点、同伴距离和已发住房安排。[跨年退火](problem_168/corridor.h)以一段连续住宿为单位交换房间。[计分器](problem_168/ranking_search.h)在导出前重算总分。[合并程序](problem_168/merge.cpp)把涉及同一学生或同一学年同一房间的变动分组，整组试算后只接受能降分的组合。

**124996 来自多轮搜索。** 单次运行不会自动得到这一成绩。本地 `choices.json` 保存最后两条搜索分支的共同安排和分歧，只有分歧项需要两间候选房。以下命令从这些候选复现最后一次合并，不读取提交文件。

```powershell
./build/merge.exe ../problem_168/input.json ../problem_168/choices.json build/final.json
./build/check_plan.exe ../problem_168/input.json build/final.json
Get-FileHash build/final.json
```

原版检查器给出 `ok penalty=124996`。Windows 下复现文件的 SHA-256 为 `a95745b1a4dd5763b7f542d29338d159a3627946f987e544181216154239da1a`。换行符不同会改变文件哈希。

## 回归测试

```powershell
python -B tests/run.py
python -B tests/run.py .. --full
```

第一条不需要课程数据，穷举核对 1400 组匹配并测试约束检查。第二条还会重新编译、生成并检查六道题，测试继续搜索、合并和随机练习数据。若本地有 `choices.json`，还会复现最终方案并逐字节对比提交文件。测试在独立临时目录运行。
