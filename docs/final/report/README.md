# 《图数据管理与挖掘》期末课程报告

**固定预算双向签名位索引：有向图上的精确 K-hop 可达性查询** · 第十三组

[阅读 PDF](report.pdf) · [LaTeX 正文](report.tex) · [结果表源文件](measurements.tex) · [冻结实验](../results/summary.json)

- 第 1–4 节从期中实验出发，给出可执行的递推式、七点示例、零跳反例和正长度关系的精确性证明。
- 第 5–6 节说明如何按目标分带、按前缀细分、选取输出编码，并区分位集工作区和进程峰值。
- 第 7–10 节给出工作负载、对照、跳数敏感性、构建开销和不利图上的压力测试。第 11 节讨论适用范围。

## 复核与编译

在本目录执行以下命令，第一条只使用 Python 3.10+ 标准库，不启动实验：

```sh
python build.py --check
python build.py
```

脚本核对 [校验文件](../results/checksums.sha256)、汇总和压缩的原始运行记录，复核查询数、错误计数和最小字节选择，重新计算表格、消融图及摊回阈值。
第二条命令会在临时目录内用 XeLaTeX 编译两遍，检查缺字、越界与未解析引用，然后更新 PDF 和 `measurements.tex`。
如需独立编辑，只复制 `report.tex` 和 `measurements.tex` 即可手工运行 `xelatex report.tex` 两遍。

推荐 TeX Live 2024 或更高版本（XeLaTeX、ctex/xeCJK、TikZ、booktabs、tabularx、multirow、caption、fancyhdr、hyperref、bookmark、fduthesis）及 Noto Serif CJK SC、Noto Sans CJK SC、Liberation Serif/Sans。
默认从 TeX 搜索路径加载 [fduthesis](https://ctan.org/pkg/fduthesis) 提供的 `fudan-name.pdf` 校名字样；缺少时使用文字排版。若系统未装 Noto CJK，正文回退到 Fandol。更换字体后请复查分页。
报告采用 A4 中文课程报告体例，封面信息层级参考[复旦课程报告社区模板](https://github.com/huanhongxin/fudan-course-report-template)，并非学校指定格式。沿用本仓库期中材料的课程名及小组署名。

本次编译用的是 Xiangdong Zeng 的 [fduthesis 0.9a](https://github.com/stone-zeng/fduthesis)（TeX Live 修订号 67231，[LPPL 1.3c 或更新版本](https://www.latex-project.org/lppl/lppl-1-3c/)）。只在编译时读取其中的校名文件，未复制模板或另行分发校标文件。可用 `kpsewhich fudan-name.pdf` 核实所用文件，本次校名文件的 SHA-256 为 `b67bc0ddce658ffb536c2cdf3522203927e5a7f82f27af977be06c841daaba2b`。

## 数据来源与改稿

- 表 1 对应[期中实验报告](../../实验报告.md)的归档 Numba 结果，不参与本次原生程序的速度比。
- 新实验表均由 `build.py` 从同一份汇总直接生成；完整变体与逐次记录位于 [results](../results/)。
- 复现实验见 [`code/fixed_k/`](../../../code/fixed_k/)。生成器锁定已审阅的 `summary.json` 的 SHA-256。若重新实验，应先核对实验协议及正文中的结论，再更新 `SUMMARY_SHA256` 并重新编译。不要只替换表格或把另一台机器的时间拼入当前表格。
