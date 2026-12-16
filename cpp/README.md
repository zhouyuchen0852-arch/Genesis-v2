# 创世录 · C++ 物理实验室与世界图谱

Windows x64 原生桌面版。从 GitHub 下载源码后，按[从源码编译](#从源码编译)准备 MinGW-w64 和 mingw32-make，再双击 [Genesis.cmd](Genesis.cmd) 编译并启动。使用便携包时，完整解压后双击 `bin/Genesis.exe` 即可运行。

运行时无需浏览器、WebView、Node.js、网络或单独安装 MinGW。界面使用系统中文字体和 Direct3D 11，硬件初始化失败时尝试 WARP 软件绘制。

启动后进入「引力演化」，可对 2 至 64 个天体进行三维牛顿引力积分。另有「物理实验室」和「关系图谱」。原有 8 个代数模型、38 个参数、39 条公式继续按给定条件求解。数学推导和近似条件见 [物理手册](docs/physics.md)。

## 运行多体模拟

1. 默认打开双行星系统。按空格运行或暂停，右箭头单步。滚轮缩放，左键拖动平移，右键拖动旋转，双击天体跟随，F 返回全局。
2. 选择「源星与卫星」观察局部轨道，或选择「双体偏心轨道」观察近心点的速度变化。右侧可以编辑质量、半径、三维位置与速度，或添加、移除天体。
3. 底部显示能量、动量、角动量偏差和质心偏移。播放倍速与物理步长独立。切换页面和最小化均暂停演化。修改实验室参数后，点击「重新生成」将 G、Ms、M、a、R 用于预设。
4. 退出前请点「保存快照」，下次用「载入快照」继续。实验室配置与图谱备份不含演化状态。详见 [引力演化说明与数值验证](docs/dynamics.md)。

## 第一个实验

1. 在「物理实验室」进入「源星与轨道」，点击「半径翻倍」。表面重力从约 9.8203 降为 2.4551 m/s²，平均密度降为八分之一，公转周期保持不变。快捷按钮使用基准半径的两倍。
2. 点击「模拟公式错误」，检查栏应指出 g 的量纲不符。点击「撤销」恢复。再选中 g，在右栏输入 `2*G*M/R^2` 并应用。此式量纲正确，独立的重力关系检查仍会拦截错误的系数。
3. 点击「恢复基准」。选中任一数值或公式，在右栏修改并按回车或「应用修改」。输入使用 SI 单位，支持科学计数法。支持最多 80 步物理编辑撤销。
4. 点击「关系图谱」，搜索大写 G，切换「全部下游」查看引力常数对临界密度和物质密度的影响。滚轮缩放，拖动空白平移，双击节点切到局部。全局与结构视图拖动节点会固定位置。「重排」清除固定位置。手动关联与分类边不参与求值。

## 保存与恢复

- 每次启动读取 [world.json](world.json)、[structure.json](structure.json)、[native/catalog.json](native/catalog.json) 与 [test/reference.json](test/reference.json)。基准数据与工作配置分开维护。改动这些数据后重启即可。
- 实验改动留在内存。关闭前「导出配置」可保存通过检查的参数和公式。「导入」可重新打开。希望设为启动配置时，备份旧文件后将配置保存为工程根目录的 world.json。
- 「备份图谱」保存参数、公式、笔记、关联和固定位置，允许暂存有物理错误的实验。兼容旧版 genesis-atlas-1 文件。浏览器的本地笔记需要先从原页面备份再导入。布局算法有变化，旧坐标不合适时可重排。
- 笔记编辑后请点击「保存笔记」。个人图谱写入 native/local-graph.json，建议在可写目录使用。撤销只还原物理配置。「导出笔记库」在工程目录生成独立 Markdown 快照。允许编辑结构文件，结构根为 universe，每个模型须且只能挂载一次。

## 命令行

在工程根目录打开 PowerShell。

无窗口演化可在长时间运行时使用。快照文件需使用新名称。遇到步长过大或天体接触会暂停，保留上一个完整状态。

~~~powershell
.\bin\genesis-evolve.exe --preset triple --steps 10000 --save orbit.json
.\bin\genesis-evolve.exe --load orbit.json --steps 10000 --save orbit-next.json
~~~

原有配置检查和笔记导出命令如下。

~~~powershell
.\bin\genesis-check.exe
.\bin\genesis-check.exe .\world.json --json --strict
.\bin\genesis-check.exe .\genesis-atlas.json --vault .\MyUniverse
~~~

可传入配置或图谱备份。笔记库目标须为新目录。JSON 报告包含 ok、issues、values 和 deps。ok 为 false 时，局部求值仅供排错。退出码 0 表示通过，1 表示检查失败或严格模式存在提醒，2 表示文件、解析或命令错误。

## 从源码编译

源码版需要 Windows x64、支持 C++17 的 MinGW-w64 和 mingw32-make，已用 GCC 15.2 测试。第三方源码与许可随项目提供，包括 [Dear ImGui 1.92.5](native/third_party/imgui/LICENSE.txt) 和 [nlohmann/json 3.12.0](native/third_party/LICENSE.MIT)。构建与原生测试不下载依赖。首次构建也可双击 Genesis.cmd。

~~~powershell
mingw32-make -j4 all
mingw32-make -j4 test
./native/tests/longrun.ps1
.\bin\Genesis.exe
~~~

在 VS Code 中打开包含 `Makefile` 的本目录。默认构建任务编译桌面程序和命令行工具，默认测试任务执行原生回归测试。多体长期测试脚本使用 PowerShell 7。可以单独复制本项目，配置、校准样本和测试均在本目录内。

| 源码 | 职责 |
|---|---|
| [dynamics.cpp](native/dynamics.cpp) | 三维引力、六阶对称辛积分、舍入补偿、接近保护与守恒监测 |
| [orbit_io.cpp](native/orbit_io.cpp) 与 [evolve.cpp](native/evolve.cpp) | 高精度快照和命令行演化 |
| [orbit_view.cpp](native/orbit_view.cpp) | 演化时钟、交互视角、轨迹、实时误差和天体编辑 |
| [gravity_test.cpp](native/tests/gravity_test.cpp) | 解析轨道、步长收敛、可逆性和异常回滚测试 |
| [math.cpp](native/math.cpp) | 词法分析、表达式优先级、函数定义域、数值异常及量纲代数 |
| [engine.cpp](native/engine.cpp) | 输入约束、递归求值、缓存、循环检测与物理关系复核 |
| [catalog.json](native/catalog.json) | 模型、字段、单位与五维 SI 指数 |
| [atlas.cpp](native/atlas.cpp) | 树结构、关系、图谱校验和笔记导出 |
| [desktop.cpp](native/desktop.cpp) 与 [window.cpp](native/window.cpp) | 实验编辑器、图谱布局、Win32 与 Direct3D 11 |
| [test.cpp](native/tests/test.cpp) | 原生回归测试，逐项比对原引擎冻结的 [参考输出](native/tests/oracle.json) |

公式解释器只接受算术语法，支持 `+ - * / ^ ( ) pi sqrt ln exp`。数值使用 IEEE 754 双精度，禁止快速数学优化，关闭浮点乘加收缩。单位按 kg、m、s、A、K 顺序使用整数指数。加减须同量纲，对数和指数函数只接受无量纲输入。极端量级、相近数相减或超过双精度精确整数范围的计数仍可能损失精度。独立物理关系检查只覆盖部分结果，改写定律后仍应按模型假设验证。
