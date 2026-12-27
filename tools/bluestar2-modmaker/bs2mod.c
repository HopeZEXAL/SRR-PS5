/* Super Sonic on Blue Star II: a mod maker for sonic-riders-recomp (the official PC, PS5, Switch... versions).
 *
 * The Chaos Emerald gear's rider (Super Sonic) rides the Blue Star. This makes a mod that gives him Blue Star II,
 * with its two trails, from the player's own Sonic Riders (USA) disc. Nothing of the game is in this program or
 * in what it shares: it reads the disc image and writes the mod folder on the player's PC.
 *
 *   SuperSonic-BlueStarII-ModMaker DISC [OUTPUT_FOLDER]
 *
 * DISC: the disc image (a plain .iso of GXEE8P revision 0) or a folder of its files (Dolphin: right-click the
 * game, Properties, Filesystem, Extract Entire Disc). OUTPUT_FOLDER (default: beside the program): the mod
 * folder "Super Sonic Blue Star II" goes in it; copy that into the game's mods folder.
 *
 * The mod (sonic-riders-recomp's docs/MODDING.md): files/PP18 and files/PP18M, the Chaos Emerald rider's packs
 * with Blue Star II's board (model, bounding spheres and texture, from Sonic's Blue Star II packs PS07 / PS07M),
 * and [memory] writes giving the Chaos Emerald gear (18) Blue Star II's (7) trail block (gear table records of
 * 0x1D0 bytes at 805E5F40, the GameCube address of _Main.rel's data; +0xC0..+0x1D0: the trail count and their
 * emitters), read from the disc's _Main.rel. The pack work is SRR-PS5's board_swap.c (HopeZEXAL/SRR-PS5,
 * MPL-2.0); the pack and model formats are described there.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir_(p) _mkdir(p)
#define SEP "\\"
#else
#define mkdir_(p) mkdir(p, 0755)
#define SEP "/"
#endif

#define VERSION "1.0"
#define MOD_DIR "Super Sonic Blue Star II"
#define GEAR_TABLE_REL 0x1EA240u  /* the gear table in _Main.rel (the file) */
#define GEAR_TABLE_GC 0x805E5F40u /* and on a GameCube, where [memory] addresses point */
#define GEAR_SIZE 0x1D0u
#define TRAIL_FROM 0xC0u
#define TRAIL_TO 0x1D0u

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


/* ---- the disc: an ISO (its file system table) or a folder of extracted files ---- */
static FILE* g_iso;
static uint8_t* g_fst;
static uint32_t g_fst_n;
static char g_dir[1024];

static int name_eq(const char* a, const char* b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}

static uint8_t* read_whole(const char* path, size_t* n) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* d = size > 0 ? malloc((size_t)size) : NULL;
    if (d && fread(d, 1, (size_t)size, f) != (size_t)size) { free(d); d = NULL; }
    fclose(f);
    *n = d ? (size_t)size : 0;
    return d;
}

static int open_disc(const char* path) {
    struct stat st;
    if (stat(path, &st) != 0) { fprintf(stderr, "Can't open %s.\n", path); return 0; }
    if (st.st_mode & S_IFDIR) {
        /* Dolphin's "Extract Entire Disc" puts the files in files/ and _Main.rel there too; also take a plain folder */
        char probe[1100];
        snprintf(probe, sizeof probe, "%s" SEP "files" SEP "PP18", path);
        FILE* f = fopen(probe, "rb");
        if (f) { fclose(f); snprintf(g_dir, sizeof g_dir, "%s" SEP "files", path); }
        else snprintf(g_dir, sizeof g_dir, "%s", path);
        return 1;
    }
    g_iso = fopen(path, "rb");
    uint8_t h[0x440];
    if (!g_iso || fread(h, 1, sizeof h, g_iso) != sizeof h) { fprintf(stderr, "Can't read %s.\n", path); return 0; }
    if (!memcmp(h, "RVZ\1", 4) || !memcmp(h, "WIA\1", 4) || !memcmp(h, "CISO", 4) || rdle(h) == 0xB10BC001u) {
        fprintf(stderr, "This is a compressed image (RVZ, WIA, GCZ or CISO). Convert it to a plain .iso in Dolphin first:\n"
                        "right-click the game, Convert File..., format ISO.\n");
        return 0;
    }
    if (memcmp(h, "GXEE8P", 6)) {
        fprintf(stderr, "This is not Sonic Riders (USA): its ID is %.6s, GXEE8P is needed.\n", (const char*)h);
        return 0;
    }
    if (h[7] != 0) { fprintf(stderr, "This is revision %d of the disc; revision 0 is needed.\n", h[7]); return 0; }
    uint32_t fo = rd32(h + 0x424), fs = rd32(h + 0x428);
    g_fst = malloc(fs);
    if (!g_fst || fseek(g_iso, (long)fo, SEEK_SET) || fread(g_fst, 1, fs, g_iso) != fs) {
        fprintf(stderr, "Can't read the disc's file table.\n");
        return 0;
    }
    g_fst_n = fs;
    return 1;
}

/* a file of the disc by its name (any folder, any case) */
static uint8_t* disc_file(const char* name, size_t* n) {
    *n = 0;
    if (!g_iso) {
        char path[1200];
        snprintf(path, sizeof path, "%s" SEP "%s", g_dir, name);
        return read_whole(path, n);
    }
    uint32_t count = rd32(g_fst + 8), names = count * 12;
    if (names >= g_fst_n) return NULL;
    for (uint32_t i = 1; i < count; i++) {
        const uint8_t* e = g_fst + i * 12;
        if (e[0] != 0) continue;  /* a folder */
        uint32_t no = rd32(e) & 0xFFFFFF;
        if (names + no >= g_fst_n || !name_eq((const char*)g_fst + names + no, name)) continue;
        uint32_t off = rd32(e + 4), size = rd32(e + 8);
        uint8_t* d = malloc(size ? size : 1);
        if (!d || fseek(g_iso, (long)off, SEEK_SET) || fread(d, 1, size, g_iso) != size) { free(d); return NULL; }
        *n = size;
        return d;
    }
    return NULL;
}

static uint8_t* read_packed(const char* name, size_t* n) {
    size_t cn;
    uint8_t* c = disc_file(name, &cn);
    if (!c) { fprintf(stderr, "The disc has no %s.\n", name); return NULL; }
    uint8_t* d = lz_decode(c, cn, n);
    free(c);
    if (!d) fprintf(stderr, "%s could not be unpacked.\n", name);
    return d;
}

/* the Blue Star II copy of `pack` (compressed, as on the disc), or NULL */
static uint8_t* build(const char* pack, const char* donor, size_t* out_n) {
    size_t pn = 0, dn = 0;
    uint8_t* p = read_packed(pack, &pn);
    uint8_t* d = read_packed(donor, &dn);
    uint8_t* out = NULL;
    Buf a = {0}, b = {0};
    if (p && d && transplant(p, pn, d, dn, &a) && swap_texture0(a.p, a.n, d, dn, &b)) {
        out = lz_encode(b.p, b.n, out_n);
        size_t rn = 0;
        uint8_t* back = out ? lz_decode(out, *out_n, &rn) : NULL;
        Gno g;
        if (!back || rn != b.n || memcmp(back, b.p, rn) || !gno_open(&g, back, rn) || !board_ok(&g)) {
            free(out);
            out = NULL;
        }
        free(back);
    }
    if (p && d && !out) fprintf(stderr, "%s with %s's board could not be made.\n", pack, donor);
    free(p); free(d); free(a.p); free(b.p);
    return out;
}

static int write_file(const char* path, const void* d, size_t n) {
    FILE* f = fopen(path, "wb");
    if (!f || fwrite(d, 1, n, f) != n) { if (f) fclose(f); fprintf(stderr, "Can't write %s.\n", path); return 0; }
    return fclose(f) == 0;
}

int main(int argc, char** argv) {
    printf("Super Sonic on Blue Star II - mod maker " VERSION "\n\n");
    if (argc < 2) {
        printf("Drag your Sonic Riders (USA) disc image (.iso) onto this program,\n"
               "or run: SuperSonic-BlueStarII-ModMaker <disc.iso> [output folder]\n");
#ifdef _WIN32
        printf("\nPress Enter to close.");
        getchar();
#endif
        return 1;
    }
    char outdir[1100];
    if (argc > 2) snprintf(outdir, sizeof outdir, "%s", argv[2]);
    else {
        /* beside the program */
        snprintf(outdir, sizeof outdir, "%s", argv[0]);
        char* s = strrchr(outdir, '\\');
        char* t = strrchr(outdir, '/');
        if (t > s) s = t;
        if (s) *s = 0; else strcpy(outdir, ".");
    }
    int ok = 0;
    uint8_t *pp = NULL, *ppm = NULL, *rel = NULL;
    size_t ppn = 0, ppmn = 0, reln = 0;
    if (!open_disc(argv[1])) goto done;

    /* the trails: gear 7's block, from the disc's _Main.rel, checked by the records' own ids */
    rel = disc_file("_Main.rel", &reln);
    uint32_t ce = GEAR_TABLE_REL + 18 * GEAR_SIZE, bs2 = GEAR_TABLE_REL + 7 * GEAR_SIZE;
    if (!rel || reln < ce + GEAR_SIZE || rel[ce + 5] != 18 || rel[bs2 + 5] != 7) {
        fprintf(stderr, "The disc's _Main.rel is not the one this was made for (Sonic Riders USA, revision 0).\n");
        goto done;
    }
    printf("Building the rider's packs with Blue Star II's board...\n");
    pp = build("PP18", "PS07", &ppn);
    ppm = build("PP18M", "PS07M", &ppmn);
    if (!pp || !ppm) goto done;

    char mod[1200], files[1300], path[1400];
    snprintf(mod, sizeof mod, "%s" SEP MOD_DIR, outdir);
    snprintf(files, sizeof files, "%s" SEP "files", mod);
    mkdir_(mod);
    mkdir_(files);
    snprintf(path, sizeof path, "%s" SEP "PP18", files);
    if (!write_file(path, pp, ppn)) goto done;
    snprintf(path, sizeof path, "%s" SEP "PP18M", files);
    if (!write_file(path, ppm, ppmn)) goto done;

    snprintf(path, sizeof path, "%s" SEP "mod.ini", mod);
    FILE* f = fopen(path, "w");
    if (!f) { fprintf(stderr, "Can't write %s.\n", path); goto done; }
    fprintf(f, "[mod]\nname = Super Sonic on Blue Star II\nauthor = HopeZEXAL\nversion = " VERSION "\n"
               "description = The Chaos Emerald gear's rider rides Blue Star II, with its two trails. Looks only: the "
               "gear's stats are unchanged. Made from your own disc.\ngame = GXEE8P\ntype = gear\n\n"
               "; the Chaos Emerald gear (18) gets Blue Star II's (7) trails: its trail block, +0xC0..+0x1D0 of its\n"
               "; gear table record, from your disc's _Main.rel\n[memory]\n");
    int words = 0;
    for (uint32_t o = TRAIL_FROM; o < TRAIL_TO; o += 4)
        if (rd32(rel + bs2 + o) != rd32(rel + ce + o)) {
            fprintf(f, "%08X = %08X\n", GEAR_TABLE_GC + 18 * GEAR_SIZE + o, rd32(rel + bs2 + o));
            words++;
        }
    ok = fclose(f) == 0;
    if (ok) {
        printf("\nDone: %s\n  files/PP18, files/PP18M (the rider's board) and %d trail values in mod.ini.\n\n"
               "Copy the \"" MOD_DIR "\" folder into the game's mods folder:\n"
               "  PC: the mods folder beside the game\n"
               "  PS5: /data/homebrew/PPSA99280/mods\n"
               "It is on the next time the game starts (the Mods page turns it off). Pick the Chaos Emerald gear for\n"
               "Sonic to see it. The mod is made from your disc: don't share it.\n", mod, words);
    }
done:
    free(pp); free(ppm); free(rel);
#ifdef _WIN32
    printf("\nPress Enter to close.");
    getchar();
#endif
    return ok ? 0 : 1;
}
