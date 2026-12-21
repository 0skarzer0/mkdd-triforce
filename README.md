# Mario Kart: Double Dash!! en Sega Triforce

Convierte el Mario Kart: Double Dash!! de GameCube (PAL, `GM4P01`) en una imagen que se carga por red en la DIMM de
una **Sega Triforce Type 1** (NetDIMM + Raspberry Pi con WiPi), para el mueble de Crazy Taxi (volante, pedales,
palanca de cambios, monitor de 31 kHz). Con **tarjeta de memoria emulada**: la partida se carga y se guarda aunque la
Triforce no tenga ranuras. Forma parte de [triforce-crazytaxi](https://github.com/0skarzer0/triforce-crazytaxi).

No incluye el juego, ni SegaBoot, ni partidas, ni ninguna imagen: cada cual pone las suyas.

## Estado
| Dónde | Resultado |
|---|---|
| Dolphin (modo Triforce) | Arranca, pregunta 60/50 Hz, intro, título, menús, selección de personaje (con la partida de la tarjeta: los 20 personajes) y carrera. La copia de la tarjeta en la DIMM se recupera al volver a arrancar (la generación sube de 1 a 2). Velocidad 1:1 (el cronómetro de carrera avanza 10 s cada 10 s) |
| Placa real | Arranca (2026-12-21, tras quitar la Inquiry: la 1.ª prueba daba "An error has occurred" nada más arrancar). Mandos y tarjeta, en prueba |
| `tf_card.py` en la Pi | Escrito, sin instalar ni probar |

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
| START | START (se manda al soltarlo) |
| START + palanca | Z (cambiar de piloto), sin pausar |

El volante toma como centro 0x83C0, el medido en este mueble (el mismo que el parche de
[mkgp-triforce](https://github.com/0skarzer0/mkgp-triforce)), con una zona muerta pequeña. Pendiente de ajustar en
la placa: sensibilidad del volante, umbral de los pedales y si la palanca es cómoda para objetos y derrape.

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
(`mkddtf/build.sh`; `mkddtf/wsl_build.sh` lo hace en un chroot de WSL). Para probar en Dolphin, ver más abajo.

El ID de `boot.id` es SBEY, como el resto de imágenes propias que arrancan en la placa.

## Lo aprendido
- **La media board real no contesta al comando Inquiry (0x12)** y Dolphin sí. Es el primer comando del SDK, lo manda
  OSInit con `DVDInquiryAsync`. En la placa, el juego se quedaba esperando y salía "An error has occurred" (tiempo
  agotado, código 0x01234568). Ahora OSInit no la manda y apunta en 0x800030E6 lo que daría un lector de serie
  (0x8002). La rutina de cifrado, además, cambia cualquier 0x12 por una lectura de 32 bytes. **Afecta a cualquier
  juego de GameCube con el SDK de Nintendo.**
- **Reinicio al recibir otro juego**: el filtro de Mario Kart GP ("solo el paquete 7 del grupo 0") no reacciona
  al envío de la Pi: en la placa Mario Kart DD seguía en marcha después de mandar otro juego. Como en el MAME, ahora
  reinicia con cualquier petición del buzón salvo la de la hora (0x17). Como respaldo, vigila la cabecera de la imagen
  en la DIMM: si cambia dos veces o falla tres lecturas seguidas, reinicia. Si el lector está ocupado (la música sale
  de él), lo intenta en el cuadro siguiente.
- **El botón de TEST no le llega al juego** (en la Triforce va a la placa base, no al JVS): el diagnóstico sale con
  START + acelerador + freno mantenidos 3 s.
- **Diagnóstico en la placa**: `__DVDStoreErrorCode` y `__DVDPrintFatalMessage` saltan a la pantalla de diagnóstico.
  La fila 0 muestra los registros del lector, el número de comandos y el buzón; la fila 1, el código de error y quién
  lo guarda, la vigilancia de la cabecera (errores | cambios<<8), las peticiones del buzón y la última; desde la 2, los últimos comandos del lector (CMDBUF0-2, estado, IMM, control, tapa, número).
- **JUTGamePad solo lee un puerto si `SIProbe` dice que hay un mando de GameCube** (o un WaveBird). En la Triforce el
  puerto 1 es la placa base JVS, así que lo que se escribe en el `PADStatus` desde PADRead se ignora: el juego no
  respondía a nada (la pantalla de 60 Hz contaba sola y el título volvía a la demo). Se cambia la llamada a `SIProbe`
  de `JUTGamePad::read` por una que contesta "mando de GameCube" en el puerto 1.
- **`__CARDRead`/`__CARDWrite` avanzan el puntero del bloque de control**: la cadena de callbacks de la biblioteca
  (ReadCallback/WriteCallback) sigue usando `card->buffer`, `card->addr` y `card->xferred`. Una sustitución que solo
  copia los datos acaba escribiendo en la dirección 0; hay que dejarlos como los dejaría la transferencia por EXI.
- **El ID del disco en 0x80000000**: SegaBoot deja ahí las claves de cifrado del lector. Se guardan en otro sitio y se
  repone el ID (`GM4P01`…): sin él la biblioteca CARD busca partidas de otro juego y el módulo no sabe de qué juego es
  la copia de la DIMM.
- **Arena**: el módulo va donde empezaba la arena (`__ArenaLo` de OSInit, 0x803ee140); se sube la constante y se
  anulan los caminos que la sacan del BootInfo o del depurador.
- **La copia de la DIMM no pisa el lector**: se escribe un bloque por cuadro desde PADRead y solo si no hay un
  comando DI en curso. La cabecera lleva una generación que sube en cada guardado (para que la Pi sepa si hay algo
  nuevo) y la suma de la tarjeta de la imagen (si cambias la tarjeta de la imagen, la copia vieja no se usa).
- **La NetDIMM deja leer y escribir la DIMM por la red mientras el juego corre** (paquetes 0x05/0x04 de la biblioteca
  netdimm). En NAOMI las consultas "peek" las contesta el programa; aquí no hace falta: la Pi lee la memoria
  directamente.
- **`boot.id` con ID SBEY**: el mismo que las otras imágenes propias que ya arrancan en la placa. Con un ID que no
  conoce, Dolphin avisa y usa mandos por defecto.
- **Sin música de streaming**: Mario Kart DD lee su música (`.ast`) como ficheros normales; no usa DTK, que la media
  board no tiene, ni hace falta alinear nada.

## Probar en Dolphin
Dolphin 2609 o posterior (modo Triforce), con **una carpeta de usuario propia** (`-u`) con SegaBoot en `Triforce/` y,
para ver la ventana en segundo plano, `[Display] RenderToMain = True`. Dolphin llama a esta imagen `GEYJ6E`.
1. Compilar el módulo con `EXTRA=-DPRUEBA` y construir la imagen: pulsa A cada 3 s y START solo en los primeros
   segundos (en carrera, START pausa el juego y estropea cualquier medida).
2. `herramientas/serie.ps1 -bin IMAGEN -nombre a -cada 10 -n 12 -dolphin RUTA\Dolphin.exe -usuario CARPETA` arranca,
   saca 12 capturas y cierra **solo su** Dolphin. Sin `-keep` borra antes `tridimm_GEYJ6E.bin`: si no, la prueba
   carga la tarjeta que guardó la anterior.
3. `python herramientas/hoja.py "cap/a_*.png" hoja.png` junta las capturas en una hoja.
4. Que llegue al menú no demuestra que cargue la partida: hay que ver algo desbloqueado (los 20 personajes en la
   selección). `herramientas/dimm_tarjeta.py CARPETA/Triforce/tridimm_GEYJ6E.bin` dice si hay copia y su generación.

## Agradecimientos
- [SwareJonge/mkdd](https://github.com/SwareJonge/mkdd): descompilación de Mario Kart: Double Dash!!; sus símbolos
  de la versión PAL y el código de la biblioteca CARD y de JUTGamePad han hecho esto posible.
- [Dolphin](https://github.com/dolphin-emu/dolphin): la emulación de la media board y la placa base.
- [cdmn1/triforce-ikrg](https://github.com/cdmn1/triforce-ikrg): empaquetado netboot de Triforce.
- [DragonMinded/netboot](https://github.com/DragonMinded/netboot): la biblioteca netdimm (lectura y escritura de la DIMM por red).
