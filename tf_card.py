#!/usr/bin/env python3
"""Tarjeta de memoria de un juego de GameCube convertido para la Triforce (WiPi, /sbin/piforce).

El juego (mkddtf.c) guarda la tarjeta emulada en la DIMM, en 0x1F400000 (cabecera de 32 bytes) y 0x1F408000
(los bloques). La NetDIMM deja leer y escribir ahi por la red sin molestar al juego (paquetes 0x05/0x04 de netdimm).

  tf_card.py pull IP FICHERO     baja la tarjeta de la DIMM si la copia es valida (suma bien)
  tf_card.py push IP FICHERO     pone la tarjeta en la DIMM (base 0xffffffff: el juego la toma al montar la tarjeta)
  tf_card.py watch IP FICHERO    se queda vigilando: cada vez que el juego guarda, la baja al fichero
  tf_card.py info IP             cabecera de la copia de la DIMM

FICHERO: la tarjeta tal cual (bloques de 8 KB, como la hace mkcard.py). Log: /var/log/tf_card.log
"""
import os
import struct
import sys
import time

sys.path.append('/sbin/piforce/dm_netboot')

BASE = 0x1F400000
DATA = BASE + 0x8000
MAGIC = b'TFMC'
SECT = 0x2000
POLL = 5
LOG = '/var/log/tf_card.log'


def log(*a):
    line = time.strftime('%Y-%m-%d %H:%M:%S ') + ' '.join(str(x) for x in a)
    print(line)
    try:
        with open(LOG, 'a') as f:
            f.write(line + '\n')
    except OSError:
        pass


def dimm(ip):
    from netdimm import NetDimm
    return NetDimm(ip)


def card_sum(data):
    s = 0
    for (w,) in struct.iter_unpack('>I', data):
        s = (((s << 1) | (s >> 31)) + w) & 0xFFFFFFFF
    return s


def header(d):
    h = d.receive_chunk(BASE, 32)
    magic, game, gen, base, s, ns, nblk, _ = struct.unpack('>4s4sIIIIII', h)
    if magic != MAGIC or s != (~ns & 0xFFFFFFFF) or not 5 <= nblk <= 32:
        return None
    return {'game': game.decode('latin1'), 'gen': gen, 'base': base, 'sum': s, 'nblk': nblk}


def pull(d, path):
    h = header(d)
    if not h:
        log('sin copia valida en la DIMM')
        return None
    data = d.receive_chunk(DATA, h['nblk'] * SECT)
    if card_sum(data) != h['sum']:
        log('la suma no cuadra (el juego estaba guardando?)')
        return None
    h2 = header(d)
    if not h2 or h2['gen'] != h['gen']:
        log('el juego guardo mientras se leia: otra vez luego')
        return None
    tmp = path + '.tmp'
    with open(tmp, 'wb') as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, path)
    log('bajada', path, h)
    return h


def push(d, path, game):
    data = open(path, 'rb').read()
    if len(data) % SECT or not 5 <= len(data) // SECT <= 32:
        sys.exit('no parece una tarjeta de mkcard.py')
    d.send_chunk(DATA, data)
    s = card_sum(data)
    d.send_chunk(BASE, struct.pack('>4s4sIIIIII', MAGIC, game.encode(), 0, 0xFFFFFFFF, s, ~s & 0xFFFFFFFF,
                                   len(data) // SECT, 0))
    log('subida', path, game, len(data) // SECT, 'bloques')


def watch(ip, path):
    d = dimm(ip)
    seen = None
    misses = 0
    while True:
        try:
            h = header(d)
            misses = 0
            if h and h['gen'] != seen:
                if pull(d, path):
                    seen = h['gen']
        except Exception as e:
            misses += 1
            log('sin respuesta (%d): %s' % (misses, e))
            if misses >= 12:
                log('lo dejo')
                return
        time.sleep(POLL)


def main():
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == 'info':
        print(header(dimm(a[1])))
    elif len(a) == 3 and a[0] == 'pull':
        pull(dimm(a[1]), a[2])
    elif len(a) in (3, 4) and a[0] == 'push':
        push(dimm(a[1]), a[2], a[3] if len(a) == 4 else 'GM4P')
    elif len(a) == 3 and a[0] == 'watch':
        watch(a[1], a[2])
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
