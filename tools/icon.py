# Draws src/app/app.ico: a sine trace on a dark rounded square with a grid.  Run by hand after a change.
import math, os, pathlib, struct, zlib
def png(n, big):
    k = 4; N = n * k; rows = []
    pts = [(0.14 + 0.72 * i / 200, 0.5 - 0.25 * math.sin(2 * math.pi * i / 200)) for i in range(201)]
    half = 0.035 if big else 0.065
    def dot(x, y):
        dx, dy = max(abs(x - 0.5) - 0.28, 0), max(abs(y - 0.5) - 0.28, 0)
        if math.hypot(dx, dy) > 0.2: return (0, 0, 0, 0)
        i = round((x - 0.14) / 0.72 * 200)
        if min((math.hypot(x - a, y - b) for a, b in pts[max(0, min(i, 200) - 16):max(0, min(i, 200)) + 17]), default=1) < half: return (78, 220, 160, 255)
        if big and min(abs(x - 0.5), abs(y - 0.5)) < 0.007: return (70, 82, 98, 255)
        return (24, 30, 39, 255)
    big_px = [[dot((x + 0.5) / N, (y + 0.5) / N) for x in range(N)] for y in range(N)]
    for y in range(n):
        row = bytearray([0])
        for x in range(n):
            c = [big_px[y * k + j][x * k + i] for j in range(k) for i in range(k)]; a = sum(q[3] for q in c)
            row += bytes([round(sum(q[m] * q[3] for q in c) / a) if a else 0 for m in range(3)] + [round(a / k / k)])
        rows.append(bytes(row))
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return bytes([137, 80, 78, 71, 13, 10, 26, 10]) + ch(b'IHDR', struct.pack('>IIBBBBB', n, n, 8, 6, 0, 0, 0)) + ch(b'IDAT', zlib.compress(b''.join(rows), 9)) + ch(b'IEND', b'')
sizes = [16, 20, 24, 32, 48, 64, 256]; pics = [png(n, n >= 32) for n in sizes]; at = 6 + 16 * len(sizes); head = struct.pack('<HHH', 0, 1, len(sizes))
for n, d in zip(sizes, pics): head += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(d), at); at += len(d)
root = pathlib.Path(__file__).resolve().parent.parent; (root / 'src/app/app.ico').write_bytes(head + b''.join(pics)); build = pathlib.Path(os.environ.get('OHMBENCH_BUILD', 'C:/QwenProjects/OhmBench-build')); (build / 'shots').mkdir(parents=True, exist_ok=True); (build / 'shots/icon.png').write_bytes(pics[-1]); (build / 'shots/icon32.png').write_bytes(pics[3])
