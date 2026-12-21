/* Mario Kart: Double Dash!! (GM4P01) en la Triforce real, mueble de Crazy Taxi.
 *
 * - Mandos: se engancha al final de PADRead (0x800edc48). Pide por SITransfer el estado JVS a la placa base
 *   (paquete SI 0x70, como en F-Zero GX) y lo escribe en el mando 1 de GameCube.
 * - Reinicio al recibir otro juego: buzon de la NetDIMM (como Mario Kart GP, el MAME y F-Zero GX).
 * - Pantalla de diagnostico: boton de test, o cuando el juego pide el codigo de error del lector (E0).
 * - Tarjeta de memoria emulada en la ranura A: la Triforce no tiene ranuras. Se sustituyen solo las funciones de la
 *   biblioteca CARD que tocan el hardware (sondeo, montaje, leer, escribir, borrar sector); el resto de la biblioteca
 *   (directorio, FAT, sumas) trabaja igual que con una tarjeta de verdad. La tarjeta vive en RAM (tf_card, 24 bloques
 *   de 8 KB con formato de tarjeta de 4 Mbit) y su contenido inicial va dentro de la imagen.
 *   Lo que el juego guarda se copia a la DIMM (DIMM_CARD) poco a poco, un bloque por cuadro, con una cabecera con suma:
 *   al arrancar, si esa copia es valida y sale de la misma tarjeta de la imagen (o la puso la Pi: base 0xffffffff),
 *   se usa en vez de la de la imagen.
 */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
typedef signed char s8; typedef short s16; typedef int s32; typedef long long s64;

/* ---------------- funciones del juego (PAL, Release_eu de SwareJonge/mkdd) ---------------- */
typedef void (*SICallback)(int chan, u32 sr, void *ctx);
typedef void (*CARDCallback)(s32 chan, s32 result);
#define SITransfer ((int (*)(int, void *, u32, void *, u32, SICallback, s64))0x800ef71c)
#define OSDisableInterrupts ((int (*)(void))0x800e8740)
#define OSRestoreInterrupts ((int (*)(int))0x800e8768)
#define OSGetFontEncode ((u16 (*)(void))0x800e86e8)
#define __OSLockSramEx ((u8 * (*)(void))0x800ea6cc)
#define __OSUnlockSramEx ((int (*)(int))0x800eaa88)
#define DCStoreRange ((void (*)(void *, u32))0x800e7098)
#define DCFlushRange ((void (*)(void *, u32))0x800e7068)
#define __CARDVerify ((s32 (*)(void *))0x800b6eac)
#define __CARDPutControlBlock ((s32 (*)(void *, s32))0x800b47d0)
#define __CARDDefaultApiCallback ((CARDCallback)0x800b37b8)
#define CARDBLOCK ((CARDControl *)0x80371310)

/* ---------------- mandos ---------------- */
typedef struct { u16 button; s8 sx, sy, cx, cy; u8 tl, tr, aa, ab; s8 err; u8 pad; } PADStatus;
#define PAD_LEFT 0x0001
#define PAD_RIGHT 0x0002
#define PAD_DOWN 0x0004
#define PAD_UP 0x0008
#define PAD_Z 0x0010
#define PAD_R 0x0020
#define PAD_L 0x0040
#define PAD_A 0x0100
#define PAD_B 0x0200
#define PAD_X 0x0400
#define PAD_Y 0x0800
#define PAD_START 0x1000

static u8 out[128] __attribute__((aligned(32)));
static u8 in[128] __attribute__((aligned(32)));
static volatile int done;
static int busy, wait, stage, fails, ok;
static u8 sys, sw0, sw1;
static u16 an[3];

static void cb(int chan, u32 sr, void *ctx) { (void)chan; (void)sr; (void)ctx; done = 1; }

static void start(const u8 *f, int n)
{
    for (int i = 0; i < 128; i++) out[i] = in[i] = 0;
    out[0] = 0x70; out[1] = 2 + n; out[2] = 0x40; out[3] = n;
    for (int i = 0; i < n; i++) out[4 + i] = f[i];
    u8 s = 0; for (int i = 0; i < 127; i++) s += out[i];
    out[127] = (u8)~s;                       /* la placa base real exige la suma en el byte 127 */
    done = 0;
    if (SITransfer(0, out, 128, in, 128, cb, 0)) { busy = 1; wait = 0; }
}

static int unesc(const u8 *s, int n, u8 *d, int cap)
{
    int w = 0;
    for (int i = 0; i < n; i++) {
        u8 v = s[i];
        if (v == 0xD0) { if (++i >= n) return -1; v = s[i] + 1; }
        if (w >= cap) return -1;
        d[w++] = v;
    }
    return w;
}

static void parse(void)
{
    ok = 0;
    if (in[0] != 0x01 || in[2] != 0x40 || in[4] != 0xE0) return;
    u8 d[48];
    int n = unesc(in + 5, in[3] - 1, d, sizeof(d));
    if (n < 9 || d[0] != 0x00 || d[2] != 0x01 || d[3] != 0x01) return;
    sys = d[4]; sw0 = d[5]; sw1 = d[6];
    an[0] = 0x8000; an[1] = an[2] = 0;
    if (n >= 18 && d[9] == 0x01) {
        u16 a0 = (d[10] << 8) | d[11], a1 = (d[12] << 8) | d[13], a2 = (d[14] << 8) | d[15];
        /* Dolphin devuelve 0x8000 fijo en todos: sin volante ni pedales */
        if (!(a0 == 0x8000 && a1 == 0x8000 && a2 == 0x8000)) { an[0] = a0; an[1] = a1; an[2] = a2; }
    }
    ok = 1;
}

static void jvs(void)
{
    static const u8 reset[] = {0xE0, 0xFF, 0x03, 0xF0, 0xD9, 0xCB};
    static const u8 addr[] = {0xE0, 0xFF, 0x03, 0xF1, 0x01, 0xF4};
    static const u8 poll[] = {0xE0, 0x01, 0x06, 0x20, 0x02, 0x02, 0x22, 0x04,
                              0x01 + 0x06 + 0x20 + 0x02 + 0x02 + 0x22 + 0x04};
    if (busy) {
        if (!done) { if (++wait < 20) return; busy = 0; ok = 0; }   /* unos 20 cuadros sin respuesta */
        else { busy = 0; if (stage >= 3) parse(); }
    }
    if (stage >= 3 && !ok && ++fails >= 120) { fails = 0; stage = 0; }
    if (ok) fails = 0;
    switch (stage) {
    case 0: case 1: start(reset, sizeof(reset)); if (busy) stage++; break;
    case 2: start(addr, sizeof(addr)); if (busy) stage++; break;
    default: start(poll, sizeof(poll)); break;
    }
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---------------- lector (DI) ----------------
 * Solo se usa si esta libre (DICR sin TSTART y DISR sin interrupciones pendientes), con las interrupciones
 * desactivadas; los comandos van cifrados con las claves que dejo SegaBoot (0x80002600). */
#define DIR ((volatile u32 *)0xCC006000)
#define KEYS ((volatile u32 *)0x80002600)

static u32 irq_off(void) { u32 m; __asm__ volatile("mfmsr %0" : "=r"(m)); __asm__ volatile("mtmsr %0" :: "r"(m & ~0x8000u)); return m; }
static void irq_on(u32 m) { __asm__ volatile("mtmsr %0" :: "r"(m)); }
static void cache_inv(void *a, u32 n) { for (u32 i = 0; i < n; i += 32) __asm__ volatile("dcbi 0,%0" :: "r"((u8 *)a + i) : "memory"); __asm__ volatile("sync"); }
static void cache_flush(void *a, u32 n) { for (u32 i = 0; i < n; i += 32) __asm__ volatile("dcbf 0,%0" :: "r"((u8 *)a + i) : "memory"); __asm__ volatile("sync"); }

static u32 di_sr, di_msr;

/* Toma el lector si esta libre. 1 = tomado (interrupciones fuera hasta di_release) */
static int di_claim(void)
{
    di_msr = irq_off();
    di_sr = DIR[0];
    if ((DIR[7] & 1) || (di_sr & 0x54)) { irq_on(di_msr); return 0; }
    return 1;
}

static void di_release(void)
{
    DIR[0] = (di_sr & 0x2A) | 0x54;          /* mascaras del juego; borra lo nuestro */
    irq_on(di_msr);
}

/* dir: 0 lectura DMA, 1 escritura DMA, 2 inmediato. Devuelve 1 bien, 0 error, -1 sin respuesta */
static int di(u32 op, u32 w1, u32 w2, void *buf, u32 len, int dir)
{
    if (dir == 1) cache_flush(buf, len); else if (dir == 0) cache_inv(buf, len);
    DIR[0] = 0x54;                              /* borra TC/DE/BRK con las mascaras a 0 */
    DIR[2] = ((1u << 16) | op) ^ KEYS[0];
    DIR[3] = w1 ^ KEYS[1];
    DIR[4] = w2 ^ KEYS[2];
    if (dir < 2) { DIR[5] = (u32)buf & 0x1FFFFFFF; DIR[6] = len; }
    __asm__ volatile("sync");
    DIR[7] = dir == 2 ? 1 : dir == 1 ? 7 : 3;
    for (u32 n = 0; n < 4000000u; n++)
        if (!(DIR[7] & 1)) {
            u32 sr = DIR[0];
            if (dir == 0) cache_inv(buf, len);
            return !(sr & 0x04);
        }
    return -1;
}

#define EXEC() di((1u << 8) | 0xAB, 0, 4, 0, 0, 2)

/* ---------------- reinicio por el buzon de la NetDIMM ---------------- */
static u8 bzb[32] __attribute__((aligned(32)));
static int bz_st, bz_cnt, bz_try;
static u32 bz_base, bz_param, bz_hdr, bz_pk, bz_last;

static void hot_reset(void)
{
    irq_off();
    *(volatile u16 *)0xCC002002 = 0;            /* VI apagado */
    for (u32 n = 0; n < 20000000u && (DIR[7] & 1); n++) ;   /* lector libre */
    /* reinicio del sistema sin tocar el lector (bit 2 = 1), como Mario Kart GP */
    *(volatile u32 *)0xCC003024 = 7;
    *(volatile u32 *)0xCC003024 = 4;
    for (;;) ;
}

static void netdimm(int force)
{
    if (!force && ++bz_cnt < 30) return;
    if (!di_claim()) return;                    /* lector ocupado: otra vez en el cuadro siguiente */
    bz_cnt = 0;
    int r = 1;
    /* Respaldo, como el MAME: la cabecera de la imagen (32 bytes en 0) cambia o deja de leerse cuando la Pi esta
     * mandando otro juego. Dos cambios o tres errores seguidos: reiniciar. */
    {
        static u8 hb[32] __attribute__((aligned(32)));
        static u8 h0[32];
        static int have, errrow, chrow;
        for (int i = 0; i < 32; i++) hb[i] = 0;
        int h = di(0xA8, 0, 32, hb, 32, 0);
        if (h <= 0) errrow++;
        else {
            errrow = 0;
            int diff = 0;
            for (int i = 0; i < 32; i++) { if (!have) h0[i] = hb[i]; else if (h0[i] != hb[i]) diff = 1; }
            have = 1;
            chrow = diff ? chrow + 1 : 0;
        }
        bz_hdr = errrow | chrow << 8;
        if (errrow >= 3 || chrow >= 2) hot_reset();
    }
    if (bz_st < 0) { di_release(); return; }
    if (bz_st == 0) {
        for (int i = 0; i < 32; i++) bzb[i] = 0;
        if ((r = di(0xA8, 0x80000000u >> 2, 32, bzb, 32, 0)) > 0) {
            bz_param = ((bzb[0] | bzb[1] << 8) & 0x100) ? 0 : 1;
            for (int i = 0; i < 32; i++) bzb[i] = 0;
            if ((r = di(0xA8, 0x80000040u >> 2, 32, bzb, 32, 0)) > 0) {
                if (bzb[4] == 'G' && bzb[5] == 'C' && bzb[6] == 'A' && bzb[7] == 'M') {
                    bz_base = (bzb[0] | bzb[1] << 8 | bzb[2] << 16 | (u32)bzb[3] << 24) - 0x700000u;
                    bz_st = 1;
                } else {
                    for (int i = 0; i < 32; i++) bzb[i] = 0;
                    bzb[0] = 1;
                    r = di(0xAA, 0x80000040u >> 2, 32, bzb, 32, 1);
                    if (++bz_try > 20) bz_st = -2;
                }
            }
        }
    } else if ((r = di((bz_param << 8) | 0xAB, 0, 4, 0, 0, 2)) > 0) {
        for (int i = 0; i < 32; i++) bzb[i] = 0;
        if ((r = di(0xA8, bz_base >> 2, 32, bzb, 32, 0)) > 0 && (bzb[2] | bzb[3]) && !(bzb[3] & 0x80)) {
            u8 h0 = bzb[0], h1 = bzb[1], h2 = bzb[2], h3 = bzb[3];
            for (int t = 0; t < 10; t++) {        /* esperar a que la casilla de respuestas este libre */
                di((bz_param << 8) | 0xAB, 0, 4, 0, 0, 2);
                for (int i = 0; i < 32; i++) bzb[i] = 0;
                if (di(0xA8, (bz_base + 0x20) >> 2, 32, bzb, 32, 0) <= 0 || !(bzb[2] | bzb[3])) break;
            }
            for (int i = 0; i < 32; i++) bzb[i] = 0;
            bzb[0] = h0; bzb[1] = h1; bzb[2] = h2; bzb[3] = h3 | 0x80;
            di((bz_param << 8) | 0xAB, 0, 4, 0, 0, 2);
            di(0xAA, (bz_base + 0x20) >> 2, 32, bzb, 32, 1);
            di((bz_param << 8) | 0xAB, 0, 4, 0, 0, 2);
            /* Cualquier peticion reinicia salvo 0x17 (la hora, timehack.py cada 5 min). El filtro de Mario Kart GP
             * ("solo el paquete 7 del grupo 0") no reacciona al envio de la Pi: comprobado en la placa con el MAME
             * (20-dic) y con este juego (21-dic). */
            bz_pk++; bz_last = h0 | h1 << 8 | h2 << 16 | (u32)h3 << 24;
            if (h2 != 0x17 && (h3 & 0x7F) != 0x17) hot_reset();
        }
    }
    if (r < 0) bz_st = -1;                      /* el lector no contesta: no volver a intentarlo */
    di_release();
}

/* ---------------- tarjeta de memoria emulada ---------------- */
typedef struct {
    s32 attached, result;
    u16 size, pageSize;
    s32 sectorSize;
    u16 cBlock, vendorID;
    s32 latency;
    u8 id[12];
    s32 mountStep, formatStep;
    u32 scramble;
    u8 task[0x50];
    void *workArea;                 /* 0x80 */
    void *currentDir, *currentFat;
    u32 threadQueue[2];
    u8 cmd[9];
    s32 cmdlen;                     /* 0xa0 */
    u32 mode;
    s32 retry, repeat;
    u32 addr;
    void *buffer;
    s32 xferred;
    u16 freeNo, startBlock;
    void *fileInfo;
    CARDCallback extCallback, txCallback, exiCallback, apiCallback, xferCallback, eraseCallback, unlockCallback;
    u32 alarm[10] __attribute__((aligned(8)));     /* 0xe0 */
    u32 cid;                        /* 0x108 */
    const void *diskID;
} CARDControl;
typedef char check_size[sizeof(CARDControl) == 0x110 ? 1 : -1];
typedef char check_work[__builtin_offsetof(CARDControl, workArea) == 0x80 ? 1 : -1];
typedef char check_api[__builtin_offsetof(CARDControl, apiCallback) == 0xd0 ? 1 : -1];
typedef char check_cid[__builtin_offsetof(CARDControl, cid) == 0x108 ? 1 : -1];

#define SECT 0x2000u
#define NBLK 24u                        /* bloques de la tarjeta en RAM (5 de sistema + 19 libres) */
#define CARD_BYTES (SECT * NBLK)
#define DIMM_CARD 0x1F400000u           /* copia en la DIMM: cabecera; los bloques desde +0x8000 */
#define MAGIC 0x54464D43u               /* "TFMC" */

extern u8 tf_card[CARD_BYTES];          /* lo rellena el script con la tarjeta inicial */
static u32 dirty;                       /* un bit por bloque: pendiente de copiar a la DIMM */
static int mounted_once;
static u32 base_sum;                    /* suma de la tarjeta de la imagen */
static u32 gen;
static struct { u32 magic, game, gen, base, sum, nsum, nblk, pad; } hdr __attribute__((aligned(32)));

static u32 card_sum(void)
{
    u32 s = 0;
    const u32 *p = (const u32 *)tf_card;
    for (u32 i = 0; i < CARD_BYTES / 4; i++) s = (s << 1 | s >> 31) + p[i];
    return s;
}

static void checksum(const void *ptr, int len, u16 *cs, u16 *csi)
{
    const u16 *p = ptr;
    u16 a = 0, b = 0;
    for (int i = 0; i < len / 2; i++) { a += p[i]; b += (u16)~p[i]; }
    if (a == 0xFFFF) a = 0;
    if (b == 0xFFFF) b = 0;
    *cs = a; *csi = b;
}

/* La copia de la DIMM, si vale, sustituye a la tarjeta de la imagen. Se lee dos veces: la primera solo para la suma
 * (en el area de trabajo del juego, que se rellena despues), la segunda sobre tf_card. */
static int dimm_read(u32 off, void *buf, u32 len)
{
    for (int t = 0; t < 200000; t++) {
        if (di_claim()) {
            int r = di(0xA8, (DIMM_CARD + off) >> 2, len, buf, len, 0);
            di_release();
            return r > 0;
        }
    }
    return 0;
}

static void dimm_load(void *scratch)
{
    if (!dimm_read(0, &hdr, 32)) return;
    if (hdr.magic != MAGIC || hdr.game != *(u32 *)0x80000000 || (hdr.base != base_sum && hdr.base != 0xFFFFFFFFu) || hdr.sum != ~hdr.nsum ||
        hdr.nblk != NBLK)
        return;
    u32 s = 0;
    for (u32 b = 0; b < NBLK; b++) {
        if (!dimm_read(0x8000 + b * SECT, scratch, SECT)) return;
        const u32 *p = scratch;
        for (u32 i = 0; i < SECT / 4; i++) s = (s << 1 | s >> 31) + p[i];
    }
    if (s != hdr.sum) return;
    for (u32 b = 0; b < NBLK; b++)
        if (!dimm_read(0x8000 + b * SECT, tf_card + b * SECT, SECT)) return;
    gen = hdr.gen;
}

/* Un bloque pendiente por llamada (desde PADRead, cada cuadro); al acabar, la cabecera. */
static void dimm_flush(void)
{
    if (!mounted_once || !dirty) return;
    u32 b = 0;
    while (!(dirty & (1u << b))) b++;
    if (!di_claim()) return;
    dirty &= ~(1u << b);
    if (di(0xAA, (DIMM_CARD + 0x8000 + b * SECT) >> 2, SECT, tf_card + b * SECT, SECT, 1) <= 0) dirty |= 1u << b;
    EXEC();
    if (!dirty) {
        hdr.magic = MAGIC; hdr.game = *(u32 *)0x80000000; hdr.gen = ++gen; hdr.base = base_sum;
        hdr.sum = card_sum(); hdr.nsum = ~hdr.sum; hdr.nblk = NBLK; hdr.pad = 0;
        di(0xAA, DIMM_CARD >> 2, 32, &hdr, 32, 1);
        EXEC();
    }
    di_release();
}

static void mark(u32 addr, u32 len)
{
    for (u32 b = addr / SECT; b < NBLK && b * SECT < addr + len; b++) dirty |= 1u << b;
}

/* La tarjeta esta en la ranura A (canal 0); la B, vacia. */
s32 tf_CARDProbeEx(s32 chan, s32 *memSize, s32 *sectorSize)
{
    if (chan < 0 || chan >= 2) return -128;
    if (chan == 1) return -3;                   /* CARD_RESULT_NOCARD */
    if (memSize) *memSize = 4;                  /* 4 Mbit */
    if (sectorSize) *sectorSize = SECT;
    return 0;
}

s32 tf_CARDMountAsync(s32 chan, void *workArea, CARDCallback detachCallback, CARDCallback attachCallback)
{
    if (chan < 0 || chan >= 2) return -128;
    if (chan == 1) return -3;
    CARDControl *c = &CARDBLOCK[chan];
    int en = OSDisableInterrupts();
    if (c->result == -1) { OSRestoreInterrupts(en); return -1; }
    c->result = -1;
    c->workArea = workArea;
    c->extCallback = detachCallback;
    c->apiCallback = attachCallback ? attachCallback : __CARDDefaultApiCallback;
    c->exiCallback = 0;
    c->attached = 1;
    c->mountStep = 7;
    c->currentDir = c->currentFat = 0;
    c->cid = 4;
    c->size = 4;
    c->sectorSize = SECT;
    c->cBlock = NBLK;                           /* la tarjeta dice 4 Mbit, pero solo se usan estos bloques */
    c->latency = 4;
    OSRestoreInterrupts(en);

    if (!mounted_once) {
        mounted_once = 1;
        base_sum = card_sum();
        dimm_load(workArea);
        dirty = NBLK >= 32 ? 0xFFFFFFFFu : (1u << NBLK) - 1;             /* la copia de la DIMM, siempre entera */
    }
    /* la tarjeta lleva la codificacion de la consola en la que se formateo: la de esta */
    u8 *id = tf_card;
    u16 enc = OSGetFontEncode();
    if (*(u16 *)(id + 0x24) != enc) {
        *(u16 *)(id + 0x24) = enc;
        checksum(id, 0x200 - 4, (u16 *)(id + 0x1FC), (u16 *)(id + 0x1FE));
        dirty |= 1;
    }
    /* el numero de serie de la tarjeta se comprueba contra el flash ID que guarda la SRAM al desbloquearla: se pone
     * el que le corresponde a este numero de serie (inverso de VerifyID) */
    s64 rand = *(s64 *)(id + 12);
    u8 *sram = __OSLockSramEx();
    for (int i = 0; i < 12; i++) {
        rand = (rand * 1103515245 + 12345) >> 16;
        sram[i] = (u8)(id[i] - (u8)rand);
        rand = ((rand * 1103515245 + 12345) >> 16) & 0x7FFF;
    }
    __OSUnlockSramEx(0);

    u8 *w = workArea;
    for (u32 i = 0; i < 5 * SECT; i++) w[i] = tf_card[i];
    DCStoreRange(workArea, 5 * SECT);
    s32 r = __CARDVerify(c);
    CARDCallback cbk = c->apiCallback;
    c->apiCallback = 0;
    __CARDPutControlBlock(c, r);
    cbk(chan, r);
    return 0;
}

static s32 done_xfer(s32 chan, CARDControl *c, s32 r, CARDCallback cbk)
{
    c->xferCallback = 0;
    if (c->apiCallback == 0) __CARDPutControlBlock(c, r);
    if (cbk) cbk(chan, r);
    return 0;
}

s32 tf___CARDRead(s32 chan, u32 addr, s32 length, void *dst, CARDCallback callback)
{
    CARDControl *c = &CARDBLOCK[chan];
    if (!c->attached) return -3;
    u32 n = (u32)length & ~511u;
    if (addr + n > CARD_BYTES) return done_xfer(chan, c, -5, callback);
    u8 *d = dst;
    for (u32 i = 0; i < n; i++) d[i] = tf_card[addr + i];
    DCStoreRange(dst, n);
    /* como el original al acabar: ReadCallback sigue leyendo en card->buffer */
    c->addr = addr + n; c->buffer = d + n; c->xferred += n; c->repeat = 0;
    return done_xfer(chan, c, 0, callback);
}

s32 tf___CARDWrite(s32 chan, u32 addr, s32 length, void *src, CARDCallback callback)
{
    CARDControl *c = &CARDBLOCK[chan];
    if (!c->attached) return -3;
    u32 n = (u32)length & ~127u;
    if (addr + n > CARD_BYTES) return done_xfer(chan, c, -5, callback);
    const u8 *s = src;
    for (u32 i = 0; i < n; i++) tf_card[addr + i] = s[i];
    mark(addr, n);
    c->addr = addr + n; c->buffer = (void *)(s + n); c->xferred += n; c->repeat = 0;
    return done_xfer(chan, c, 0, callback);
}

s32 tf___CARDEraseSector(s32 chan, u32 addr, CARDCallback callback)
{
    CARDControl *c = &CARDBLOCK[chan];
    (void)c;
    addr &= ~(SECT - 1);
    s32 r = 0;
    if (addr + SECT > CARD_BYTES) r = -5;
    else {
        for (u32 i = 0; i < SECT; i++) tf_card[addr + i] = 0xFF;
        mark(addr, SECT);
    }
    if (callback) callback(chan, r);
    return 0;
}

/* ---------------- pantalla de diagnostico ----------------
 * Desde la rutina de comandos del lector cuando el juego pide el codigo de error (E0), o con el boton de test.
 * Pinta en el XFB los 8 ultimos comandos del lector (CMD0 CMD1 CMD2 DISR DIIMMBUF DICR DICVR numero), el estado y
 * sigue atendiendo el buzon. */
static const u8 font[16][8] = {
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0}, {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0},
    {0x3C,0x66,0x06,0x0C,0x30,0x60,0x7E,0}, {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0},
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0}, {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0},
    {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0}, {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0},
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0}, {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0},
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0}, {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0},
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0}, {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0},
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0}, {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0}};
static volatile u32 *fb;
static u32 fbw;

static void hexw(int col, int row, u32 v)
{
    for (int k = 0; k < 8; k++) {
        const u8 *g = font[(v >> (28 - 4 * k)) & 15];
        volatile u32 *o = fb + (48 + row * 24) * fbw + 12 + (col * 9 + k) * 4;
        for (int y = 0; y < 16; y++, o += fbw) {
            u8 bits = g[y >> 1];
            for (int x = 0; x < 4; x++)
                o[x] = ((bits & (0x80 >> (2 * x))) ? 0xEB000000u : 0x10000000u) | 0x800080u |
                       ((bits & (0x40 >> (2 * x))) ? 0xEB00u : 0x1000u);
        }
    }
}

static u32 err_code, err_lr;
void tf_diag(void);

/* La biblioteca DVD guarda el codigo de un error grave (__DVDStoreErrorCode) antes de sacar su pantalla "An error
 * has occurred": en vez de eso, nuestra pantalla de diagnostico, con el codigo y quien lo guarda (fila 1). */
void tf_dvderr(u32 code)
{
    err_code = code;
    err_lr = (u32)__builtin_return_address(0);
    tf_diag();
}

void tf_diag(void)
{
    __asm__ volatile("mfmsr 3; rlwinm 3,3,0,17,15; mtmsr 3" ::: "r3");
    u32 sr = DIR[0], cr = DIR[7], imm = DIR[8], cvr = DIR[1];
    u32 t = *(volatile u32 *)0xCC00201C;
    u32 a = (t & 0x10000000) ? (t & 0xFFFFFF) << 5 : (t & 0xFFFFFF);
    fbw = ((*(volatile u16 *)0xCC002048 >> 8) & 0x7F) * 8;
    if (!fbw) fbw = 320;
    fb = (volatile u32 *)(0xC0000000u | a);
    for (u32 i = 0; i < fbw * 480; i++) fb[i] = 0x10801080;
    DIR[0] = 0x54;                              /* borra el error para poder usar el buzon */
    hexw(0, 0, sr); hexw(1, 0, cr); hexw(2, 0, imm); hexw(3, 0, cvr);
    hexw(4, 0, *(volatile u32 *)0x800024F4); hexw(5, 0, bz_st); hexw(6, 0, bz_base);
    hexw(7, 0, gen);
    hexw(0, 1, err_code); hexw(1, 1, err_lr); hexw(2, 1, bz_hdr); hexw(3, 1, bz_pk); hexw(4, 1, bz_last);
    hexw(5, 1, bz_try);
    u32 idx = *(volatile u32 *)0x800024F0 & 0xE0;
    for (int r = 0; r < 8; r++) {
        volatile u32 *e = (volatile u32 *)(0x80002500 + ((idx + 32 * r) & 0xE0));
        for (int c = 0; c < 8; c++) hexw(c, 2 + r, e[c]);
    }
    for (;;) {
        for (volatile u32 n = 0; n < 3000000; n++) ;
        netdimm(1);
    }
}

/* ---------------- mando 1 ----------------
 * volante = stick; acelerador = A; freno = B; palanca arriba = X (objeto) + stick arriba (lanzar hacia delante,
 * menus); palanca abajo = R (derrape) + stick abajo; START = START (al soltarlo); START + palanca = Z (cambiar de piloto). */
void tf_pad(PADStatus *st)
{
    netdimm(0);
    dimm_flush();
    jvs();
#ifdef PRUEBA
    if (!ok) { ok = 1; sw0 = 0; an[0] = 0x8000; an[1] = an[2] = 0; }
#endif
    if (!ok) return;
    if (sys & 0x80) tf_diag();               /* boton de test: pantalla de diagnostico */
    PADStatus *p = &st[0];
    u16 b = 0;
    int sy = 0;
    /* JVS jugador 1: byte0 = start service arriba abajo izq der b1 b2 */
    int up = sw0 & 0x20, down = sw0 & 0x10;
    /* START se manda al soltarlo, y solo si no se ha usado con la palanca: si se mandara al pulsarlo, START + palanca
     * (Z) pausaria la carrera antes de llegar a la palanca */
    static int st_held, st_used, st_pulse;
    if (sw0 & 0x80) {
        st_held = 1;
        if (up || down) { b |= PAD_Z; st_used = 1; }
    } else {
        if (st_held && !st_used) st_pulse = 8;
        st_held = st_used = 0;
        if (up) { b |= PAD_X; sy = 100; }
        if (down) { b |= PAD_R; sy = -100; }
    }
    if (sw0 & 0x08) b |= PAD_LEFT;
    if (sw0 & 0x04) b |= PAD_RIGHT;
    if (sw0 & 0x02) b |= PAD_A;
    if (sw0 & 0x01) b |= PAD_B;
    if (st_pulse) { st_pulse--; b |= PAD_START; }
    /* volante: centro medido en este mueble (el mismo que usa el parche de Mario Kart GP) y una zona muerta pequena */
    int wheel = ((int)an[0] - 0x83C0) / 280;          /* +-117 */
    if (wheel > -4 && wheel < 4) wheel = 0;
    int gas = an[1] >> 8, brake = an[2] >> 8;          /* 0..255 */
    /* diagnostico: START + acelerador + freno 3 s (el boton de TEST no le llega al juego en la Triforce) */
    static int combo;
    if ((sw0 & 0x80) && gas > 0x40 && brake > 0x40) { if (++combo > 180) tf_diag(); } else combo = 0;
    if (gas > 0x40) b |= PAD_A;
    if (brake > 0x40) b |= PAD_B;
    p->button = b;
    p->sx = (s8)clamp(wheel, -100, 100);
    p->sy = (s8)sy;
    p->cx = p->cy = 0;
    p->tl = (b & PAD_L) ? 255 : 0;
    p->tr = (b & PAD_R) ? 255 : 0;
    p->aa = p->ab = 0;
    p->err = 0;
#ifdef PRUEBA
    static int t; ++t; if (t % 90 < 6) p->button |= (t < 700 && (t / 90) % 3 == 1) ? PAD_START : PAD_A;   /* prueba en Dolphin: A, START, A... (START solo al principio: en carrera pausa) */
#endif
}

/* JUTGamePad::read solo atiende un puerto si SIProbe dice que hay un mando de GameCube; en la Triforce el puerto 1
 * es la placa base JVS (llamada en 0x8001dd9c) */
#define SIProbe ((u32 (*)(s32))0x800eff6c)
u32 tf_SIProbe(s32 chan) { return chan == 0 ? 0x09000000u : SIProbe(chan); }

/* entrada desde PADRead: en 0x800edc48 (mr r3,r24) r23 = status + 4*12 */
__asm__(".section .text.entry,\"ax\"\n"
        ".globl tf_entry\n"
        "tf_entry:\n"
        "  stwu 1,-16(1)\n"
        "  addi 3,23,-48\n"
        "  bl tf_pad\n"
        "  addi 1,1,16\n"
        "  mr 3,24\n"
        "  b tf_back\n"
        ".previous\n");
