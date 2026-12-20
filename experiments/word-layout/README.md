# Word 版式对照

取《局部与场级残差协同校正的风电功率预测》的题头、摘要、脚注和开头的双栏正文。基准由本机 Microsoft Word 从 DOCX 重新导出。LaTeX 源码用同一套命令编译原稿和改稿，改稿仅在中文摘要中追加一句。

`word-layout.sty` 负责段落样式、行距、脚注和分栏。例如 `\MSChineseAbstract{正文}` 负责摘要的标签和格式，调用处只写正文。行和页由 XeTeX 排版。样式中的标题间距、脚注留量和中西文间距按样稿校准。

## 重跑

在本目录运行下列命令。使用 Tectonic 和本机的宋体、楷体、黑体、Times New Roman。

```powershell
tectonic -X compile --untrusted paper.tex
tectonic -X compile --untrusted paper-edited.tex
```

`paper.tex`、`paper-edited.tex` 和 `comparison/` 保存在本机。它们含有本地参考稿的内容。

## 结果

坐标是从 PDF 页面顶边到文字基线的距离，单位为 PDF pt。

| 检查项 | Word | LaTeX |
| --- | --- | --- |
| 中文摘要行数（原稿 → 改稿） | 6 → 7 | 6 → 7 |
| 英文摘要行数 | 14 | 14 |
| 英文关键词末行（原稿 → 改稿） | 第 1 页 → 第 2 页 | 第 1 页 → 第 2 页 |
| 双栏首标题原稿 | 第 2 页，76.0 pt | 第 2 页，75.9 pt |
| 双栏首标题改稿 | 第 2 页，92.0 pt | 第 2 页，91.5 pt |

中文摘要原稿有四行的断点相同，最后两行在「为」字处分歧。英文摘要和双栏正文还有多处换行差异，改稿后的双栏内容分配也不同。本次结果确认局部样式和一次跨页行为可以复现，逐行一致未通过。
