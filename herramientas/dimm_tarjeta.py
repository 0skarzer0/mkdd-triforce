"""Cabecera de la copia de la tarjeta en la DIMM que guarda Dolphin (CARPETA_USUARIO/Triforce/tridimm_GEYJ6E.bin).
Uso: python dimm_tarjeta.py tridimm_GEYJ6E.bin   ->   juego, generación (sube en cada guardado), suma, bloques."""
import struct
import sys

d = open(sys.argv[1], 'rb').read()
m, g, gen, base, s, ns, nb, _ = struct.unpack('>4s4sIIIIII', d[0x400000:0x400020])
print(m, g, 'gen', gen, 'base', hex(base), 'suma', hex(s), 'ok' if s == ~ns & 0xFFFFFFFF else 'MAL', 'bloques', nb)
