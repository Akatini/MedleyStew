# MedleyStew

笔记编辑器使用 C++、CMake 和 Qt 6 Widgets。启动后可以编辑《文档归档记录》，或新建一份笔记。

## 段落样式

- 点击顶部「样式」展开样式库。在段落中放置光标，或选中多段文字，再点击正文、标题、副标题、小标题、落款或编号清单。
- 「编辑小标题样式」修改该笔记中所有小标题的中文字体和字号。笔记保存为可独立编译的 `.tex`，也可以从 UTF-8 `.txt` 开始编辑。
- 「编辑 → 编辑 LaTeX 源码」可修改正文命令和小标题参数。当前支持本版本生成的模板和命令。
- 「文件 → 导出 PDF」用随程序部署的 Tectonic 和离线资源包编译当前的 LaTeX。排版使用本机的宋体、黑体、楷体和 Times New Roman。

## 审阅

点击顶部「审阅」，切换「LaTeX 源码」和「PDF 渲染」。勾选「并排对比」时，左侧可以继续编辑，右侧源码随输入更新，PDF 在输入停顿后重新排版。取消勾选时，预览占满正文区。点击「返回编辑」回到原来的正文和光标位置。

PDF 审阅和导出使用程序目录中的 `tex-runtime/bundle.zip`，支持当前内置笔记模板离线编译。预览编译超时会保留最近一次生成的 PDF，并提供重试入口。

PDF 预览每次绘制当前页。全文重新分页后，预览会跟到刚编辑的段落所在页。也可以用上一页、下一页或页码跳转。手动翻页优先于当前正在进行的预览更新，保存笔记会立即触发尚未完成的更新。

## 构建

需要 CMake 3.21 及以上、支持 C++20 的编译器、zlib，以及与编译器匹配的 Qt 6.5 及以上版本（Widgets 和 PDF Widgets）。Windows 上使用 MSYS2 的 UCRT64 环境时，Qt 软件包为 `mingw-w64-ucrt-x86_64-qt6-base` 和 `mingw-w64-ucrt-x86_64-qt6-pdf`。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
.\bin\MedleyStew.exe
```

构建配置集中在根目录的 `CMakeLists.txt`。Windows 上，`cmake --build` 会编译程序，并把可执行文件、Tectonic 和经验证的离线资源包部署到 `bin/`。构建文件留在 `build/`。首次构建会复用开发机已有的 TeX 发行资源，只有缺资源时才在构建阶段下载。

可用 `-DMEDLEYSTEW_TECTONIC_EXECUTABLE=<路径>` 指定引擎，用 `-DMEDLEYSTEW_TEX_BUNDLE=<ZIP 路径>` 提供已准备好的离线包。默认资源来自 Tectonic 官方的 v33 bundle。构建会用样稿验证本地资源包，并生成随程序部署的 LaTeX 格式缓存。交付时需要保留 `bin/` 中的运行依赖及 `tex-runtime/`。

编辑区即时显示段落样式，页面断行和分页以 LaTeX 导出的 PDF 为准。使用默认样式，以 [单栏 Word 版式样稿](experiments/simple-word/README.md) 对照应用生成的 LaTeX。原稿均为 10 行，首段增加同一句话后均为 11 行。忽略空格后各行文字一致，基线最大相差约 0.7 PDF pt。中英混排字距和行尾标点仍有横向差异。
