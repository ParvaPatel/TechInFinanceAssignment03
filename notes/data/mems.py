import re, sys
t = open(sys.argv[1]).read()
for m in re.finditer(r'ARRAY_1D_STD_(BRAM|BRAM_SP|DISTRAM_SDS) #\((.*?)\)\s+(array_\w+)', t, re.S):
    p = dict(re.findall(r'\.(\w+)\(([^()]*)\)', m.group(2)))
    bits = int(p.get('data_size', 0)) * int(p.get('n_elements', 1))
    print(f"{m.group(3):18s} {m.group(1):12s} word={p.get('BITSIZE_out1'):>3s} bits={bits:>8d} ({bits//8} bytes)")
