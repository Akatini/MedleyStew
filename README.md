# MedleyStew

笔记 Demo 使用 C++、CMake 和 Qt 6 Widgets。启动后直接编辑《文档归档记录》，也可以新建、打开和保存 UTF-8 文本笔记。

## 构建

需要 CMake 3.21 及以上、支持 C++20 的编译器，以及与编译器匹配的 Qt 6.5 及以上版本。确保当前终端能找到 Qt 和编译器。Windows 上使用 MSYS2 的 UCRT64 环境时，所需的 Qt 软件包为 `mingw-w64-ucrt-x86_64-qt6-base`。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
.\build\MedleyStew.exe
```

构建文件放在项目的 `build/`，可直接启动的本地 Demo 和运行依赖放在 `bin/`。

当前笔记使用纯文本。Word 版式对照和手写 LaTeX 样式见 [单栏 Word 版式样稿](experiments/simple-word/README.md)。
