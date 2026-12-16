# 固定 k 的精确可达性查询

复旦大学《图数据管理与挖掘》第十三组期末汇报。

- [投影版 PDF](talk.pdf)：矢量文字、公式和图形，适合全屏展示。
- [PowerPoint 放映版](talk.pptx)：每页由 PDF 整页转图，避免在不同电脑上发生字体替换。演讲者备注可编辑，页面中的文字和图形请改 [Beamer 源文件](talk.tex)。
- [逐页讲稿和答辩备注](notes.md)：正文第 1 至 11 页，建议用时 9 分 30 秒。第 12 至 21 页按问题选讲。

讲述顺序是：用一张五点图定义查询，解释期中剪枝为什么没有普遍提速，展示两个方向的顶点分组和正长度传播，再比较三张真实图上的查询耗时、建表时间、空间成本。第 11 页为正文结尾。

## 修改与编译

使用仓库已有的 [FDU Beamer 主题](../../slides/vendor-fdu/beamerthemefdu.sty) 和 [校徽资源](../../slides/resources/)。从仓库根目录运行：

```sh
cd docs/final/slides
python3 sync_metrics.py
xelatex -no-shell-escape -halt-on-error -interaction=nonstopmode talk.tex
xelatex -no-shell-escape -halt-on-error -interaction=nonstopmode talk.tex
```

需要 Python 3、含 ctex、Beamer、TikZ 与 Latin Modern 的 TeX Live，以及中文字体。发布版使用 Noto Sans CJK SC 和 Liberation Sans。Windows 可回退到微软雅黑与 Arial。换字体后请检查换行和公式。

| 修改内容 | 文件 |
| --- | --- |
| 题目、样式、页序 | [talk.tex](talk.tex) |
| 问题、期中对照、五点图 | [problem.tex](problem.tex)、[figures.tex](figures.tex) |
| 分组、零步反例、正长度递推 | [method.tex](method.tex) |
| 实验图表与结论 | [evaluation.tex](evaluation.tex) |
| 答辩页：条带、四种存储布局、补充实验与文献 | [backup.tex](backup.tex) |
| 数据宏与校验 | [metrics.tex](metrics.tex)、[sync_metrics.py](sync_metrics.py) |

## 核对实验结果

默认执行 `python3 sync_metrics.py`，只核对已提交的 [实验摘要](../results/summary.json) 与数据宏，不会重跑实验或修改文件。重新跑实验的方法见 [fixed_k](../../../code/fixed_k/README.md)。

若替换了实验摘要，执行 `python3 sync_metrics.py --write` 重新生成数据宏。随后人工复核结论、讲稿、运行环境和引用，重新编译 PDF。时间单位是预热后每批总耗时除以查询条数，先取进程内中位数，再取跨进程中位数；加速比按舍入前的数值计算。

更新 PowerPoint 时，可用 Poppler 的 `pdftoppm -scale-to-x 1728 -scale-to-y 972 -png talk.pdf page` 导出各页，在放映版中按页替换图片并同步备注。变更页序时一并调整讲稿。
