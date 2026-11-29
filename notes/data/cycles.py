import re, sys, pathlib
root = pathlib.Path(sys.argv[1])
steps = sys.argv[2:]
pat = re.compile(r'(market data|execution report|timer): (\d+) events, mean (\d+) cycles, max (\d+) cycles')
print(f"{'step':10s} {'MD mean':>8s} {'MD max':>7s} {'ER mean':>8s} {'ER max':>7s} {'TM mean':>8s} {'first':>6s} {'basic MD':>9s}")
for st in steps:
    agg = {}
    first = None
    basic = None
    for f in sorted((root / st / 'verify-rtl').glob('*/latency.txt')):
        t = f.read_text()
        first = int(re.search(r'first event.*?: (\d+) cycles', t).group(1))
        for kind, n, mean, mx in pat.findall(t):
            a = agg.setdefault(kind, [0, 0, 0])
            a[0] += int(n); a[1] += int(n) * int(mean); a[2] = max(a[2], int(mx))
            if f.parent.name == 'basic' and kind == 'market data':
                basic = f'{mean}/{mx}'
    def m(k): a = agg[k]; return a[1] / a[0], a[2]
    md, er, tm = m('market data'), m('execution report'), m('timer')
    print(f"{st:10s} {md[0]:8.0f} {md[1]:7d} {er[0]:8.0f} {er[1]:7d} {tm[0]:8.0f} {first:6d} {basic:>9s}")
