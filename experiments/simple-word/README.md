# 单栏 Word 版式样稿

`sample.docx` 是一份一页的虚构归档记录。它包含居中标题和副标题、重复使用的小标题样式、两端对齐和首行缩进、固定行距、段间距、局部粗体和斜体、文字颜色、自动编号清单和右对齐落款。

`sample.tex` 手工调用 `sample-style.sty` 中的命令。内容保留在参数中，两处小标题共享 `\ArchiveHeading`，编号由 `ArchiveChecklist` 生成。样式中的基线间距按这份样稿校准。

## 重跑

在本目录运行以下命令。需要 Tectonic 和宋体、黑体、Times New Roman。

```powershell
tectonic -X compile --untrusted sample.tex
tectonic -X compile --untrusted sample-edited.tex
```

Word 基准用 Microsoft Word 导出。改稿在首段正文末尾追加「归档完成后，资料组将检查共享目录中的文件，并在交付记录中更新版本状态。」其他内容和格式保持一致。本机的 `comparison.pdf` 并排展示原稿和改稿。

## 结果

两边均为一页。原稿 10 行，改稿 11 行。忽略空格后，各行文字相同。两版的对应行基线最大相差约 0.7 PDF pt。首段行尾标点和混排字距仍有横向差异。
