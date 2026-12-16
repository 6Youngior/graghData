<h1 align="center">BSBI · 有向图上的精确可达查询</h1>

<p align="center">
  <i>Bidirectional Signature Bit Index</i><br>
  复旦大学《图数据管理与挖掘》课程项目
</p>

<p align="center">
  <a href="docs/final/visualization/bsbi.mp4"><img width="694" src="docs/final/assets/bsbi-video-cover.svg" alt="播放 BSBI 方法短片（3 分 26 秒）：从候选枚举到直接查表"></a>
</p>

<p align="center">
  <a href="docs/final/results/summary.json"><img src="docs/final/assets/kreach-vs-ours.svg" alt="K-Reach 与 Ours 在三张图上的查询耗时和部署索引大小"></a>
</p>

<p align="center">
  <strong><a href="docs/final/visualization/index.html">交互演示</a></strong> ·
  <a href="docs/final/visualization/bsbi.mp4">演示短片</a> ·
  <a href="docs/final/slides/talk.pdf">期末汇报 PDF</a> ·
  <a href="docs/final/slides/talk.pptx">PowerPoint</a> ·
  <a href="docs/final/report/report.pdf">课程报告</a> ·
  <a href="code/fixed_k/README.md">实验复现</a>
</p>

## Problem

在静态、无权的有向图上，建索引时固定跳数上限 `k`。每次给两个顶点，只问：**从起点沿箭头走，最多经过 `k` 条边，能到终点吗？** 不需要返回路径或最短距离。

每次跑截断 BFS 会反复搜索；给所有点对都存一位，空间又随顶点数平方增长。BSBI 要解决的是：在查询频繁时，怎样提前算出精确答案，又不为每个点对单独存一份？

## Method

[![图中 a 到 u 至少需要三跳，c 到 u 只需两跳。看右表最后一列，两个答案分别为 0 和 1。](docs/final/assets/bsbi-query.svg)](docs/final/visualization/index.html)

BSBI（固定预算双向签名位索引）分别对起点和终点分组。在上图中，四对顶点 `a → u`、`a → v`、`b → u`、`b → v` 共用右表中的一个蓝色格子。

- **出邻居相同的起点共享一行。** `a` 和 `b` 的第一步都只能走到 `p`。从第二步起，后续选择完全相同。
- **入邻居相同的终点共享一列。** 进入 `u` 和 `v` 的最后一步都来自 `q`。能到其中一个，就能走同样多的步数到另一个。

先标出一跳直达的目标。每多给一跳，就保留上一轮的答案，并把各出邻居在上一轮的答案按位 OR 进来。算到固定的 `k` 后，再合并答案完全相同的行。例如把上限放宽到三跳，`a` 和 `c` 走一到三步能到达的顶点就完全相同，都是 `p、q、u、v`。查询时，按两端的组号查表即可。

表里只存走 **1 到 k 步** 的答案。零跳要单独比较原始顶点：`a → a` 为真，`a → b` 为假，即使它们共享一行。

## Experiment

首图比较同机运行的无剪枝 K-Reach（Hybrid）与 BSBI；下表另与期中剪枝方案比较。

在三张 SNAP 有向图上分别测试 `k = 2、4、6`，共核对 **443,170 次查询**，BSBI 的答案均与广度优先搜索（BFS）一致。

下表固定 `k = 4`，以期中剪枝方案 Dominance 为基线。每张图选部署空间最小的可用 BSBI 布局，在同一 CPU 核心上预热后，测量 30,000 条乱序查询的批量吞吐量。

| 数据集 | BSBI 布局 | 基线索引 | BSBI 索引 | 吞吐倍数 |
| :--- | :--- | ---: | ---: | ---: |
| Wiki-Vote | Dict | 2.01 MiB | 0.65 MiB | **9.97×** |
| Gnutella31 | Sparse16 | 22.99 MiB | 15.71 MiB | **1.73×** |
| Email-EuAll | Dict | 34.74 MiB | 9.67 MiB | **5.40×** |

固定 `k = 4`，相比每个点各占一行一列，三张图的最终索引少了 **60.4%–86.9% 的行**、**33.8%–90.3% 的列**。[查看分组与去重的逐步变化](docs/final/README.md#行列缩减)。

BSBI 并不总是最省空间的方案。Gnutella31 上，另一种基线 Hybrid16 只占 12.38 MiB，比 BSBI Sparse16 的 15.71 MiB 更小；后者的查询吞吐量则是前者的 1.41 倍。

**适用范围**　图和跳数上限固定、查询频繁时，建表开销更容易摊薄。图或上限改变后需重建索引，最坏情况下索引空间可能达到二次规模。

[实验数据](docs/final/results/summary.json) · [原始计时](docs/final/results/runs.jsonl.gz) · [SHA-256 校验](docs/final/results/checksums.sha256) · [逐页讲稿](docs/final/slides/notes.md) · [期末材料与源码](docs/final/README.md)

## Replay

**交互演示。** [下载独立 HTML](docs/final/visualization/index.html)，在 GitHub 文件页选择 **Download raw file**。打开后切到「自由查询」，把上限从 2 跳改成 3 跳，观察 `a → u` 的答案如何从 0 变成 1。

**快速自测。** 在 Linux x86-64 上，从仓库根目录编译 [C++17 实现](code/fixed_k/fixed_k.cpp) 并运行自测，无需下载数据集。

```bash
g++ -O3 -march=native -std=c++17 code/fixed_k/fixed_k.cpp -o /tmp/bsbi
/tmp/bsbi selftest
```

预期输出：

```json
{"graph_k_instances":16388,"query_instances":2997684,"errors":0}
```

[复现三张图的实验](code/fixed_k/README.md) · [查看实验脚本](code/fixed_k/run_experiments.py)

<details>
<summary>期中归档：K-Reach 与边界支配剪枝</summary>

期中复现了 [K-Reach（PVLDB 2012）](https://vldb.org/pvldb/vol5/p1292_jamescheng_vldb2012.pdf#page=1)，按剩余跳数和方向删除冗余候选。在 [Gnutella31 的一条查询](visualization/README.md)中，剪枝前后都要查 13 次。期末的 BSBI 把这项工作移到建表阶段，查询时不再枚举候选点对。

- **汇报**：[完整版 PDF](docs/第十三组-期中汇报.pdf) · [无附录版 PDF](docs/第十三组-期中汇报-无附录版.pdf) · [讲稿与答辩](docs/十分钟讲稿与答辩.md)
- **演示**：[交互网页](visualization/index.html) · [演示视频](visualization/方法对比.mp4) · [对比动画](visualization/查询对比.gif)
- **研究**：[论文精读](docs/paper_review/K-Reach精读.md) · [方法说明](docs/方法说明.md) · [实验报告](docs/实验报告.md) · [文档目录](docs/README.md)
- **复现**：[Beamer 源码](docs/slides/report.tex) · [复旦主题与排版](docs/模板与排版说明.md) · [期中原版复现命令](https://github.com/6Youngior/graghData/blob/f2a1e7b2eda3150d60269b898784b30de37af834/README.md#复现)

</details>
