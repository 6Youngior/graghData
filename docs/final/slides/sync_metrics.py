"""Render Beamer metrics from the audited fixed-k summary. No third-party packages.

Run from any directory. The committed TeX is checked by default. Use --write after
a new benchmark, then review the narration, compile and inspect the new figures.
"""
import argparse
from hashlib import sha256
import json
import math
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
GRAPHS = {"wiki-Vote": ("Wiki-Vote", 7115, 103689),
          "p2p-Gnutella31": ("Gnutella31", 62586, 147892),
          "email-EuAll": ("Email-EuAll", 265214, 418956)}
LAYOUTS = {"bsbi-dense": "Dense", "bsbi-sparse16": "Sparse16",
           "bsbi-inline": "Inline", "bsbi-dict": "Dict"}
BASE = "k-dominance"
SHUFFLED = "shuffled_30k_ns"
UNIFORM = "heldout_uniform_ns"
FRONTIER = "heldout_frontier_ns"
MIB = 2 ** 20


def require(ok, why):
    if not ok:
        raise ValueError(why)


def table(line):
    return " & ".join(line) + r"\\"


def emphasis(s):
    return r"\T{" + s + "}"


def rate(x):
    return f"{x:.2f}" + r"$\times$"


def sec(x):
    return f"{x:.3f}" if x < 1 else f"{x:.2f}"


def scale(n):
    if n >= 100_000_000:
        return f"{n/1e8:.2f} 亿"
    if n >= 10_000:
        return f"{n/1e4:,.0f} 万"
    return f"{n:,}"


def generate(path):
    binary = path.read_bytes()
    data = json.loads(binary)
    require(data["schema_version"] == 1, "Unexpected summary version")
    index = {(r["dataset"], r["k"], r["variant"]): r for r in data["results"]}
    require(len(data["results"]) == len(index), "Duplicate variant")
    selected = {(r["dataset"], r["k"]): r["candidate"] for r in data["comparisons"]}
    require("11 rounds" in data["protocol"]["query"], "Recheck round counts")
    require("smallest" in data["protocol"]["choice"], "Recheck selection rule")
    runs = data["protocol"]["seeds"]["repeats_k4"]

    def layout(d, k):
        candidates = [index[d,k,a] for a in LAYOUTS if index[d,k,a]["status"] == "ok"]
        best = min(candidates, key=lambda r: (r["build"]["index_bytes"], r["variant"]))
        if k == 4:
            require(best["variant"] == selected[d,k], f"{d}: layout rule mismatch")
        return best["variant"]

    def get(d, k, variant):
        row = index[d,k,variant]
        require(row["status"] == "ok", f"{d}, k={k}, {variant}: not built")
        require(row["correctness"]["errors"] == 0, "Wrong answers")
        require(row["process_repeats"] == (runs if k == 4 else 1), "Process count mismatch")
        require(all(row["query"][w] > 0 and math.isfinite(row["query"][w])
                    for w in [UNIFORM, FRONTIER, SHUFFLED]), "Invalid timing value")
        return row

    macros = {"MainComp": "Hybrid 加剪枝",
              "ProtocolDesc": f"每个配置独立运行 {runs} 次，单线程预热后各测 11 轮"}
    main_speed, uni_speed, hard_speed = [], [], []
    main_time, mem_ratio, choices = [], [], []
    coverage = 0
    candidate_queries = []
    breakeven, serial = [], []
    sensitivity = []
    for d, suffix, first, second in zip(GRAPHS, "ABC", "ACE", "BDF"):
        name, n, m = GRAPHS[d]
        require((n,m) == (data["datasets"][d]["n"], data["datasets"][d]["m"]), f"{d}: graph changed")
        work = data["workloads"][d]["4"]
        require(work["corner"]["instances"] == work["corner"]["diagonal"] == 128, "Recheck self-queries")
        require(work["heldout_uniform"]["instances"] == work["heldout_frontier"]["instances"] == 10000, "Recheck held-out sizes")
        require(work["archive"]["instances"] == 30000, f"{d}: check archive")
        for w in ["heldout_uniform","heldout_frontier"]:
            require(work[w]["excluded_pair_overlap"] == 0, "Held-out pairs overlap")
        require(work["heldout_frontier"]["instances"] == work["heldout_frontier"]["positives"] * 2,
                "Unbalanced frontier")
        picked = layout(d, 4)
        choices.append(LAYOUTS[picked])
        ref, bs = get(d,4,BASE), get(d,4,picked)
        require(ref["correctness"]["checked"] == bs["correctness"]["checked"], "Counts differ")
        coverage += bs["correctness"]["checked"]
        br, by = ref["build"], bs["build"]
        x, y = ref["query"], bs["query"]
        candidate_queries.append(y[SHUFFLED])
        main_speed.append(x[SHUFFLED] / y[SHUFFLED])
        main_time.extend([x[SHUFFLED], y[SHUFFLED]])
        macros["Probe" + first] = f"{x[SHUFFLED]:.2f}"
        macros["Probe" + second] = f"{y[SHUFFLED]:.2f}"
        macros["Speed" + suffix] = f"{main_speed[-1]:.2f}"
        row = [name]
        for w, speeds in [(UNIFORM, uni_speed), (FRONTIER, hard_speed)]:
            speeds.append(x[w]/y[w])
            row += [f"{x[w]:.2f}",f"{y[w]:.2f}",emphasis(rate(speeds[-1]))]
        macros["Hard" + suffix] = table(row)
        row = [name]
        for key, fmt in [("index_bytes", lambda b: f"{b/MIB:.2f}"), ("seconds", sec),
                         ("peak_rss_bytes", lambda b: f"{b/MIB:.1f}")]:
            row.extend([fmt(br[key]), fmt(by[key])])
        macros["Cost" + suffix] = table(row)
        mem_ratio.append(by["index_bytes"] / br["index_bytes"])
        extra, saved = by["seconds"] - br["seconds"], x[SHUFFLED] - y[SHUFFLED]
        breakeven.append(math.ceil(extra * 1e9 / saved) if saved > 0 and extra > 0 else 0 if saved > 0 else None)
        # Include rejected layouts: trying them still costs build time.
        trial = sum(index[d,4,a]["build"]["seconds"] for a in LAYOUTS)
        serial.append(max(0, math.ceil((trial - br["seconds"]) * 1e9 / saved))
                      if saved > 0 else None)
        row = [name, f"{n:,}"] + [f'{bs["sizes"][s]:,}' for s in
                                ["source_classes", "target_classes", "result_rows", "result_cols"]]
        macros["Abl" + suffix] = table(row)
        row = [name]
        for a in LAYOUTS:
            if index[d,4,a]["status"] != "ok":
                require(index[d,4,a]["status"] == "budget_rejected", "Review non-budget failure")
                row.append("超预算")
                continue
            r = get(d,4,a)
            pair = f'{r["build"]["index_bytes"]/MIB:.2f} / {r["query"][SHUFFLED]:.2f}'
            row.append(emphasis(pair) if a == picked else pair)
        macros["Layout" + suffix] = table(row)
        row = [name]
        for k in [2,4,6]:
            a = layout(d,k)
            speed = get(d,k,BASE)["query"][SHUFFLED] / get(d,k,a)["query"][SHUFFLED]
            if k != 4:
                sensitivity.append(speed)
            row += [LAYOUTS[a],rate(speed)]
        macros["Sens" + suffix] = table(row)
    macros["MainMax"] = f"{max(main_time):.2f}"
    macros["VerifiedCount"] = f"$k=4$：三图共核对 {coverage:,} 条，含 384 条同点查询，与 BFS 全部一致。"
    macros["LayoutChoice"] = "布局按空间选定，三图依次用 " + "、".join(choices) + "。加速比按原始值计算。"
    macros["UniformFinding"] = f"均匀采样时，加速比在 {rate(min(uni_speed))} 至 {rate(max(uni_speed))} 之间。两组点对都与归档查询没有重叠。"
    macros["AltFinding"] = f"阈值附近，新点对上的加速比在 {rate(min(hard_speed))} 至 {rate(max(hard_speed))} 之间。"
    macros["SecondaryFinding"] = f"作为补充，$k=2$ 和 $k=6$ 时，打乱重放的加速比在 {rate(min(sensitivity))} 到 {rate(max(sensitivity))} 之间。每个配置仅测一个进程。"
    macros["CostFinding"] = "三图索引大小分别为基线的 " + "、".join(f"{r*100:.1f}" + r"\%" for r in mem_ratio) + "。"
    macros["Caveat"] = "构建时间只计表中选定的布局，不计读图和生成顶点覆盖。峰值取各进程的最高常驻内存，含输入图和临时工作区。"
    email = get("email-EuAll",4,layout("email-EuAll",4))
    macros["AblFinding"] = f'Email-EuAll 的 {GRAPHS["email-EuAll"][1]:,} 个起点只需 {email["sizes"]["result_rows"]:,} 种答案行。'
    macros["TradeFinding"] = "绿色为最小布局。空间最省的布局未必查询最快。"
    p = "p2p-Gnutella31"
    inline = get(p,4,"bsbi-inline")
    kd = get(p,4,"k-dense")
    narrow = get(p,4,"k-hybrid16")
    macros["MainFinding"] = f"与剪枝基线相比，三张图的加速比为 {rate(min(main_speed))} 至 {rate(max(main_speed))}。"
    macros["DenseLimit"] = f'Gnutella31 上，稠密核心表更快（{kd["query"][SHUFFLED]:.2f} 纳秒），但需要 {kd["build"]["index_bytes"]/MIB:.2f} MiB。'
    macros["LayoutLimit"] = (f'Gnutella31 的 Inline 用 {inline["build"]["index_bytes"]/MIB:.2f} MiB，平均每条 {inline["query"][SHUFFLED]:.2f} 纳秒。'
                             f'核心稠密表 K-Dense 用 {kd["build"]["index_bytes"]/MIB:.2f} MiB，平均每条 {kd["query"][SHUFFLED]:.2f} 纳秒。')
    others = {"k-hybrid": "Hybrid", BASE: "Hybrid 加剪枝", "k-join": "有序求交",
              "k-hybrid16": "Hybrid16", "k-dominance16": "剪枝加窄编号",
              "k-dense": "K-Dense", "k-dense-dominance": "K-Dense 加剪枝"}
    rows = []
    for v, label in others.items():
        row = [label] + [f"{get(d,4,v)['query'][SHUFFLED]:.2f}" for d in GRAPHS]
        rows.append(table(row))
    rows.append(table([emphasis("BSBI")] + [emphasis(f"{t:.2f}") for t in candidate_queries]))
    macros["OtherRows"] = "\n".join(rows)
    macros["OtherFinding"] = f'Gnutella31 上，Hybrid16 仅占 {narrow["build"]["index_bytes"]/MIB:.2f} MiB，K-Dense 则比主表的 Sparse16 更快。'
    require(choices[1] == "Sparse16" and all(x == 0 for x in breakeven) and serial[1] and
            kd["query"][SHUFFLED] < candidate_queries[1], "Review conclusions against new run")
    macros["MainConclusion"] = ("在这三张图上，选定布局后，BSBI 的构建和查询都快于剪枝基线。"
                                f"若四种布局都试一遍，Gnutella31 需约 {scale(serial[1])}条查询才能收回额外的构建时间。")
    out = ["% Generated by sync_metrics.py from ../results/summary.json.",
           "% SHA-256: " + sha256(binary).hexdigest()]
    out.extend(r"\newcommand{" + chr(92) + name + "}{" + value + "}" for name, value in macros.items())
    return "\n".join(out) + "\n"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--summary", type=Path, default=HERE.parent / "results" / "summary.json")
    p.add_argument("--write", action="store_true")
    args = p.parse_args()
    expected = generate(args.summary)
    target = HERE / "metrics.tex"
    if args.write:
        target.write_bytes(expected.encode("utf-8"))
    elif expected != target.read_text(encoding="utf-8"):
        sys.exit("metrics.tex differs from summary.json. Rebuild and review the slides.")
    print("Metrics checked against", args.summary.name)


if __name__ == "__main__":
    main()
