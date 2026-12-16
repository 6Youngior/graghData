# BSBI · 固定预算双向签名位索引

[项目首页](../../README.md) · [期末汇报 PDF](slides/talk.pdf) · [PowerPoint](slides/talk.pptx) · [逐页讲稿](slides/notes.md) · [课程报告 PDF](report/report.pdf)

## 从候选枚举到查表

临时换教室，离上课只来得及转发两轮。先告诉 `a` 还是 `c`，才能让 `u` 在上课前收到通知？每一轮，已知情的同学都沿箭头把消息传给自己能直接联系的人。

[![七点有向图上的 BSBI 查询演示](visualization/preview.png)](visualization/index.html)

[交互演示](visualization/index.html) · [演示短片](visualization/bsbi.mp4) · [使用说明](visualization/README.md)

在 GitHub 的演示文件页选择 **Download raw file**，双击下载的 HTML 即可离线使用。切到「自由查询」，试试下面三组对照。

- **固定终点，改变起点。** 两跳内，`a` 到不了 `u`，而 `c` 可以经过 `q` 到达 `u`。对照可达表，看看答案存在哪里。
- **固定点对，改变上限。** `a → p → q → u` 需要三跳。把上限改为 3 后，`a` 和 `c` 的正长度可达集合相同，可以共享整行。
- **检查零跳。** `a` 和 `b` 的出邻居相同，但 `a → a` 和 `a → b` 的答案不同。零跳必须比较原始顶点，不能比较组号。

## 如何读实验结果

三张 SNAP 图分别取 `k = 2、4、6`。每张图、每个上限均先按部署数组字节数选择最小的可用 BSBI 布局，不按查询时间选型。

固定 `k = 4`，在同一 CPU 核心与编译环境下，每张图预热后测量 30,000 条乱序查询。相对期中剪枝方案 Dominance，Wiki-Vote、Gnutella31 和 Email-EuAll 的吞吐量分别为基线的 **9.97、1.73、5.40 倍**。这些是批量结果，不能等同于线上单次请求的延迟。

### 行列缩减

下表固定 `k = 4`，采用主实验为每张图选定的 BSBI 布局。「原始」按每点一行一列计算；「分组后」分别按相同出邻居和入邻居分组；「最终」是固定跳数的答案算完并去重后的逻辑尺寸。

| 数据集 | 主实验布局 | 行：原始 → 分组后 → 最终 | 列：原始 → 分组后 → 最终 |
| :--- | :--- | ---: | ---: |
| Wiki-Vote | Dict | 7,115 → 4,742 → **2,819**（少 60.4%） | 7,115 → 2,380 → **2,369**（少 66.7%） |
| Gnutella31 | Sparse16 | 62,586 → 16,354 → **16,353**（少 73.9%） | 62,586 → 41,446 → **41,446**（少 33.8%） |
| Email-EuAll | Dict | 265,214 → 36,509 → **34,640**（少 86.9%） | 265,214 → 26,282 → **25,669**（少 90.3%） |

百分比均相对原始行列数，不是索引字节降幅。构建过程在算完固定 `k` 的答案后合并完全相同的行；Dict 还合并相同的最终答案列，Sparse16 保留分组后的列数。[原始实验数据](results/summary.json)。

**Gnutella31 上的取舍**　表中四个布局里，Hybrid16 最省空间。由 Sparse16 改为 Inline，部署索引只增加约 1.14 MiB，批量吞吐量就与 K-Dense 接近。

| 布局 | 部署索引 | 批量计时折算（ns/查询） |
| :--- | ---: | ---: |
| K-Reach · Hybrid16 | 12.38 MiB | 150.61 |
| BSBI · Sparse16 | 15.71 MiB | 107.11 |
| BSBI · Inline | 16.85 MiB | 29.61 |
| K-Reach · Dense | 156.52 MiB | 30.68 |

## 实现与复现

- **算法**：[C++17 实现](../../code/fixed_k/fixed_k.cpp) · [编译、自测与复跑](../../code/fixed_k/README.md) · [实验驱动](../../code/fixed_k/run_experiments.py)
- **数据**：[实验汇总](results/summary.json) · [原始计时](results/runs.jsonl.gz) · [SHA-256 校验](results/checksums.sha256)
- **汇报**：[Beamer 源码](slides/talk.tex) · [编译与导出](slides/README.md)
- **报告**：[LaTeX 源码](report/report.tex) · [编译说明](report/README.md)

[全部文档与期中归档](../README.md)
