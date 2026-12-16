# 固定跳数下的精确可达性查询

复旦大学《图数据管理与挖掘》课程项目 · 第十三组

**[期末汇报 PDF](docs/final/slides/talk.pdf) · [PowerPoint 放映版](docs/final/slides/talk.pptx) · [期末课程报告 PDF](docs/final/report/report.pdf) · [逐页讲稿](docs/final/slides/notes.md) · [实验复现](code/fixed_k/README.md)**

在一张静态、无权的有向图上，从起点 `s` 出发，最多走 `k` 条边，能否到达终点 `t`？当图和跳数上限固定、查询频繁时，可以把重复的判断预先合并。

## 期末项目 · 固定预算双向签名位索引（BSBI）

期中的 K-Reach 剪枝在查询时减少候选，但有些图上几乎没有可删的候选。BSBI 把工作移到建索引时：**出邻居完全相同的起点共享一行，入邻居完全相同的终点共享一列。**

例如，两篇论文引用了完全相同的文献。从任一篇出发，走第一步能到达的论文都一样，因此只需为这一组起点计算一次走 1 到 `k` 步的可达结果。查询时按起点组和终点组查表；原始起点和终点相同时，单独判定零跳可达。

### 实验结果

在三张 SNAP 有向图上分别取 `k = 2、4、6`，共核对 **443,170 条次查询**，BSBI 的判定均与广度优先搜索（BFS）一致。

下表固定 `k = 4`。每张图选部署空间最小的可用 BSBI 布局，与同机、同编译器下的期中剪枝方案（Dominance）比较。预热后测量打乱顺序的 30,000 条查询，加速比按批量吞吐计算。

| 数据集 | BSBI 布局 | 期中索引 | 期末索引 | 查询加速比 |
| --- | --- | ---: | ---: | ---: |
| Wiki-Vote | Dict | 2.01 MiB | 0.65 MiB | **9.97×** |
| Gnutella31 | Sparse16 | 22.99 MiB | 15.71 MiB | **1.73×** |
| Email-EuAll | Dict | 34.74 MiB | 9.67 MiB | **5.40×** |

速度与空间有取舍。例如在 Gnutella31 上，另一种基线 Hybrid16 只需 12.38 MiB，比表中的 Sparse16 更省空间，但后者的查询吞吐是前者的 1.41 倍。改变 `k` 需要重建索引；最坏情况下，索引空间仍可能达到顶点数的平方量级。

[完整实验结果](docs/final/results/summary.json) · [原始计时](docs/final/results/runs.jsonl.gz) · [结果校验](docs/final/results/checksums.sha256)

### 快速验证

在 Linux x86-64 上，从仓库根目录编译 [C++17 实现](code/fixed_k/fixed_k.cpp) 并运行自测：

```bash
g++ -O3 -march=native -std=c++17 code/fixed_k/fixed_k.cpp -o /tmp/bsbi
/tmp/bsbi selftest
```

[复现三张图的实验](code/fixed_k/README.md) · [汇报源码与编译](docs/final/slides/README.md) · [报告源码与编译](docs/final/report/README.md) · [期末材料总览](docs/final/README.md)

## 期中归档 · K-Reach 与边界支配剪枝

期中复现了 [K-Reach（PVLDB 2012）](https://doi.org/10.14778/2350229.2350247)，按剩余跳数和方向删除冗余候选。下列演示比较的是 K-Reach 与期中的剪枝方案。

- **汇报**：[完整版 PDF](docs/第十三组-期中汇报.pdf) · [无附录版 PDF](docs/第十三组-期中汇报-无附录版.pdf) · [讲稿与答辩](docs/十分钟讲稿与答辩.md)
- **演示**：[交互网页（下载后打开）](visualization/index.html) · [演示视频](visualization/方法对比.mp4) · [对比动画](visualization/查询对比.gif)
- **研究材料**：[论文精读](docs/paper_review/K-Reach精读.md) · [方法说明](docs/方法说明.md) · [实验报告](docs/实验报告.md) · [文档目录](docs/README.md)
- **复现**：[期中 Beamer 源码](docs/slides/report.tex) · [复旦主题与排版](docs/模板与排版说明.md) · [期中原版说明与复现命令](https://github.com/6Youngior/graghData/blob/f2a1e7b2eda3150d60269b898784b30de37af834/README.md#复现)
