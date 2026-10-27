import re, sys
img = open(sys.argv[1], 'rb').read()
ro0, rosz = int(sys.argv[2]), int(sys.argv[3])
ro = img[ro0:ro0 + rosz]
for m in re.finditer(rb'(?<![\x20-\x7e])[\x20-\x7e]{5,}(?=\x00)', ro):
    s = m.group().decode()
    if sum(c.isalnum() or c in '_ ./%:,-' for c in s) >= 0.9 * len(s):
        print(s)
