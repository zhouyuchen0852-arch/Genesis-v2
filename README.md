# 创世录 · Genesis

同一 Git 仓库下有两个独立项目。可在 VS Code 里单独打开任一目录，或将整个子目录复制到其他位置。各自的源码、配置、测试、说明和构建任务都在目录内。

| 项目 | 启动入口 | 功能 |
|---|---|---|
| [C++ 桌面版](cpp/README.md) | [cpp/Genesis.cmd](cpp/Genesis.cmd) | Windows x64 桌面程序、三维多体引力演化、物理实验室、关系图谱 |
| [Node.js 网页版](nodejs/README.md) | [nodejs/index.html](nodejs/index.html) | 离线网页、物理实验室、关系图谱、本地 HTTP 服务 |

## 独立构建与测试

以下命令从仓库根目录执行。只使用其中一个项目时，运行对应的一组即可。

### C++ 桌面版

已有构建产物时，双击 `cpp/bin/Genesis.exe` 即可启动。源码构建需要 MinGW-w64 和 mingw32-make，第三方源码随项目提供。

~~~powershell
mingw32-make -C cpp -j4 all
mingw32-make -C cpp -j4 test
.\cpp\bin\Genesis.exe
~~~

### Node.js 网页版

可以直接打开离线页面。重新生成页面或运行测试需要 Node.js 18 及以上版本，无需安装第三方包。

~~~powershell
npm --prefix nodejs run build
npm --prefix nodejs test
npm --prefix nodejs start
~~~

## 配置和存档

- 两边各自维护 `world.json`、`structure.json`、`world.schema.json` 和 `test/reference.json`。编辑、构建或测试只使用所在项目的文件。网页构建生成的 HTML 和 Schema 只写入 `nodejs/`。
- 需要交换实验时，可手动导出并导入世界配置或图谱备份。C++ 个人图谱位于 `cpp/native/local-graph.json`，该文件已忽略。多体演化快照由桌面版和其命令行工具使用。
- 网页的本机笔记按访问路径存储。通过本地服务使用时可沿用原来的地址。直接打开本地 HTML 后若看不到原笔记，可临时把 `nodejs/index.html` 复制到以前的 `Genesis/index.html` 位置，用原浏览器打开并点击「备份图谱」，再从新页面导入。

## 可选的跨版本核对

[tools/compare.mjs](tools/compare.mjs) 只在同时拥有两份项目并已编译 C++ 检查工具时使用。它对比 100 组静态物理算例的结果、依赖和诊断，使用各自的校准样本，测试数据写入系统临时目录。任一项目的日常构建和测试都不调用它。

~~~powershell
node tools/compare.mjs
~~~
