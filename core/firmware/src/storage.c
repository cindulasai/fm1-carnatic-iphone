/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * X0X / AMB-1: object map changed (see below). */
/* Persistent storage on the SPI NOR.
 *
 * Every object has an A/B sector pair. A save goes to the copy that is not
 * the current one: erase the sector, program the payload (from offset 256),
 * then the 32-byte header at offset 0 last. The header is the commit record;
 * on load the valid copy with the highest seq wins, so a torn write leaves
 * the previous copy in charge.
 *
 * Flash access goes through three hooks (also used by the host test):
 *   st_read(off, dst, n)   st_erase(off)   st_prog(off, src, n)
 */
#define ST_MAGIC 0x30583058u                   /* "X0X0": never mistaken for a Felucca object */
#define ST_SECTOR 4096u
#define ST_PAYLOAD_OFF 256u
#define ST_PAYLOAD_MAX (ST_SECTOR - ST_PAYLOAD_OFF)

/* flash map, AMB-1 (plat.h OBJ_*): the project at 0xFC000 (Felucca's FL_GLOB), the panel calibration at
 * 0xDC000 (Felucca's user-preset area). Nothing above 0xDFFFF: 0xE0000.. is the update loader's
 * staging area. The magic is X0X's, so a project is told apart by its own magic (project.c). */
typedef struct {
    uint32_t magic;
    uint16_t type, slot;
    uint32_t seq, len, crc, rsv[2];
    uint32_t hcrc;
} st_hdr_t;

static int st_read(uint32_t off, void *dst, uint32_t n);
static int st_erase(uint32_t off);
static int st_prog(uint32_t off, const void *src, uint32_t n);

static uint32_t st_crc_on(uint32_t c, const void *p, uint32_t n)   /* zlib CRC-32, 4 bits per step; c: so far, inverted */
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    const uint8_t *b = p;
    while (n--) {
        c ^= *b++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return c;
}
static uint32_t st_crc32(const void *p, uint32_t n) { return ~st_crc_on(0xFFFFFFFFu, p, n); }

static uint32_t st_sector(uint32_t obj, uint32_t copy)  /* flash offset of copy A (0) / B (1) */
{
    if (obj >= OBJ_SCENE1 && obj <= OBJ_SCENE3)
        return (obj == OBJ_SCENE3 ? 0xDE000u : 0x9B000u + (obj - OBJ_SCENE1) * 2u * ST_SECTOR) + copy * ST_SECTOR;
    return (obj == OBJ_PANEL ? 0xDC000u : obj == OBJ_PACK ? 0x97000u : obj == OBJ_PROJ_B ? 0x99000u : 0xFC000u) +
           copy * ST_SECTOR;
}

static uint8_t st_buf[ST_PAYLOAD_MAX] __attribute__((aligned(4)));

static int st_head(uint32_t obj, uint32_t copy, st_hdr_t *h)   /* commit record valid: 0 */
{
    if (obj >= OBJ_NOBJ)
        return -1;
    if (st_read(st_sector(obj, copy), h, sizeof *h))
        return PLAT_STORE_READ_ERROR;
    if (h->magic != ST_MAGIC || h->type != obj || h->len > ST_PAYLOAD_MAX ||
        h->hcrc != st_crc32(h, sizeof *h - 4u))
        return -1;
    return 0;
}

static int st_body(uint32_t obj, uint32_t copy, const st_hdr_t *h)   /* payload -> st_buf, CRC ok: 0 */
{
    if (st_read(st_sector(obj, copy) + ST_PAYLOAD_OFF, st_buf, h->len))
        return PLAT_STORE_READ_ERROR;
    if (st_crc32(st_buf, h->len) != h->crc)
        return -1;
    return 0;
}

/* the current copy: the valid one with the highest seq (A on a tie), -1 when
 * neither is valid. Headers first, so only the winner's payload is read (it
 * is left in st_buf); *h gets its header. */
static int st_current(uint32_t obj, st_hdr_t *h)
{
    st_hdr_t a, b;
    int va = st_head(obj, 0, &a) == 0, vb = st_head(obj, 1, &b) == 0;
    if (vb && (!va || b.seq > a.seq)) {
        if (st_body(obj, 1, &b) == 0) {
            *h = b;
            return 1;
        }
        vb = 0;
    }
    if (va && st_body(obj, 0, &a) == 0) {
        *h = a;
        return 0;
    }
    if (vb && st_body(obj, 1, &b) == 0) {
        *h = b;
        return 1;
    }
    return -1;
}

/* load object into dst (up to max bytes); returns the length, or -1 */
static int st_load(uint32_t obj, void *dst, uint32_t max)
{
    uint32_t i;
    st_hdr_t h;
    if (st_current(obj, &h) < 0)
        return -1;
    if (h.len > max)
        h.len = max;
    for (i = 0; i < h.len; i++)
        ((uint8_t *)dst)[i] = st_buf[i];
    return (int)h.len;
}

/* Explicit copies let a multi-object transaction preserve its committed generation. */
static int st_load_copy(uint32_t obj, uint32_t copy, void *dst, uint32_t max, uint32_t *seq)
{
    st_hdr_t h;
    uint32_t i;
    if (copy > 1u) return -1;
    const int head = st_head(obj, copy, &h);
    if (head) return head;
    if (h.len > max) return -1;
    const int body = st_body(obj, copy, &h);
    if (body) return body;
    for (i = 0; i < h.len; i++) ((uint8_t *)dst)[i] = st_buf[i];
    *seq = h.seq;
    return (int)h.len;
}

static int st_save_copy(uint32_t obj, uint32_t copy, const void *src, uint32_t len)
{
    uint32_t seq, base, off;
    int cur, rc;
    st_hdr_t h;
    if (obj >= OBJ_NOBJ || copy > 1u || len > ST_PAYLOAD_MAX)
        return -1;
    cur = st_current(obj, &h);
    seq = cur < 0 ? 0u : h.seq;
    base = st_sector(obj, copy);
    for (off = 0; off < len; off++)
        st_buf[off] = ((const uint8_t *)src)[off];    /* the driver wants RAM sources */
    if ((rc = st_erase(base)) != 0)
        return rc;
    for (off = 0; off < len; off += 256u) {
        uint32_t n = len - off > 256u ? 256u : len - off;
        if ((rc = st_prog(base + ST_PAYLOAD_OFF + off, st_buf + off, n)) != 0)
            return rc;
    }
    h.magic = ST_MAGIC;
    h.type = (uint16_t)obj;
    h.slot = (uint16_t)copy;
    h.seq = seq + 1u;
    h.len = len;
    h.crc = st_crc32(st_buf, len);
    h.rsv[0] = h.rsv[1] = 0xFFFFFFFFu;
    h.hcrc = st_crc32(&h, sizeof h - 4u);
    if ((rc = st_prog(base, &h, sizeof h)) != 0)       /* the commit record, last */
        return rc;
    {   /* read back: a write-protected or failing part must not report SAVED */
        st_hdr_t chk;
        uint32_t c = copy;
        if (st_head(obj, c, &chk) || chk.seq != h.seq || st_body(obj, c, &chk))
            return -7;
    }
    return 0;
}

static int st_save(uint32_t obj, const void *src, uint32_t len)
{
    st_hdr_t h;
    int cur = st_current(obj, &h);
    return st_save_copy(obj, cur == 0 ? 1u : 0u, src, len);
}

/* A small number kept beside an object without erasing anything: one word more in the erased tail of its current copy's
 * sector, under 1 ms, so it can be done while music plays. The last whole word counts, or all in order (each); a save
 * of the object starts a new tail. For objects of up to 256 bytes (a longer one, another firmware's, has none). */
#define ST_TAIL 512u
#define ST_TAIL_N ((ST_SECTOR - ST_TAIL) / 4u)
static int st_tail(uint32_t obj, uint32_t *base, uint32_t *used, void (*each)(uint32_t))   /* the number, -1: none yet, -2: no object */
{
    st_hdr_t h;
    uint32_t i, w;
    int copy = st_current(obj, &h), v = -1;
    if (copy < 0 || h.len > ST_TAIL - ST_PAYLOAD_OFF)
        return -2;
    *base = st_sector(obj, (uint32_t)copy) + ST_TAIL;
    *used = 0;
    if (st_read(*base, st_buf, ST_TAIL_N * 4u))
        return -2;
    for (i = 0; i < ST_TAIL_N; i++) {
        w = ((const uint32_t *)(const void *)st_buf)[i];
        if (w != 0xFFFFFFFFu)
            *used = i + 1u;
        if ((w >> 16 ^ (w & 0xFFFFu)) == 0xFFFFu && !(w & 0x8000u)) {
            v = (int)(w & 0xFFFFu);
            if (each) each(w & 0xFFFFu);
        }
    }
    return v;
}

static int st_tail_add(uint32_t obj, uint32_t v)   /* v: 0..32767; 0 = kept, else no object or no room */
{
    uint32_t base, used, w = (v & 0x7FFFu) | (~v & 0x7FFFu) << 16 | 0x80000000u;
    if (st_tail(obj, &base, &used, 0) == -2 || used >= ST_TAIL_N)
        return -1;
    return st_prog(base + used * 4u, &w, 4u);
}

/* Songs: PLAT_SONGS places share ST_BLOCKS sectors, each song in as many as it needs, wherever they are free: its header in
 * the lowest, the song after it from ST_PAYLOAD_OFF on, through the others in order. A song goes to sectors no other uses, its header last,
 * and only then does its place's old one go: a power cut at any moment leaves every other song whole. */
#define ST_SONG_MAGIC 0x474E5353u              /* "SSNG" */
#define ST_SONG_AT 0xA1000u
#define ST_BLOCKS 42
typedef struct { st_hdr_t h; uint8_t map[6], rsv[2]; uint32_t crc; } st_song_hdr_t;   /* h.type 0: the first version's, two sectors, no map */
static struct { uint32_t seq, info, secs; uint8_t map[6]; } st_song[PLAT_SONGS];      /* each place's sectors, a bit each; none: empty */
static uint8_t st_song_read;
static uint32_t st_block(int block) { return ST_SONG_AT + (uint32_t)block * ST_SECTOR; }
static int st_in(const uint8_t map[6], int block) { return map[block / 8] >> (block % 8) & 1; }
static int st_nth(const uint8_t map[6], int n)     /* its n-th sector, -1: it has fewer */
{
    for (int b = 0; b < ST_BLOCKS; b++) if (st_in(map, b) && !n--) return b;
    return -1;
}
static int st_song_blocks(int place)
{
    int n = 0;
    for (int b = 0; b < ST_BLOCKS; b++) n += st_in(st_song[place].map, b);
    return n;
}
static int st_song_head(int block, st_song_hdr_t *h)
{
    if (st_read(st_block(block), h, sizeof *h) || h->h.magic != ST_SONG_MAGIC || h->h.slot >= PLAT_SONGS || h->h.len > PLAT_SONG_MAX ||
        h->h.hcrc != st_crc32(&h->h, sizeof h->h - 4u)) return -1;
    if (!h->h.type) {
        if (block & 1 || h->h.len > 2u * ST_SECTOR - ST_PAYLOAD_OFF) return -1;
        for (int i = 0; i < 6; i++) h->map[i] = 0;
        h->map[block / 8] = (uint8_t)(3u << (block % 8));
        return 0;
    }
    return h->crc != st_crc32(h, sizeof *h - 4u) || st_nth(h->map, 0) != block || st_nth(h->map, PLAT_SONG_BLOCKS(h->h.len) - 1) < 0;
}
static int st_songs_gone(int place, int keep)   /* every header of that place's (-1: all places') but keep's: its first word to 0,
                                                * no erase. All of them, for one that a power cut left behind would come back */
{
    st_song_hdr_t h;
    int rc = 0;
    for (int b = 0; b < ST_BLOCKS; b++)
        if (b != keep && !st_song_head(b, &h) && (place < 0 || h.h.slot == place)) {
            st_buf[0] = st_buf[1] = st_buf[2] = st_buf[3] = 0;
            rc |= st_prog(st_block(b), st_buf, 4u);
        }
    return rc;
}
static void st_songs(void)
{
    st_song_hdr_t h;
    if (st_song_read) return;
    st_song_read = 1;
    for (int i = 0; i < PLAT_SONGS; i++) for (int k = 0; k < 6; k++) st_song[i].map[k] = 0;
    for (int b = 0; b < ST_BLOCKS; b++) {
        if (st_song_head(b, &h) || (st_nth(st_song[h.h.slot].map, 0) >= 0 && (int32_t)(h.h.seq - st_song[h.h.slot].seq) < 0)) continue;
        for (int k = 0; k < 6; k++) st_song[h.h.slot].map[k] = h.map[k];
        st_song[h.h.slot].seq = h.h.seq, st_song[h.h.slot].info = h.h.rsv[0], st_song[h.h.slot].secs = h.h.rsv[1];
    }
}
static int st_songs_free(uint8_t map[6])       /* the sectors no song uses, and how many */
{
    int n = 0;
    st_songs();
    for (int k = 0; k < 6; k++) map[k] = 0;
    for (int b = 0; b < ST_BLOCKS; b++) {
        int used = 0;
        for (int i = 0; i < PLAT_SONGS; i++) used |= st_in(st_song[i].map, b);
        if (!used) map[b / 8] |= (uint8_t)(1u << (b % 8)), n++;
    }
    return n;
}
/* the song's bytes from off on, n of them in one page or one sector */
static uint32_t st_song_off(const uint8_t map[6], uint32_t off)
{
    off += ST_PAYLOAD_OFF;
    return st_block(st_nth(map, (int)(off / ST_SECTOR))) + off % ST_SECTOR;
}
static int st_song_load(int place, void *dst, uint32_t max)      /* its bytes, -1: none, or damaged */
{
    st_song_hdr_t h;
    st_songs();
    int first = (unsigned)place < PLAT_SONGS ? st_nth(st_song[place].map, 0) : -1;
    if (first < 0 || st_song_head(first, &h) || h.h.len > max) return -1;
    for (uint32_t off = 0; off < h.h.len; off += 256u)
        if (st_read(st_song_off(h.map, off), (uint8_t *)dst + off, h.h.len - off > 256u ? 256u : h.h.len - off)) return -1;
    return st_crc32(dst, h.h.len) == h.h.crc ? (int)h.h.len : -1;
}
static int st_song_drop(int place)
{
    st_songs();
    if ((unsigned)place >= PLAT_SONGS) return -1;
    int rc = st_songs_gone(place, -1);
    if (!rc) for (int k = 0; k < 6; k++) st_song[place].map[k] = 0;
    return rc;
}
static int st_song_save(int place, uint32_t info, uint32_t secs, const void *const part[3], const uint32_t size[3])
{
    st_song_hdr_t h, chk;
    uint32_t len = size[0] + size[1] + size[2], off, k = 0, at = 0, i;
    uint8_t room[6];
    int need = PLAT_SONG_BLOCKS(len), n, b, rc;
    if ((unsigned)place >= PLAT_SONGS || len > PLAT_SONG_MAX) return -1;
    if (st_songs_free(room) < need) return -1;
    for (b = n = 0; b < ST_BLOCKS; b++)
        if (st_in(room, b) && ++n > need) room[b / 8] &= (uint8_t)~(1u << (b % 8));
    for (n = 0; n < need; n++) if ((rc = st_erase(st_block(st_nth(room, n)))) != 0) return rc;
    h.h.crc = 0xFFFFFFFFu;
    for (off = 0; off < len; off += 256u) {
        uint32_t m = len - off > 256u ? 256u : len - off;
        for (i = 0; i < m; i++) {              /* (through RAM, a page at a time) */
            while (at == size[k]) k++, at = 0;
            st_buf[i] = ((const uint8_t *)part[k])[at++];
        }
        h.h.crc = st_crc_on(h.h.crc, st_buf, m);
        if ((rc = st_prog(st_song_off(room, off), st_buf, m)) != 0) return rc;
    }
    h.h.magic = ST_SONG_MAGIC;
    h.h.type = 1;
    h.h.slot = (uint16_t)place;
    h.h.seq = st_song[place].seq + 1u;
    h.h.len = len;
    h.h.crc = ~h.h.crc;
    h.h.rsv[0] = info, h.h.rsv[1] = secs;
    for (off = 0, k = 0xFFFFFFFFu; off < len; off += 256u) {     /* read back before its header makes it the song */
        uint32_t m = len - off > 256u ? 256u : len - off;
        if (st_read(st_song_off(room, off), st_buf, m)) return PLAT_STORE_READ_ERROR;
        k = st_crc_on(k, st_buf, m);
    }
    if (~k != h.h.crc) return -7;
    h.h.hcrc = st_crc32(&h.h, sizeof h.h - 4u);
    for (i = 0; i < 6; i++) h.map[i] = room[i];
    h.rsv[0] = h.rsv[1] = 0xFF;
    h.crc = st_crc32(&h, sizeof h - 4u);
    b = st_nth(room, 0);
    if ((rc = st_prog(st_block(b), &h, sizeof h)) != 0) return rc;
    if (st_song_head(b, &chk) || chk.h.seq != h.h.seq) return -7;
    st_songs_gone(place, b);                   /* (the old one: it lost to the new already) */
    for (i = 0; i < 6; i++) st_song[place].map[i] = room[i];
    st_song[place].seq = h.h.seq, st_song[place].info = info, st_song[place].secs = secs;
    return 0;
}
static int st_songs_clear(void)            /* all of them */
{
    st_song_read = 0;
    return st_songs_gone(-1, -1);
}
