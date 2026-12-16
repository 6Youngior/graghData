#!/usr/bin/env python3
"""Rebuild the course report from the reviewed, frozen benchmark (Python 3.10+)."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
RESULTS = HERE.parent / 'results'
# The discussion in report.tex was reviewed against this exact snapshot.
SUMMARY_SHA256 = '99570f8c16f9b265bdb081b4decc2145c36d21fe73d75be716e84176eef88a9b'
GRAPHS = {'wiki-Vote': 'Wiki-Vote', 'p2p-Gnutella31': 'Gnutella31', 'email-EuAll': 'Email-EuAll'}
LAYOUTS = {'bsbi-dense': 'Dense', 'bsbi-inline': 'Inline', 'bsbi-dict': 'Dict', 'bsbi-sparse16': 'Sparse16'}
BASE = {'k-hybrid': 'Hybrid', 'k-dominance': 'Dominance', 'k-hybrid16': 'Hybrid16', 'k-dense': 'K-Dense'}
MIXED = 'shuffled_30k_ns'
METRICS = ('hot_5k_ns', MIXED, 'heldout_uniform_ns', 'heldout_frontier_ns', 'batch_p95_ns')
MIB = 2**20


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check_inputs(directory):
    manifest = (directory / 'checksums.sha256').read_text(encoding='utf-8')
    expected = {name: value for value, name in (line.split() for line in manifest.splitlines() if line.strip())}
    for name in ('summary.json', 'runs.jsonl.gz'):
        actual = hashlib.sha256((directory / name).read_bytes()).hexdigest()
        require(expected.get(name) == actual, f'Checksum mismatch: {name}')
    require(expected['summary.json'] == SUMMARY_SHA256, 'New snapshot: review prose and update SUMMARY_SHA256 first.')
    return json.loads((directory / 'summary.json').read_text(encoding='utf-8'))


def fmt_int(n):
    return f'{n:,}'.replace(',', r'\,')


def fmt_ns(n):
    require(math.isfinite(n) and n > 0, 'Invalid time')
    return f'{n:.2f}'


def fmt_mib(n):
    return f'{n / MIB:.2f}'


def break_even(build_s, base, candidate):
    gain = base['query'][MIXED] - candidate['query'][MIXED]
    if gain <= 0:
        return None
    return math.ceil(max(0, build_s - base['build']['seconds']) / (1e-9 * gain))


def threshold(n):
    if n is None:
        return '---'
    return '0' if n == 0 else f'{n/1e6:.2f}'


def make_tables(data):
    require(data['schema_version'] == 1 and data['selftest']['errors'] == 0, 'Unknown schema or failed self-test')
    rows = {(r['dataset'], r['k'], r['variant']): r for r in data['results']}
    require(len(rows) == len(data['results']), 'Duplicate result')
    for (g, k, mode), row in rows.items():
        if row['status'] == 'budget_rejected':
            require(not row.get('query'), 'Rejected layout counted')
            continue
        require(row['status'] == 'ok', f'Incomplete result: {(g, k, mode)}')
        correct = row['correctness']
        counts = data['workloads'][g][str(k)]
        require(correct['errors'] == 0, f'Wrong answer: {(g, k, mode)}')
        require(correct['checked'] == sum(v['instances'] for v in counts.values()), 'Wrong query count')
        for part, v in counts.items():
            require(correct['by_workload'][part]['checked'] == v['instances'], 'Workload mismatch')
        require(row['build']['index_bytes'] > 0, 'No deployment arrays')

    def choose(g, k):
        feasible = [rows[g, k, v] for v in LAYOUTS if rows[g, k, v]['status'] == 'ok']
        return min(feasible, key=lambda r: (r['build']['index_bytes'], r['variant']))

    def line(*items):
        return ' & '.join(str(x) for x in items) + r' \\'

    tables = {name: [] for name in ('graphrows', 'mainrows', 'formatrows', 'budgetrows', 'buildrows')}
    comparisons = {c['dataset']: c for c in data['comparisons']}
    for g, name in GRAPHS.items():
        variants = {v: rows[g, 4, v] for v in (*BASE, *LAYOUTS)}
        graph = data['datasets'][g]
        candidate = choose(g, 4)
        mode = candidate['variant']
        sizes = candidate['sizes']
        n = graph['n']
        def journey(start, end):
            return (r'\shortstack[l]{$' + fmt_int(n) + r'\to' + fmt_int(start)
                    + r'\to' + fmt_int(end) + r'$\\$-' + f'{100 * (1-end/n):.1f}' + r'\%$}')
        tables['graphrows'].append(line(name, fmt_int(graph['m']), LAYOUTS[mode],
              journey(sizes['source_classes'], sizes['result_rows']),
              journey(sizes['target_classes'], sizes['result_cols'])))
        comp = comparisons[g]
        require(comp['candidate'] == mode, 'Mismatch in minimum-size layout')
        labels = {**BASE, mode: r'\emphnum{BSBI / ' + LAYOUTS[mode] + '}'}
        if tables['mainrows']:
            tables['mainrows'].append(r'\midrule')
        for j, (v, label) in enumerate(labels.items()):
            row = variants[v]
            left = rf'\multirow{{{len(labels)}}}{{*}}{{{name}}}' if j == 0 else ''
            tables['mainrows'].append(line(left, label, *(fmt_ns(row['query'][q]) for q in METRICS),
                                           fmt_mib(row['build']['index_bytes'])) + ('*' if j < len(labels) - 1 else ''))

        cells = []
        for v in LAYOUTS:
            r = variants[v]
            if r['status'] == 'ok':
                cell = fmt_mib(r['build']['index_bytes']) + ' / ' + fmt_ns(r['query'][MIXED])
                cells.append(r'\emphnum{' + cell + '}' if v == mode else cell)
            else:
                cells.append('超限')
        tables['formatrows'].append(line(name, *cells))

        budget = []
        for k in (2, 4, 6):
            base, chosen = rows[g, k, 'k-dominance'], choose(g, k)
            t = base['query'][MIXED] / chosen['query'][MIXED]
            b = chosen['build']['index_bytes'] / base['build']['index_bytes']
            budget.append(rf'{t:.2f}$\times$；{100*b:.1f}\%')
        tables['budgetrows'].append(line(name, *budget))
        base = variants['k-dominance']
        db, cb = base['build'], candidate['build']
        single = break_even(cb['seconds'], base, candidate)
        require(single == comp['versus']['k-dominance']['break_even_queries'], 'Break-even mismatch')
        all_seconds = sum(variants[v]['build']['seconds'] for v in LAYOUTS)
        total = break_even(all_seconds, base, candidate)
        tables['buildrows'].append(line(name, f"{db['seconds']:.4f}", f"{cb['seconds']:.4f}",
                                        fmt_mib(db['peak_rss_bytes']), fmt_mib(cb['peak_rss_bytes']),
                                        threshold(single), threshold(total)))

    # Bar length is proportional to total resident bytes (including the two maps).
    versions = [('bsbi-dense-no-groups', '不分组'), ('bsbi-dense-out-groups', '仅源分组'),
                ('bsbi-dense-before-row-equivalence', '源、目标分组'), ('bsbi-dense', '再合并相同行')]
    amounts = [rows['wiki-Vote', 4, v]['build']['index_bytes'] for v, _ in versions]
    bars = []
    for j, ((_, label), amount) in enumerate(zip(versions, amounts)):
        y, width = 3 - j, 9.1 * amount / max(amounts)
        color = 'mark' if j == 3 else 'fdu'
        bars += [rf'\node[anchor=east] at (-.15,{y}) {{{label}}};',
                 rf'\fill[pale] (0,{y-.27:.2f}) rectangle (9.1,{y+.27:.2f});',
                 rf'\fill[fill={color}] (0,{y-.27:.2f}) rectangle ({width:.5f},{y+.27:.2f});',
                 rf'\node[anchor=west] at (9.3,{y}) {{{fmt_mib(amount)}}};']
    tables['ablationbars'] = bars
    text = [f'% Generated by build.py from summary.json (SHA-256: {SUMMARY_SHA256})']
    for key, body in tables.items():
        text += [r'\def' + '\\' + key + '{%', *body, '}']
    return '\n'.join(text) + '\n'


def compile_report(tex):
    executable = shutil.which('xelatex')
    require(executable, 'XeLaTeX is required; see README.md.')
    with tempfile.TemporaryDirectory(prefix='bsbi-report-') as td:
        out = Path(td)
        shutil.copyfile(HERE / 'report.tex', out / 'report.tex')
        (out / 'measurements.tex').write_text(tex, encoding='utf-8')
        cmd = [executable, '-interaction=nonstopmode', '-halt-on-error', '-no-shell-escape', 'report.tex']
        for _ in range(2):
            task = subprocess.run(cmd, cwd=out, capture_output=True)
            if task.returncode:
                raise RuntimeError(task.stdout.decode('utf-8', 'replace')[-2400:])
        log = (out / 'report.log').read_text(encoding='utf-8', errors='replace')
        errors = [l for l in log.splitlines() if re.search(
            r'Overfull|Missing character|undefined references|undefined citations|multiply defined|LaTeX Warning', l)]
        require(not errors, '\n'.join(errors))
        match = re.search(r'Output written on report.pdf \((\d+) pages?', log)
        require(match, 'No PDF generated')
        if match.group(1) != '12':
            print('Warning: pagination changed. Inspect the rendered PDF before submission.')
        shutil.copyfile(out / 'report.pdf', HERE / 'report.pdf')
        shutil.copyfile(out / 'measurements.tex', HERE / 'measurements.tex')
        print(f"report.pdf: {match.group(1)} pages; no overfull boxes or unresolved references.")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--check', action='store_true', help='Verify inputs and every generated table without XeLaTeX.')
    p.add_argument('--results', type=Path, default=RESULTS, help='Directory containing the frozen summary and traces.')
    opts = p.parse_args()
    tex = make_tables(check_inputs(opts.results))
    if opts.check:
        require((HERE / 'measurements.tex').read_text(encoding='utf-8') == tex, 'Stale measurements.tex')
        print('Checksums, schema, correctness, chosen layouts and all generated tables match.')
    else:
        compile_report(tex)


if __name__ == '__main__':
    main()
