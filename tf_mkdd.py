#!/usr/bin/env python3
"""Mario Kart: Double Dash!! (PAL, GM4P01) para la Sega Triforce Type 1 del mueble de Crazy Taxi.

  python -I tf_mkdd.py JUEGO.iso SALIDA.bin [TARJETA.bin]

1. Imagen compacta (< 496 MB): el video y el final de 50 Hz apuntan a los de 60 Hz (alias en el FST); boot.id,
   apploader y bi2 de Type 1 (ikrg/build_triforce_image.py + ikrg/tf_type1.py).
2. Lector: los 9 sitios donde la biblioteca DVD arranca un comando (stw rX,0x1C(DI)) saltan a una rutina que cifra
   los comandos como la de Triforce; lo que no es leer (A8) ni consultar (12) pasa a Execute (0xAB). Entrada nueva
   que guarda las claves que deja SegaBoot en 0x80000000 (en 0x80002600) y repone ahi el ID del disco, que el
   juego y la biblioteca CARD usan (nombre de las partidas).
3. mkddtf/mkddtf.bin (en 0x803ee140, donde empezaba la arena, que se sube): mandos JVS en PADRead, reinicio por el
   buzon de la NetDIMM, diagnostico y tarjeta de memoria emulada (sondeo, montaje, leer, escribir y borrar sector de
   la biblioteca CARD). TARJETA.bin (de mkcard.py) es su contenido inicial; sin ella, tarjeta sin formatear.
4. Video a 480p (monitor de 31 kHz): todas las tablas de modo pasan a progresivo NTSC y OSGetEuRgb60Mode da 1
   (el juego va en su modo de 60 Hz, no a 50).
"""
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
# herramientas comunes (build_triforce_image.py, tf_type1.py): las de fzerogx-triforce/tools; build_triforce_image
# necesita ademas package_triforce_netboot.py de cdmn1/triforce-ikrg (TRIFORCE_IKRG). TF_REF: imagen Type 1 propia.
IKRG = Path(os.environ.get("TF_TOOLS", HERE.parent / "ikrg"))
LIMIT = 0x1EFF8000
CAVE = 0x80002000
KEYS = 0x80002600
ENTRY = 0x80002620
DISKID = 0x800026C0
RING, RIDX, RCNT = 0x2500, 0x24F0, 0x24F4
HIGH = 0x803ee140
SITES = [0x800aab50, 0x800aaf38, 0x800ab010, 0x800ab090, 0x800ab11c, 0x800ab1c4, 0x800ab25c, 0x800ab2e0,
         0x800ab378]
CARD = {"tf_CARDProbeEx": 0x800b75e8, "tf_CARDMountAsync": 0x800b7cac, "tf___CARDRead": 0x800b5da8,
        "tf___CARDWrite": 0x800b5ee8, "tf___CARDEraseSector": 0x800b454c}
PADSITE, PADORIG = 0x800edc48, 0x7F03C378
ALIASES = ["/Movie/play1_50.thp=/Movie/play1.thp",
           "/AudioRes/Stream/ENDING_PAL50_0.x.32.c4.ast=/AudioRes/Stream/ENDING_0.x.32.c4.ast"]


def D(op, rs, ra, d): return (op << 26) | (rs << 21) | (ra << 16) | (d & 0xFFFF)
def stw(rs, d, ra): return D(36, rs, ra, d)
def lwz(rd, d, ra): return D(32, rd, ra, d)
def stwu(rs, d, ra): return D(37, rs, ra, d)
def addi(rd, ra, v): return D(14, rd, ra, v)
def lis(rd, v): return D(15, rd, 0, v)
def ori(ra, rs, v): return D(24, rs, ra, v)
def oris(ra, rs, v): return D(25, rs, ra, v)
def andi_(ra, rs, v): return D(28, rs, ra, v)
def xor(ra, rs, rb): return (31 << 26) | (rs << 21) | (ra << 16) | (rb << 11) | (316 << 1)
def add(rd, ra, rb): return (31 << 26) | (rd << 21) | (ra << 16) | (rb << 11) | (266 << 1)
def mr(ra, rs): return (31 << 26) | (rs << 21) | (ra << 16) | (rs << 11) | (444 << 1)
def srwi(ra, rs, n): return (21 << 26) | (rs << 21) | (ra << 16) | ((32 - n) << 11) | (n << 6) | (31 << 1)
def mfcr(rd): return (31 << 26) | (rd << 21) | (19 << 1)
def mtcrf(fxm, rs): return (31 << 26) | (rs << 21) | (fxm << 12) | (144 << 1)
def mflr(rd): return (31 << 26) | (rd << 21) | (8 << 16) | (339 << 1)
def mtlr(rs): return (31 << 26) | (rs << 21) | (8 << 16) | (467 << 1)
def cmpwi(ra, v): return (11 << 26) | (ra << 16) | (v & 0xFFFF)
def beq(off): return (16 << 26) | (12 << 21) | (2 << 16) | (off & 0xFFFC)
def bne(off): return (16 << 26) | (4 << 21) | (2 << 16) | (off & 0xFFFC)
def b(src, dst): return (18 << 26) | ((dst - src) & 0x3FFFFFC)
def bl(src, dst): return b(src, dst) | 1
BLR, NOP = 0x4E800020, 0x60000000


def ha(v): return ((v >> 16) + ((v >> 15) & 1)) & 0xFFFF


def di_blob(sites_orig, diag, diskid):
    """Rutinas del lector (desde CAVE), registro circular, claves, entrada nueva e ID del disco."""
    # comun: r6 = registros DI; usa r3-r5
    c = [lis(5, 0x8000), lwz(4, RIDX, 5), andi_(4, 4, 0xE0), add(4, 4, 5)]
    for k, reg in enumerate((8, 0xC, 0x10, 0, 0x20, 0x1C, 4)):
        c += [lwz(3, reg, 6), stw(3, RING + 4 * k, 4)]
    c += [lwz(3, RCNT, 5), addi(3, 3, 1), stw(3, RCNT, 5), stw(3, RING + 28, 4),
          lwz(4, RIDX, 5), addi(4, 4, 32), andi_(4, 4, 0xE0), stw(4, RIDX, 5),
          lwz(3, 8, 6), srwi(3, 3, 24), cmpwi(3, 0xE0), bne(8), 0]
    ib = len(c) - 1
    c[ib] = b(CAVE + 4 * ib, diag)                      # el juego pide el codigo de error: diagnostico
    # A8 (leer) se cifra tal cual. 12 (Inquiry, datos del lector) la media board real NO la contesta (el juego se
    # queda esperando y sale el error 0x01234568, comprobado en la placa): se cambia por leer 32 bytes del principio
    # de la imagen. Lo demas pasa a Execute 0xAB.
    rel = lambda off: (18 << 26) | (off & 0x3FFFFFC)
    c += [cmpwi(3, 0xA8), beq(4 * 14), cmpwi(3, 0x12), bne(4 * 7),
          addi(3, 0, 0), stw(3, 0xC, 6), addi(3, 0, 0x20), stw(3, 0x10, 6), addi(3, 0, 0xA8), rel(4 * 6),
          addi(3, 0, 0), stw(3, 0xC, 6), addi(3, 0, 4), stw(3, 0x10, 6), addi(3, 0, 0x1AB)]
    c += [oris(3, 3, 1), lwz(4, KEYS & 0xFFFF, 5), xor(3, 3, 4), stw(3, 8, 6),
          lwz(3, 0xC, 6), lwz(4, (KEYS + 4) & 0xFFFF, 5), xor(3, 3, 4), stw(3, 0xC, 6),
          lwz(3, 0x10, 6), lwz(4, (KEYS + 8) & 0xFFFF, 5), xor(3, 3, 4), stw(3, 0x10, 6), BLR]
    out = list(c)
    jumps = []
    for site, orig in sites_orig:
        rb = (orig >> 16) & 31
        a = CAVE + 4 * len(out)
        st = [stwu(1, -0x20, 1), stw(3, 8, 1), stw(4, 0xC, 1), stw(5, 0x10, 1), stw(6, 0x14, 1),
              mfcr(5), stw(5, 0x18, 1), mflr(5), stw(5, 0x1C, 1), mr(6, rb), 0,
              lwz(5, 0x1C, 1), mtlr(5), lwz(5, 0x18, 1), mtcrf(0xFF, 5),
              lwz(3, 8, 1), lwz(4, 0xC, 1), lwz(5, 0x10, 1), lwz(6, 0x14, 1), addi(1, 1, 0x20), orig, 0]
        st[10] = bl(a + 40, CAVE)
        st[-1] = b(a + 4 * (len(st) - 1), site + 4)
        out += st
        jumps.append((site, b(site, a)))
    assert CAVE + 4 * len(out) <= CAVE + RIDX, hex(4 * len(out))
    blob = bytearray(struct.pack(f">{len(out)}I", *out))
    blob += bytes(ENTRY - CAVE - len(blob))
    return blob, jumps


def entry_code(orig_entry):
    """Guarda las claves de 0x80000000/4/8 en KEYS y copia el ID del disco (32 bytes de DISKID) a 0x80000000.
    La placa entra en modo real: direcciones fisicas; las copias se vuelcan con dcbf."""
    code = [
        lis(3, 0x8000), lis(7, 0x8000), ori(7, 7, KEYS & 0xFFFF), lis(8, 0x8000), ori(8, 8, DISKID & 0xFFFF),
        (31 << 26) | (9 << 21) | (83 << 1),            # mfmsr r9
        andi_(9, 9, 0x10),                             # MSR[DR]
        (16 << 26) | (4 << 21) | (2 << 16) | 16,       # bne +16
        0x5463007E, 0x54E7007E, 0x5508007E,            # clrlwi r3/r7/r8,1 (fisicas)
        lwz(4, 0, 3), stw(4, 0, 7), lwz(4, 4, 3), stw(4, 4, 7), lwz(4, 8, 3), stw(4, 8, 7),
        (31 << 26) | (7 << 11) | (86 << 1),            # dcbf 0,r7
    ]
    for k in range(8):
        code += [lwz(4, 4 * k, 8), stw(4, 4 * k, 3)]
    code += [(31 << 26) | (3 << 11) | (86 << 1), 0x7C0004AC]   # dcbf 0,r3; sync
    here = ENTRY + 4 * len(code)
    code.append(b(here, orig_entry))
    blob = struct.pack(f">{len(code)}I", *code)
    assert ENTRY + len(blob) <= DISKID
    return blob


def to_prog(t, ntsc):
    """Tabla de modo de video (GXRenderModeObj, 0x3C bytes) -> progresivo NTSC de las mismas medidas."""
    t = bytearray(t)
    if ntsc is not None:
        t[4:0x12] = ntsc[4:0x12]
    struct.pack_into(">I", t, 0, 2)                    # VI_TVMODE_NTSC_PROG
    struct.pack_into(">I", t, 0x14, 0)                 # VI_XFBMODE_SF
    t[0x18] = 0                                        # sin field rendering
    t[0x32:0x39] = bytes([0, 0, 21, 22, 21, 0, 0])
    return bytes(t)


def main():
    iso, dst = Path(sys.argv[1]), Path(sys.argv[2])
    card = Path(sys.argv[3]).read_bytes() if len(sys.argv) > 3 else None
    tmp = dst.with_suffix(".tmp")
    env = dict(os.environ)
    env["PYTHONPATH"] = os.pathsep.join(x for x in (str(IKRG), os.environ.get("TRIFORCE_IKRG", "")) if x)
    cmd = [sys.executable, str(IKRG / "build_triforce_image.py"), str(iso), str(tmp), "--title", "MARIO KART DD"]
    for x in ALIASES:
        cmd += ["--alias", x]
    subprocess.run(cmd, check=True, env=env)
    ref = [os.environ["TF_REF"]] if os.environ.get("TF_REF") else []
    subprocess.run([sys.executable, "-I", str(IKRG / "tf_type1.py"), str(tmp)] + ref, check=True)

    img = bytearray(tmp.read_bytes())
    assert img[:6] == b"GM4P01", img[:6]
    # boot.id con ID SBEY (el de Virtua Striker 2002), como el MAME y F-Zero GX, que arrancan en la placa: con un ID
    # desconocido Dolphin avisa y no se sabe que haria SegaBoot
    dol = struct.unpack(">I", img[0x420:0x424])[0]
    h = bytearray(img[dol:dol + 0x100])
    offs = list(struct.unpack(">18I", h[:72])); addrs = list(struct.unpack(">18I", h[72:144]))
    sizes = list(struct.unpack(">18I", h[144:216])); entry = struct.unpack(">I", h[224:228])[0]

    def fo(a):
        for o, s, n in zip(offs, addrs, sizes):
            if n and s <= a < s + n:
                return dol + o + a - s
        raise ValueError(hex(a))

    def rd(a): return struct.unpack(">I", img[fo(a):fo(a) + 4])[0]

    def wr(a, w, expect=None):
        if expect is not None and rd(a) != expect:
            sys.exit(f"{a:08x}: se esperaba {expect:08x}, hay {rd(a):08x}")
        img[fo(a):fo(a) + 4] = struct.pack(">I", w)

    def add_section(addr, blob):
        free = next(i for i in range(7) if sizes[i] == 0)
        blob = bytes(blob) + bytes(-len(blob) % 32)
        pos = (len(img) + 31) & ~31
        img.extend(bytes(pos - len(img)) + blob)
        offs[free], addrs[free], sizes[free] = pos - dol, addr, len(blob)
        print(f"seccion de texto {free}: {len(blob):#x} bytes en {addr:08x}")

    # simbolos del modulo C
    sym = {}
    for line in (HERE / "mkddtf" / "mkddtf.sym").read_text().split("\n"):
        p = line.split()
        if len(p) == 3:
            sym[p[2]] = int(p[0], 16)
    code = bytearray((HERE / "mkddtf" / "mkddtf.bin").read_bytes())
    assert sym["tf_entry"] == HIGH
    co = sym["tf_card"] - HIGH
    if card:
        assert len(card) <= 0x30000, len(card)
        code[co:co + len(card)] = card
    else:
        code[co:co + 0x30000] = b"\xff" * 0x30000
    arena = (HIGH + len(code) + 31) & ~31

    # 2. lector
    sites = []
    for s in SITES:
        w = rd(s)
        assert (w >> 26) == 36 and (w & 0xFFFF) == 0x1C, (hex(s), hex(w))
        sites.append((s, w))
    blob, jumps = di_blob(sites, sym["tf_diag"], img[:32])
    for s, j in jumps:
        wr(s, j)
    blob += entry_code(entry)
    blob += bytes(DISKID - ENTRY - (len(blob) - (ENTRY - CAVE)))
    blob += img[:32]
    add_section(CAVE, blob)
    h[224:228] = struct.pack(">I", ENTRY)
    print(f"lector: {len(sites)} sitios; entrada {entry:08x} -> {ENTRY:08x}")

    # 3. modulo C, tarjeta y arena
    add_section(HIGH, code)
    wr(PADSITE, b(PADSITE, sym["tf_entry"]), PADORIG)
    # error grave del lector: nuestra pantalla de diagnostico en vez de la del juego (y por si acaso, su mensaje)
    wr(0x800ae858, b(0x800ae858, sym["tf_dvderr"]), 0x7C0802A6)       # __DVDStoreErrorCode: mflr r0
    wr(0x800ae9cc, b(0x800ae9cc, sym["tf_diag"]))                      # __DVDPrintFatalMessage
    # OSInit: sin Inquiry al arrancar; apunta en 0x800030E6 lo que daria un lector de serie (0x8000 | 2)
    wr(0x800e5ed4, NOP, 0x41820018)                                    # beq: siempre por el camino sin Inquiry
    wr(0x800e5ed8, NOP, 0x3C600001)                                    # lis r3,1
    wr(0x800e5edc, addi(0, 0, 0x8002), 0x38039000)                     # li r0,0x8002 (sth guarda 16 bits)
    wr(0x8001dd9c, bl(0x8001dd9c, sym["tf_SIProbe"]), bl(0x8001dd9c, 0x800eff6c))   # JUTGamePad::read
    for name, a in CARD.items():
        w = rd(a)
        assert (w >> 26) != 18, (name, hex(w))
        wr(a, b(a, sym[name]))
    wr(0x800e5c5c, NOP, 0x40820010)                     # arenaLo de BootInfo: no se usa
    wr(0x800e5c60, lis(3, ha(arena)), 0x3C60803F)
    wr(0x800e5c64, addi(3, 3, arena & 0xFFFF), 0x3863E140)
    wr(0x800e5c7c, b(0x800e5c7c, 0x800e5cac), 0x40820030)   # sin el caso del depurador
    print(f"arena desde {arena:08x} (antes 803ee140): {arena - 0x803ee140} bytes para el modulo y la tarjeta")

    # 4. video
    wr(0x800eac4c, addi(3, 0, 1)); wr(0x800eac50, BLR)  # OSGetEuRgb60Mode -> 1
    ntsc = to_prog(img[fo(0x803504d8):fo(0x803504d8) + 0x3C], None)
    eu = to_prog(img[fo(0x80340e10):fo(0x80340e10) + 0x3C], None)
    for a, src in ((0x80340d98, eu), (0x80340dd4, eu), (0x80340e10, None), (0x80340e4c, None),
                   (0x803504d8, None), (0x80350514, None), (0x80350550, ntsc), (0x8035058c, ntsc),
                   (0x803505c8, ntsc)):
        t = img[fo(a):fo(a) + 0x3C]
        img[fo(a):fo(a) + 0x3C] = to_prog(t, src)
    print("video: 9 tablas a 480p")

    h[:72] = struct.pack(">18I", *offs); h[72:144] = struct.pack(">18I", *addrs)
    h[144:216] = struct.pack(">18I", *sizes)
    img[dol:dol + 0x100] = h
    if len(img) > LIMIT:
        sys.exit(f"NO CABE: {len(img) / 2**20:.1f} MiB")
    dst.write_bytes(img)
    tmp.unlink()
    print(f"escrita {dst} ({len(img) / 2**20:.1f} MiB)")


if __name__ == "__main__":
    main()
