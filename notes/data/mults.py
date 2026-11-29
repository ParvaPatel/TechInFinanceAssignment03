import re, sys, collections
text = open(sys.argv[1]).read()
c = collections.Counter()
mods = [(m.start(), m.group(1)) for m in re.finditer(r'^module (\w+)', text, re.M)]
for m in re.finditer(r'^\s*(ui_)?mult_expr_FU #\(\.BITSIZE_in1\((\d+)\),\s*\.BITSIZE_in2\((\d+)\),\s*\.BITSIZE_out1\((\d+)\)', text, re.M):
    mod = [n for s, n in mods if s < m.start()][-1]
    name = re.sub(r'^datapath_', '', mod)
    c[(name[:45], ('u' if m.group(1) else 's') + f'{m.group(2)}x{m.group(3)}->{m.group(4)}')] += 1
for (mod, w), n in sorted(c.items()):
    print(f'{n:4d}  {w:14s} {mod}')
print(f'{sum(c.values()):4d}  total multiplier instances')
