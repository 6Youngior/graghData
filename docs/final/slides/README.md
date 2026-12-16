# 期末汇报：固定 k 的精确可达性查询

- [投影 PDF](talk.pdf)：复旦 Beamer 原版主题编译，文字、公式与图形均为矢量。
- [PowerPoint 放映版](talk.pptx)：保留 Beamer 分页和排版，逐页演讲者备注可编辑。需修改版面时请改 LaTeX 源文件。
- [逐页讲稿与答辩备忘](notes.md)：从换教室通知问题讲起，顺序为 Problem、Method、Experiment、Conclusion。正文结论为最后一页。

## 编译

在仓库根目录执行：

```sh
cd docs/final/slides
python3 sync_metrics.py
xelatex -no-shell-escape -halt-on-error -interaction=nonstopmode talk.tex
xelatex -no-shell-escape -halt-on-error -interaction=nonstopmode talk.tex
```

用 XeLaTeX、ctex、TikZ。主题和校徽复用仓库的 [Fudan Beamer](../../slides/vendor-fdu/) 与 [资源](../../slides/resources/)，主题源文件未改。西文支持 Liberation Sans、Arial，中文支持 Noto Sans CJK SC、微软雅黑；缺少这些字体时回退到 TeX Live 的字体。

[实验摘要](../results/summary.json)是数据页的来源，`sync_metrics.py` 默认仅校验。替换实验摘要时，用 `--write` 重建 `metrics.tex`，再人工核对口播、论断和图表，重编两遍。实验本身的复现方法见 [fixed_k 文档](../../../code/fixed_k/README.md)。
