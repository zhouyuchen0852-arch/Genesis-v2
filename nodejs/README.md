# 创世录 · Node.js 网页版

这个项目将本源宇宙的层级、参数、方程和错误检查分开管理。参考配置包括 28 个结构节点、8 个计算模型、38 个参数和 39 条公式。它计算给定条件下的物理量，不自动推进历史。环境、生命和文明只保留分类。

## 第一次使用

- **浏览器**　用现代浏览器打开 [index.html](index.html)。无需联网或安装依赖。首次进入显示关系图谱。切换到「物理实验室」，点击「半径翻倍」观察重力变化，再点「模拟公式错误」验证量纲检查。改动存在当前页面内，关闭前请「导出配置」。导出的 JSON 包含数值、方程和格式版本。结构树随工程保存。
- **VS Code**　打开包含 `package.json` 的本目录。需要 Node.js 18 或更新版本，不用安装 npm 包。打开 [world.json](world.json) 修改参数或公式。悬停字段可看说明和单位。按 Ctrl+Shift+B（macOS 为 Cmd+Shift+B）检查当前世界。其余操作可用「终端 → 运行任务」选择。
- **本机运行**　若浏览器阻止本地 HTML，在工程目录执行 `node serve.mjs`，访问终端显示的地址。只监听本机，默认端口 3000。按 Ctrl+C 停止。也可以选择「本机启动实验室」任务，它会先构建页面。
- **数学说明**　阅读 [PDF 手册](docs/physics.pdf) 或打开 [Markdown 源文档](docs/physics.md) 使用 VS Code 的 Markdown 预览。

## 图谱管理

- 打开 [图谱指南](docs/atlas.md) 查看操作、数据保存和 Obsidian 导出说明。图谱和实验室使用相同的参数、公式与校验结果。
- [src/graph.mjs](src/graph.mjs) 从结构树、公式和个人数据构建关系网络。[web/graph-view.js](web/graph-view.js) 负责布局与绘制，[web/graph-ui.js](web/graph-ui.js) 负责节点管理。
- 在 VS Code 运行「导出 Obsidian 笔记库」，或执行 `node vault.mjs`，把工程当前配置导出到新目录。运行 `node vault.mjs genesis-atlas.json` 可包含从浏览器备份的个人笔记和关联。已有目录不会被覆盖。

## 修改与复核

在工程根目录执行下列命令。推荐先检查配置，再运行测试，最后生成页面。

~~~sh
node check.mjs
node --test
node build.mjs
~~~

- `node check.mjs path/to/world.json` 检查指定实验配置和工程的结构树。加 `--json` 输出结果、诊断和直接依赖。若 `ok` 为 false，请忽略局部计算值。加 `--strict` 会让提醒也产生非零退出码。退出码 0 表示通过，1 表示未通过，2 表示读取或解析失败。
- `node --test` 主要针对固定参考样本和刻意构造的反例。当前实验是否符合约束，请以 `node check.mjs` 为准。
- `node build.mjs` 根据工作配置、结构树和源代码重建 HTML 及 JSON Schema。浏览器刷新会丢失未导出的编辑。要在工程中继续浏览器实验，可用导出的配置替换已备份的 world.json，然后重新生成页面。
- 点击页面「恢复基准」会加载 [test/reference.json](test/reference.json)。这个文件代表校准样本，请与实验配置分开维护。「撤销」可恢复上一次编辑，最多保存 80 步。

## 定位要修改的内容

| 文件 | 作用 |
|---|---|
| [structure.json](structure.json) | 节点名称、父级和可选模型标识 |
| [world.json](world.json) | 数值 parameters 与公式 laws |
| [src/catalog.mjs](src/catalog.mjs) | 各组输入、输出、说明和 SI 单位向量 |
| [src/engine.mjs](src/engine.mjs) | 表达式解析、按依赖计算、量纲及物理约束 |
| [src/tree.mjs](src/tree.mjs) | 结构树根、父级、循环与模型挂载检查 |
| [test/physics.test.mjs](test/physics.test.mjs) | 基准数值、标度关系、边界与故障测试 |
| [web](web/) | 浏览器界面、样式与示意图源码 |

**添加节点**　在 structure.json 中增加唯一的小写标识，填入 name 和 parent。根节点 universe 是唯一允许 parent 为 null 的节点。每个计算模型必须且只能挂载一次。

**添加方程**　在目录的 outputs 添加字段、中文名和单位，在工作配置与参考配置的 laws 中分别加入表达式。若引入新的输入，同步更新 inputs、parameters 和输入限制。再添加一个量级测试和一个反例。最后检查、测试并构建。

**判断错误**　例如把 g 改为 `G*M/R` 会引起量纲错误，改为 `2*G*M/R^2` 会触发参考关系错误。仅改成 `M*G/(R*R)` 则会提示公式文本有变化，仍可计算。系统没有为所有结果都设置独立的解析解校验，检查通过不能代替实验验证。
