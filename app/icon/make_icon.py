# Draws Swarmscape's icon: three species in a ring, each running into the next. python3 make_icon.py icon.png
import math, struct, sys, zlib

N = 1024
SPECIES = [(227, 162, 79), (98, 181, 146), (181, 138, 216)]
TOP, BOTTOM = (22, 33, 30), (7, 11, 10)
clamp = lambda v, lo=0.0, hi=1.0: lo if v < lo else hi if v > hi else v
smooth = lambda v: (lambda t: t * t * (3 - 2 * t))(clamp(v))
orbs = [(512 + 205 * math.sin(2 * math.pi * k / 3), 520 - 205 * math.cos(2 * math.pi * k / 3)) for k in range(3)]

rows = []
for y in range(N):
    row = bytearray([0])
    for x in range(N):
        # The rounded square macOS expects, with a soft edge.
        qx, qy = abs(x + .5 - 512) - 412 + 185, abs(y + .5 - 512) - 412 + 185
        d = math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - 185
        alpha = clamp(.5 - d)
        if alpha <= 0:
            row += b"\0\0\0\0"
            continue
        t = y / N
        c = [a + (b - a) * t for a, b in zip(TOP, BOTTOM)]
        # The ring: its colour glides from one species to the next, and it thins as it reaches the one it feeds on.
        dx, dy = x - 512, y - 520
        r, turn = math.hypot(dx, dy), (math.atan2(dx, -dy) / (2 * math.pi)) % 1.0 * 3
        k, f = int(turn) % 3, turn - int(turn)
        mix = [a + (b - a) * smooth(f) for a, b in zip(SPECIES[k], SPECIES[(k + 1) % 3])]
        width = 34 - 24 * f
        ring = clamp((width - abs(r - 205)) / 3 + .5) * .85 + .30 * math.exp(-((r - 205) / 62) ** 2)
        c = [a + (b - a) * clamp(ring) for a, b in zip(c, mix)]
        for (ox, oy), colour in zip(orbs, SPECIES):
            e = math.hypot(x - ox, y - oy)
            glow = .55 * math.exp(-(e / 125) ** 2)
            c = [a + (b - a) * glow for a, b in zip(c, colour)]
            body = clamp((84 - e) / 3 + .5)
            lit = [v + (255 - v) * .45 * math.exp(-(math.hypot(x - ox + 24, y - oy + 28) / 48) ** 2) for v in colour]
            c = [a + (b - a) * body for a, b in zip(c, lit)]
        row += bytes(int(clamp(v, 0, 255)) for v in c) + bytes([int(255 * alpha)])
    rows.append(bytes(row))

chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
open(sys.argv[1], "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))
