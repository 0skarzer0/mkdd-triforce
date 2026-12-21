# Mario Kart: Double Dash!! en Sega Triforce

Convierte el Mario Kart: Double Dash!! de GameCube (PAL, `GM4P01`) en una imagen que se carga por red en la DIMM de
una **Sega Triforce Type 1** (NetDIMM + Raspberry Pi con WiPi), para el mueble de Crazy Taxi (volante, pedales,
palanca de cambios, monitor de 31 kHz). Con **tarjeta de memoria emulada**: la partida se carga y se guarda aunque la
Triforce no tenga ranuras. Forma parte de [triforce-crazytaxi](https://github.com/0skarzer0/triforce-crazytaxi).

No incluye el juego, ni SegaBoot, ni partidas, ni ninguna imagen: cada cual pone las suyas.

## Estado
| Dónde | Resultado |
|---|---|
| Dolphin (modo Triforce) | Arranca, pregunta 60/50 Hz, intro, título, menús, selección de personaje (con la partida de la tarjeta: los 20 personajes) y carrera. La copia de la tarjeta en la DIMM se recupera al volver a arrancar |
| Placa real | Pendiente de probar |

## Qué hace
`tf_mkdd.py JUEGO.iso SALIDA.bin [TARJETA.bin]`:
1. **Imagen compacta** (< 496 MB, lo que cabe antes de las zonas especiales de la DIMM): el vídeo y la música del
   final de 50 Hz apuntan a los de 60 Hz (alias en el FST); `boot.id`, apploader y bi2 de Type 1.
2. **Lector**: los 9 sitios donde la biblioteca DVD arranca un comando saltan a una rutina que lo cifra como la
   biblioteca de Triforce; lo que no es leer (A8) ni consultar (12) pasa a Execute (0xAB), que la media board acepta.
   Una entrada nueva guarda las claves que deja SegaBoot en 0x80000000 y **repone ahí el ID del disco**: el juego y la
   biblioteca CARD lo usan (con las claves en su sitio no encontraría su partida).
3. **Módulo C** (`mkddtf/`, en 0x803ee140, donde empezaba la arena, que se sube ~200 KB):
   - mandos JVS en PADRead (como F-Zero GX) y `SIProbe` del puerto 1 = mando de GameCube (si no, JUTGamePad no lo lee);
   - reinicio al recibir otro juego (buzón de la NetDIMM, como el MAME);
   - pantalla de diagnóstico (botón de test, o si el juego pide el código de error del lector);
   - **tarjeta de memoria** (ver abajo).
4. **Vídeo a 480p**: las 9 tablas de modo (las del juego, 608×448, y las de la biblioteca) pasan a progresivo NTSC, y
   `OSGetEuRgb60Mode` da 1 para que el juego vaya en su modo de 60 Hz y no a velocidad de 50.

### Mandos (mueble de Crazy Taxi)
| Mueble | Juego |
|---|---|
| Volante | Stick |
| Acelerador | A (acelerar, aceptar) |
| Freno | B (frenar, atrás) |
| Palanca arriba | X (usar objeto) + stick arriba (lanzarlo hacia delante, subir en menús) |
| Palanca abajo | R (derrapar) + stick abajo (bajar en menús) |
| START | START |
| START + palanca | Z (cambiar de piloto) |

### Tarjeta de memoria emulada
Como las VMU de [dc2naomi](https://github.com/0skarzer0/dc2naomi): se sustituyen solo las cinco funciones de la
biblioteca CARD que tocan el hardware (`CARDProbeEx`, `CARDMountAsync`, `__CARDRead`, `__CARDWrite`,
`__CARDEraseSector`). El resto de la biblioteca (directorio, FAT, sumas, `CARDCheck`) trabaja igual que con una
tarjeta de verdad, así que el formato es el de siempre.
- La tarjeta vive en RAM: 24 bloques de 8 KB (5 de sistema y 19 para partidas) con cabecera de 4 Mbit. Su contenido
  inicial va dentro de la imagen: `mkcard.py MemoryCardA.EUR.raw GM4P tarjeta.bin` saca las partidas de Mario Kart de
  una tarjeta de Dolphin (`--export` hace lo contrario).
- Al montarla se pone en la SRAM el flash ID que corresponde al número de serie de la tarjeta (el inverso de lo que
  comprueba `VerifyID`) y la codificación de la consola.
- Lo que el juego guarda se copia a la DIMM (0x1F400000: cabecera con suma; 0x1F408000: los bloques), un bloque por
  cuadro y solo con el lector libre. Al arrancar, si esa copia es válida y sale de la misma tarjeta de la imagen, se usa
  en vez de la de la imagen: la partida sobrevive a los reinicios mientras la placa siga encendida.
- `tf_card.py` (para la Pi): `pull`/`push`/`watch IP FICHERO` bajan y suben esa copia por la red (la NetDIMM deja leer
  y escribir la DIMM sin molestar al juego), para guardarla en un fichero como las VMU. Una tarjeta subida con `push`
  lleva base 0xffffffff y el juego la acepta. **Sin probar en la placa.**

## Uso
```sh
python tf_mkdd.py "Mario Kart Double Dash.iso" tf-mariokartdd_SBEY.bin tarjeta.bin
gzip -k tf-mariokartdd_SBEY.bin     # netdimm_send quiere la imagen en .bin.gz
```
Necesita `TF_TOOLS` = la carpeta `tools` de [fzerogx-triforce](https://github.com/0skarzer0/fzerogx-triforce),
`TRIFORCE_IKRG` = [cdmn1/triforce-ikrg](https://github.com/cdmn1/triforce-ikrg) (`package_triforce_netboot.py`) y
`TF_REF` = una imagen Type 1 propia (de ahí salen el apploader y el `boot.id`). El módulo C se compila con devkitPPC
(`mkddtf/build.sh`; `mkddtf/wsl_build.sh` lo hace en un chroot de WSL). Para probar en Dolphin sin mueble:
`EXTRA=-DPRUEBA` pulsa A y START solo.

El ID de `boot.id` es SBEY, como el resto de imágenes propias que arrancan en la placa.

## Agradecimientos
- [SwareJonge/mkdd](https://github.com/SwareJonge/mkdd): descompilación de Mario Kart: Double Dash!!; sus símbolos
  de la versión PAL y el código de la biblioteca CARD y de JUTGamePad han hecho esto posible.
- [Dolphin](https://github.com/dolphin-emu/dolphin): la emulación de la media board y la placa base.
- [cdmn1/triforce-ikrg](https://github.com/cdmn1/triforce-ikrg): empaquetado netboot de Triforce.
- [DragonMinded/netboot](https://github.com/DragonMinded/netboot): la biblioteca netdimm (lectura y escritura de la DIMM por red).
