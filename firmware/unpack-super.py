"""Copy one logical partition out of a super image:  unpack-super.py super.bin vendor_b out.img"""
import struct
import sys

S = open(sys.argv[1], 'rb'); name = sys.argv[2]; out = open(sys.argv[3], 'wb')
slot = 1 if name.endswith('_b') else 0
S.seek(4096); g = S.read(4096); size = struct.unpack('<I', g[40:44])[0]
S.seek(4096 * 3 + slot * size); h = S.read(size)
assert struct.unpack('<I', h[:4])[0] == 0x414C5030, 'no metadata'
hs = struct.unpack('<I', h[8:12])[0]
T = [struct.unpack('<III', h[80 + i * 12:92 + i * 12]) for i in range(4)]
t = h[hs:]
E = [struct.unpack('<QIQI', t[T[1][0] + i * T[1][2]:][:24]) for i in range(T[1][1])]
found = False
for i in range(T[0][1]):
    b = t[T[0][0] + i * T[0][2]:][:52]
    if b[:36].rstrip(b'\0').decode() != name:
        continue
    _, first, count, _ = struct.unpack('<IIII', b[36:52]); found = True
    for sectors, kind, data, _ in E[first:first + count]:
        left = sectors * 512
        if kind:
            out.seek(left, 1); continue
        S.seek(data * 512)
        while left:
            k = S.read(min(left, 1 << 24)); assert k; out.write(k); left -= len(k)
out.truncate(out.tell())
if not found:
    sys.exit(f'{name} not found')
print(name, out.tell(), 'bytes')
