#!/usr/bin/env python3
"""Tarjeta de memoria para un juego de GameCube en la Triforce (tarjeta emulada en RAM, ver mkddtf/mkddtf.c).

  mkcard.py ORIGEN.raw JUEGO SALIDA.bin [BLOQUES]

Saca de una tarjeta de Dolphin (.raw, cualquier tamano) las partidas cuyo codigo de juego empieza por JUEGO
(p. ej. GM4P) y escribe una tarjeta con formato de 4 Mbit pero de solo BLOQUES bloques de 8 KB (24 por defecto:
5 de sistema y 19 para partidas). Conserva el numero de serie y la codificacion de la tarjeta de origen; el emulador
calcula al montarla el flash ID que le corresponde.
  mkcard.py --export TARJETA.bin SALIDA.raw   la pasa a una tarjeta de Dolphin normal de 4 Mbit (59 bloques)
"""
import struct
import sys

SECT = 0x2000


def csum(data):
    a = b = 0
    for (v,) in struct.iter_unpack(">H", data):
        a = (a + v) & 0xFFFF
        b = (b + (~v & 0xFFFF)) & 0xFFFF
    return (0 if a == 0xFFFF else a), (0 if b == 0xFFFF else b)


def current(card):
    d1, d2 = card[SECT:2 * SECT], card[2 * SECT:3 * SECT]
    c1, c2 = struct.unpack(">h", d1[0x1FFA:0x1FFC])[0], struct.unpack(">h", d2[0x1FFA:0x1FFC])[0]
    f1, f2 = card[3 * SECT:4 * SECT], card[4 * SECT:5 * SECT]
    g1, g2 = struct.unpack(">h", f1[4:6])[0], struct.unpack(">h", f2[4:6])[0]
    return (d1 if c1 > c2 else d2), (f1 if g1 > g2 else f2)


def chain(fat, start, n):
    out, b = [], start
    for _ in range(n):
        out.append(b)
        b = struct.unpack(">H", fat[2 * b:2 * b + 2])[0]
    return out


def build(header, files, nblk):
    """files: [(entrada de 64 bytes, datos)] -> tarjeta de nblk bloques (cabecera de 4 Mbit)."""
    card = bytearray(b"\xff" * (nblk * SECT))
    hdr = bytearray(header[:SECT])
    struct.pack_into(">H", hdr, 0x22, 4)                       # 4 Mbit
    struct.pack_into(">HH", hdr, 0x1FC, *csum(hdr[:0x1FC]))
    card[:SECT] = hdr
    dirb = bytearray(b"\xff" * SECT)
    fat = bytearray(SECT)
    nxt = 5
    for i, (ent, data) in enumerate(files):
        n = len(data) // SECT
        if nxt + n > nblk:
            sys.exit(f"no cabe: {ent[8:40].rstrip(bytes(1))!r}")
        e = bytearray(ent)
        struct.pack_into(">HH", e, 0x36, nxt, n)
        dirb[i * 64:(i + 1) * 64] = e
        for k in range(n):
            blk = nxt + k
            struct.pack_into(">H", fat, 2 * blk, blk + 1 if k < n - 1 else 0xFFFF)
            card[blk * SECT:(blk + 1) * SECT] = data[k * SECT:(k + 1) * SECT]
        nxt += n
    struct.pack_into(">HH", fat, 6, nblk - nxt, nxt - 1)        # bloques libres, ultimo usado
    for k, (blk_dir, blk_fat) in enumerate(((1, 3), (2, 4))):
        d = bytearray(dirb)
        struct.pack_into(">h", d, 0x1FFA, k)
        struct.pack_into(">HH", d, 0x1FFC, *csum(d[:0x1FFC]))
        card[blk_dir * SECT:(blk_dir + 1) * SECT] = d
        f = bytearray(fat)
        struct.pack_into(">h", f, 4, k)
        struct.pack_into(">HH", f, 0, *csum(f[4:]))
        card[blk_fat * SECT:(blk_fat + 1) * SECT] = f
    return card


def files_of(card, prefix=None):
    dirb, fat = current(card)
    out = []
    for i in range(127):
        e = dirb[i * 64:(i + 1) * 64]
        if e[:4] == b"\xff" * 4 or (prefix and not e[:4].startswith(prefix)):
            continue
        start, n = struct.unpack(">HH", e[0x36:0x3A])
        data = b"".join(card[b * SECT:(b + 1) * SECT] for b in chain(fat, start, n))
        out.append((e, data))
    return out


def main():
    a = sys.argv[1:]
    if a and a[0] == "--export":
        card = open(a[1], "rb").read()
        out = build(card[:SECT], files_of(card), 59)
        out += b"\xff" * (0x80000 - len(out))
        open(a[2], "wb").write(out)
        print(f"{a[2]}: {len(files_of(card))} partidas, 4 Mbit")
        return
    if len(a) not in (3, 4):
        sys.exit(__doc__)
    src = open(a[0], "rb").read()
    nblk = int(a[3]) if len(a) == 4 else 24
    files = files_of(src, a[1].encode())
    for e, d in files:
        print(e[:6].decode("latin1"), e[8:40].rstrip(b"\0").decode("latin1"), len(d) // SECT, "bloques")
    card = build(src[:SECT], files, nblk)
    open(a[2], "wb").write(card)
    print(f"{a[2]}: {len(files)} partidas, {nblk} bloques ({len(card)} bytes)")


if __name__ == "__main__":
    main()
