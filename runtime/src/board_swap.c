/* Super Sonic's board (SRR-PS5, the user 2026-11-24): the Chaos Emerald gear's rider rides Blue Star II instead
 * of the Blue Star, with Blue Star II's two trails.
 *
 * The rider with the Chaos Emerald gear is drawn from one pack, PP18 (PP18M for CPU and multiplayer racers),
 * found by SR_DVDLOG on the user's disc. Its board is mesh 0 (bone 2, material 1, vertex list 0, display list 0)
 * with texture 0 (bd_snc, the Blue Star). Sonic's Blue Star II pack PS07 (PS07M) has the same skeleton and
 * the same layout, its board in a vertex list shared with the body. At start-up this file builds, from the
 * user's own disc, a copy of PP18 / PP18M whose board is Blue Star II's: the board's vertices are copied out
 * of PS07's shared list into a list of their own appended to the end of the object data, its display list is
 * rewritten for them, the mesh's and bone 2's bounding spheres come from PS07, and texture 0 is replaced.
 * Nothing of the game is stored: the copies live in memory for this run (mods.c serves them).
 *
 * The packs: Sonic Riders' LZ (u32be 0x80000001, u32be plain size, zeros to 0x20, then an MSB-first bit
 * stream: 0 + literal byte, or 1 + distance byte + length byte; documented by romhack/sonic_riders_lzss) around
 * an archive (u32 part offsets at 0x10: model, texture set, shadow model). The model is a Sega Ninja .gno
 * (NGIF, NGTL, NGOB, NOF0, NFN0, NEND; layout as in SRTE's sega-nn-gno-exporter).
 *
 * The trails come from the gear table, not the model: each record has a block (+0xC0..+0x1D0) with the trail
 * count and emitter positions; the Chaos Emerald (18) has the Blue Star's, Blue Star II (7) has two. That block
 * is swapped in game memory while the option is on (board_swap_frame). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game_addrs.h"
#include "runtime.h"
#include "settings.h"

int disc_find(const char* path, uint32_t* offset, uint32_t* size);
size_t disc_read(uint64_t offset, void* dst, size_t n);

static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t rdle(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void wr16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void wrle(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

typedef struct { uint8_t* p; size_t n, cap; } Buf;
static int buf_reserve(Buf* b, size_t n) {
    if (b->n + n <= b->cap) return 1;
    size_t c = b->cap ? b->cap : 4096;
    while (c < b->n + n) c *= 2;
    uint8_t* q = realloc(b->p, c);
    if (!q) return 0;
    b->p = q;
    b->cap = c;
    return 1;
}
static int buf_put(Buf* b, const void* s, size_t n) {
    if (!buf_reserve(b, n)) return 0;
    memcpy(b->p + b->n, s, n);
    b->n += n;
    return 1;
}
static int buf_zero(Buf* b, size_t n) {
    if (!buf_reserve(b, n)) return 0;
    memset(b->p + b->n, 0, n);
    b->n += n;
    return 1;
}
static int buf_align(Buf* b, size_t a) { return buf_zero(b, (a - b->n % a) % a); }

/* ---- the LZ ---- */
static uint8_t* lz_decode(const uint8_t* d, size_t n, size_t* out_n) {
    if (n < 0x20 || rd32(d) != 0x80000001u) return NULL;
    size_t size = rd32(d + 4);
    uint8_t* out = malloc(size ? size : 1);
    if (!out) return NULL;
    size_t bit = 0x20 * 8, o = 0, limit = n * 8;
#define BITS(k, v) do { v = 0; for (int i_ = 0; i_ < (k); i_++, bit++) { if (bit >= limit) goto bad; \
        v = (v << 1) | ((d[bit >> 3] >> (7 - (bit & 7))) & 1); } } while (0)
    while (o < size) {
        unsigned flag, a, l;
        BITS(1, flag);
        if (!flag) {
            BITS(8, a);
            out[o++] = (uint8_t)a;
        } else {
            BITS(8, a);
            BITS(8, l);
            if (!a || a > o) goto bad;
            for (unsigned k = 0; k < l && o < size; k++, o++) out[o] = out[o - a];
        }
    }
#undef BITS
    *out_n = size;
    return out;
bad:
    free(out);
    return NULL;
}

static uint8_t* lz_encode(const uint8_t* p, size_t n, size_t* out_n) {
    Buf b = {0};
    uint8_t hdr[0x20] = {0};
    wr32(hdr, 0x80000001u);
    wr32(hdr + 4, (uint32_t)n);
    if (!buf_put(&b, hdr, sizeof hdr)) return NULL;
    uint32_t acc = 0;
    int nb = 0;
#define PUT(v, w) do { for (int k_ = (w) - 1; k_ >= 0; k_--) { acc = (acc << 1) | (((v) >> k_) & 1); \
        if (++nb == 8) { uint8_t c_ = (uint8_t)acc; if (!buf_put(&b, &c_, 1)) goto oom; acc = 0; nb = 0; } } } while (0)
    for (size_t i = 0; i < n;) {
        unsigned best = 0, bd = 0;
        size_t maxd = i < 255 ? i : 255;
        for (size_t dist = 1; dist <= maxd && best < 255; dist++) {
            if (p[i - dist] != p[i]) continue;
            unsigned l = 0;
            while (l < 255 && i + l < n && p[i + l - dist] == p[i + l]) l++;
            if (l > best) { best = l; bd = (unsigned)dist; }
        }
        if (best >= 3) {
            PUT(1u, 1); PUT(bd, 8); PUT(best, 8);
            i += best;
        } else {
            PUT(0u, 1); PUT((unsigned)p[i], 8);
            i++;
        }
    }
    if (nb) { uint8_t c = (uint8_t)(acc << (8 - nb)); if (!buf_put(&b, &c, 1)) goto oom; }
#undef PUT
    *out_n = b.n;
    return b.p;
oom:
    free(b.p);
    return NULL;
}

/* ---- the model ---- */
typedef struct {
    const uint8_t* d;
    size_t n;
    uint32_t start, base, ngob, obj;
    uint32_t nvl, vlp, nprim, primp, nnode, nodep, nsub, subp;
} Gno;

static int gno_open(Gno* g, const uint8_t* d, size_t n) {
    memset(g, 0, sizeof *g);
    g->d = d;
    g->n = n;
    g->start = rd32(d + 0x10);
    if (g->start + 0x40 > n || memcmp(d + g->start, "NGIF", 4)) return 0;
    g->base = g->start + rd32(d + g->start + 0xC);
    for (uint32_t o = g->start + 0x20; o + 8 <= n;) {
        if (!memcmp(d + o, "NGOB", 4)) { g->ngob = o; break; }
        if (!memcmp(d + o, "NEND", 4)) break;
        o += 8 + rdle(d + o + 4);
    }
    if (!g->ngob) return 0;
    g->obj = g->base + rd32(d + g->ngob + 8);
    if (g->obj + 64 > n) return 0;
    const uint8_t* o = d + g->obj + 16;
    g->nvl = rd32(o + 8); g->vlp = rd32(o + 12);
    g->nprim = rd32(o + 16); g->primp = rd32(o + 20);
    g->nnode = rd32(o + 24); g->nodep = rd32(o + 32);
    g->nsub = rd32(o + 40); g->subp = rd32(o + 44);
    return g->nvl && g->nprim && g->nnode > 2 && g->nsub;
}
static uint32_t gno_vlist(const Gno* g, int i) { return g->base + rd32(g->d + g->base + g->vlp + i * 8 + 4); }
static uint32_t gno_prim(const Gno* g, int i) { return g->base + rd32(g->d + g->base + g->primp + i * 8 + 4); }
static uint32_t gno_mesh0(const Gno* g) { return g->base + rd32(g->d + g->base + g->subp + 8); }
static uint32_t gno_node(const Gno* g, int i) { return g->base + g->nodep + i * 0x80; }
/* vertex list slots: 0 positions, 1 normals, 3 texture coordinates (type, count, pointer) */
static uint32_t vl_slot(const Gno* g, int vl, int k) { return gno_vlist(g, vl) + 8 * k; }

/* the board: mesh 0 on bone 2 with material 1, vertex list 0 and display list 0 */
static int board_ok(const Gno* g) {
    uint32_t m = gno_mesh0(g);
    if (m + 0x24 > g->n) return 0;
    return rd32(g->d + m + 16) == 2 && rd32(g->d + m + 24) == 1 && rd32(g->d + m + 28) == 0 && rd32(g->d + m + 32) == 0;
}

static int transplant(const uint8_t* pp, size_t pn, const uint8_t* ps, size_t sn, Buf* res) {
    Gno P, S;
    if (!gno_open(&P, pp, pn) || !gno_open(&S, ps, sn) || !board_ok(&P) || !board_ok(&S)) return 0;
    uint32_t spos = S.base + rd32(ps + vl_slot(&S, 0, 0) + 4), scnt = rd16(ps + vl_slot(&S, 0, 0) + 2);
    uint32_t snrm = S.base + rd32(ps + vl_slot(&S, 0, 1) + 4), sncnt = rd16(ps + vl_slot(&S, 0, 1) + 2);
    uint32_t suv = S.base + rd32(ps + vl_slot(&S, 0, 3) + 4), sucnt = rd16(ps + vl_slot(&S, 0, 3) + 2);
    int* mp = malloc(sizeof(int) * (scnt + sncnt + sucnt + 3));
    if (!mp) return 0;
    int* mn = mp + scnt + 1;
    int* mu = mn + sncnt + 1;
    for (uint32_t i = 0; i < scnt + sncnt + sucnt + 3; i++) mp[i] = -1;
    Buf pos = {0}, nrm = {0}, uv = {0}, dl = {0};
    int npos = 0, nnrm = 0, nuv = 0, ok = 0;
    /* the recipient's display list header (CP / XF loads before the first draw) */
    uint32_t pa = gno_prim(&P, 0), pdata = P.base + rd32(pp + pa + 4), psize = rd32(pp + pa + 8);
    uint32_t h = 0;
    while (h < psize && pp[pdata + h] != 0x99) h++;
    if (h >= psize || !buf_put(&dl, pp + pdata, h)) goto out;
    /* the donor's strips, re-indexed */
    uint32_t sa = gno_prim(&S, 0), sdata = S.base + rd32(ps + sa + 4), ssize = rd32(ps + sa + 8);
    for (uint32_t o = sdata; o < sdata + ssize;) {
        uint8_t c = ps[o];
        if (c == 0x08) { o += 6; continue; }
        if (c == 0x10) { o += 5 + 4 * (rd16(ps + o + 1) + 1u); continue; }
        if (c == 0) { o++; continue; }
        if (c != 0x99) goto out;
        uint16_t cnt = rd16(ps + o + 1);
        uint8_t sh[3] = {0x99, ps[o + 1], ps[o + 2]};
        if (!buf_put(&dl, sh, 3)) goto out;
        o += 3;
        for (uint16_t k = 0; k < cnt; k++, o += 6) {
            uint16_t vi = rd16(ps + o), ni = rd16(ps + o + 2), ti = rd16(ps + o + 4);
            if (vi >= scnt || ni >= sncnt || ti >= sucnt) goto out;
            if (mp[vi] < 0) { mp[vi] = npos++; if (!buf_put(&pos, ps + spos + 12u * vi, 12)) goto out; }
            if (mn[ni] < 0) { mn[ni] = nnrm++; if (!buf_put(&nrm, ps + snrm + 3u * ni, 3)) goto out; }
            if (mu[ti] < 0) { mu[ti] = nuv++; if (!buf_put(&uv, ps + suv + 4u * ti, 4)) goto out; }
            uint8_t t[6];
            wr16(t, (uint16_t)mp[vi]); wr16(t + 2, (uint16_t)mn[ni]); wr16(t + 4, (uint16_t)mu[ti]);
            if (!buf_put(&dl, t, 6)) goto out;
        }
    }
    if (!buf_align(&dl, 32) || !buf_align(&pos, 32) || !buf_align(&nrm, 32) || !buf_align(&uv, 32)) goto out;
    /* the new data goes where NOF0 starts (the end of the NGOB chunk) */
    uint32_t ngob_len = rdle(pp + P.ngob + 4), ins = P.ngob + 8 + ngob_len;
    uint32_t pad = (32 - ins % 32) % 32;
    uint32_t a_pos = ins + pad, a_nrm = a_pos + (uint32_t)pos.n, a_uv = a_nrm + (uint32_t)nrm.n, a_dl = a_uv + (uint32_t)uv.n;
    uint32_t grow = pad + (uint32_t)(pos.n + nrm.n + uv.n + dl.n);
    res->n = 0;
    if (!buf_put(res, pp, ins) || !buf_zero(res, pad) || !buf_put(res, pos.p, pos.n) || !buf_put(res, nrm.p, nrm.n) ||
        !buf_put(res, uv.p, uv.n) || !buf_put(res, dl.p, dl.n) || !buf_put(res, pp + ins, pn - ins))
        goto out;
    uint8_t* o = res->p;
    uint32_t s0 = vl_slot(&P, 0, 0), s1 = vl_slot(&P, 0, 1), s3 = vl_slot(&P, 0, 3);  /* all before ins */
    wr16(o + s0 + 2, (uint16_t)npos); wr32(o + s0 + 4, a_pos - P.base);
    wr16(o + s1 + 2, (uint16_t)nnrm); wr32(o + s1 + 4, a_nrm - P.base);
    wr16(o + s3 + 2, (uint16_t)nuv); wr32(o + s3 + 4, a_uv - P.base);
    wr32(o + pa + 4, a_dl - P.base);
    wr32(o + pa + 8, (uint32_t)dl.n);
    memcpy(o + gno_mesh0(&P), ps + gno_mesh0(&S), 16);                   /* the board mesh's bounding sphere */
    memcpy(o + gno_node(&P, 2) + 112, ps + gno_node(&S, 2) + 112, 16);  /* bone 2's */
    wrle(o + P.ngob + 4, ngob_len + grow);
    wr32(o + P.start + 0x10, rd32(o + P.start + 0x10) + grow);  /* NGIF: data size, NOF0 offset */
    wr32(o + P.start + 0x14, rd32(o + P.start + 0x14) + grow);
    for (int i = 0; i < 3; i++) {
        uint32_t v = rd32(o + 0x10 + 4 * i);
        if (v && v >= ins) wr32(o + 0x10 + 4 * i, v + grow);
    }
    ok = 1;
out:
    free(mp);
    free(pos.p); free(nrm.p); free(uv.p); free(dl.p);
    return ok;
}

/* texture 0 of the pack's texture set (archive part 1) becomes the donor's; the names stay */
static int swap_texture0(const uint8_t* pk, size_t pn, const uint8_t* dn, size_t dnn, Buf* res) {
    uint32_t pb = rd32(pk + 0x14), pe = rd32(pk + 0x18) ? rd32(pk + 0x18) : (uint32_t)pn;
    uint32_t db = rd32(dn + 0x14);
    if (pb + 8 > pn || db + 12 > dnn) return 0;
    uint16_t cnt = rd16(pk + pb), dcnt = rd16(dn + db);
    if (!cnt || cnt > 32 || dcnt < 2) return 0;
    uint32_t offs[33];
    for (int i = 0; i < cnt; i++) offs[i] = rd32(pk + pb + 4 + 4 * i);
    offs[cnt] = pe - pb;
    uint32_t d0 = rd32(dn + db + 4), d1 = rd32(dn + db + 8);
    if (db + d1 > dnn || d1 <= d0 || memcmp(dn + db + d0, "GCIX", 4) || memcmp(pk + pb + offs[0], "GCIX", 4)) return 0;
    res->n = 0;
    if (!buf_put(res, pk, pb + offs[0])) return 0;  /* everything before texture 0: names and offsets kept */
    uint32_t newoff[32];
    for (int i = 0; i < cnt; i++) {
        newoff[i] = (uint32_t)(res->n - pb);
        const uint8_t* src = i ? pk + pb + offs[i] : dn + db + d0;
        uint32_t len = i ? offs[i + 1] - offs[i] : d1 - d0;
        if (!buf_put(res, src, len) || !buf_align(res, 32)) return 0;
    }
    uint32_t grow = (uint32_t)(res->n - pe);
    if (!buf_put(res, pk + pe, pn - pe)) return 0;
    for (int i = 0; i < cnt; i++) wr32(res->p + pb + 4 + 4 * i, newoff[i]);
    if (rd32(res->p + 0x18)) wr32(res->p + 0x18, rd32(res->p + 0x18) + grow);
    return 1;
}

static uint8_t* read_packed(const char* name, size_t* n) {
    uint32_t off, size;
    if (!disc_find(name, &off, &size) || !size) return NULL;
    uint8_t* c = malloc(size);
    if (!c) return NULL;
    disc_read(off, c, size);
    uint8_t* d = lz_decode(c, size, n);
    free(c);
    return d;
}

/* the Blue Star II copy of `pack` (compressed, as on the disc), or NULL */
uint8_t* board_swap_build(const char* pack, const char* donor, size_t* out_n) {
    size_t pn = 0, dn = 0;
    uint8_t* p = read_packed(pack, &pn);
    uint8_t* d = read_packed(donor, &dn);
    uint8_t* out = NULL;
    Buf a = {0}, b = {0};
    if (p && d && transplant(p, pn, d, dn, &a) && swap_texture0(a.p, a.n, d, dn, &b)) {
        out = lz_encode(b.p, b.n, out_n);
        /* check: it unpacks to the same bytes and still reads as a model with the board in place */
        size_t rn = 0;
        uint8_t* back = out ? lz_decode(out, *out_n, &rn) : NULL;
        Gno g;
        if (!back || rn != b.n || memcmp(back, b.p, rn) || !gno_open(&g, back, rn) || !board_ok(&g)) {
            free(out);
            out = NULL;
        }
        free(back);
    }
    rt_log("[board] %s with %s's board: %s", pack, donor, out ? "built" : "could not be built (left as it is)");
    free(p); free(d); free(a.p); free(b.p);
    return out;
}

/* ---- the trails: gear 18's trail block from gear 7 while the option is on ---- */
#define TRAIL_FROM 0xC0u
#define TRAIL_TO   0x1D0u
#define GEAR_SIZE  0x1D0u
void board_swap_frame(void) {
    static int applied = -1;
    static uint8_t saved[TRAIL_TO - TRAIL_FROM];
    int want = g_settings.ss_board == 1;
    if (want == applied) return;
    uint32_t ce = GAME_GEAR_TABLE + GAME_GEAR_CHAOS_EMERALD * GEAR_SIZE, bs2 = GAME_GEAR_TABLE + 7 * GEAR_SIZE;
    if (ld8(ce + 5) != GAME_GEAR_CHAOS_EMERALD || ld8(bs2 + 5) != 7) return;  /* the table's own ids (+4: u16) */
    if (applied < 0)
        for (uint32_t i = 0; i < sizeof saved; i++) saved[i] = ld8(ce + TRAIL_FROM + i);
    for (uint32_t i = 0; i < sizeof saved; i++) st8(ce + TRAIL_FROM + i, want ? ld8(bs2 + TRAIL_FROM + i) : saved[i]);
    applied = want;
    rt_log("[board] Chaos Emerald trails: %s", want ? "Blue Star II's (two)" : "the game's own");
}

int board_swap_wanted(void) { return g_settings.ss_board == 1; }
