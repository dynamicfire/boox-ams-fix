/*
 * amspatch - patch Boox's ActivityManagerService.addPackageDependency() NPE
 * in the device's own services.jar.
 *
 * Boox firmware 4.1+ inserts this after the AOSP null check on the caller's
 * ProcessRecord (v1):
 *
 *     if-eqz v1, BOOX            ; proc == null -> Boox code
 *     ... AOSP body ...
 *     goto BOOX
 *   BOOX:
 *     new-instance v4, Landroid/onyx/webview/action/UpdateWebViewUsedPkgsAction;
 *     iget-object v0, v1, ProcessRecord.info   ; NPE when proc == null
 *     ...
 *     return-void
 *
 * The fix retargets that one if-eqz to the return-void that ends the Boox
 * block, so a null ProcessRecord returns early as in AOSP. The site is found
 * by structure (class, method, branch target), not by file offset, so the
 * same binary works across devices and firmware builds.
 *
 * After patching it recomputes the dex SHA-1 signature, the dex Adler-32
 * checksum and the zip CRC-32 (local header and central directory). The jar
 * is modified in place: no entry moves, alignment is preserved.
 *
 * Usage:
 *   amspatch <in.jar> <out.jar>   patch, write out.jar
 *   amspatch -c <in.jar>          check only
 * Exit codes:
 *   0 patch site found (and written unless -c)
 *   2 already patched
 *   3 Boox code not present: this firmware does not need the fix
 *   1 any other error (unsupported layout, I/O, ambiguous match)
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TARGET_CLASS  "Lcom/android/server/am/ActivityManagerService;"
#define TARGET_METHOD "addPackageDependency"
#define BOOX_PREFIX   "Landroid/onyx/"

static void die(const char *msg) { fprintf(stderr, "error: %s\n", msg); exit(1); }

/* ---------- little-endian helpers ---------- */
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* ---------- checksums ---------- */
static uint32_t crc32_buf(const uint8_t *p, size_t n) {
    static uint32_t t[256]; static int init;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        init = 1;
    }
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = t[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static uint32_t adler32_buf(const uint8_t *p, size_t n) {
    uint32_t a = 1, b = 0;
    while (n) {
        size_t k = n < 5552 ? n : 5552;
        n -= k;
        while (k--) { a += *p++; b += a; }
        a %= 65521; b %= 65521;
    }
    return b << 16 | a;
}

typedef struct { uint32_t h[5]; uint64_t len; uint8_t buf[64]; size_t n; } sha1_ctx;
#define ROL(x, c) (((x) << (c)) | ((x) >> (32 - (c))))
static void sha1_block(sha1_ctx *s, const uint8_t *p) {
    uint32_t w[80], a, b, c, d, e, f, k, t;
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 | (uint32_t)p[4*i+2] << 8 | p[4*i+3];
    for (int i = 16; i < 80; i++) w[i] = ROL(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4];
    for (int i = 0; i < 80; i++) {
        if (i < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else             { f = b ^ c ^ d;                   k = 0xCA62C1D6; }
        t = ROL(a, 5) + f + e + k + w[i];
        e = d; d = c; c = ROL(b, 30); b = a; a = t;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e;
}
static void sha1_buf(const uint8_t *p, size_t n, uint8_t out[20]) {
    sha1_ctx s = {{0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0}, 0, {0}, 0};
    s.len = (uint64_t)n * 8;
    while (n >= 64) { sha1_block(&s, p); p += 64; n -= 64; }
    uint8_t last[128] = {0};
    memcpy(last, p, n);
    last[n] = 0x80;
    size_t tot = n + 1 + 8 <= 64 ? 64 : 128;
    for (int i = 0; i < 8; i++) last[tot - 1 - i] = (uint8_t)(s.len >> (8 * i));
    sha1_block(&s, last);
    if (tot == 128) sha1_block(&s, last + 64);
    for (int i = 0; i < 5; i++) { out[4*i] = (uint8_t)(s.h[i] >> 24); out[4*i+1] = (uint8_t)(s.h[i] >> 16); out[4*i+2] = (uint8_t)(s.h[i] >> 8); out[4*i+3] = (uint8_t)s.h[i]; }
}

/* ---------- dex ---------- */
typedef struct { const uint8_t *d; uint32_t size; } dex_t;

static void need(const dex_t *x, uint64_t off, uint64_t len) {
    if (off + len > x->size) die("dex structure out of bounds");
}

static uint32_t uleb(const dex_t *x, uint32_t *off) {
    uint32_t r = 0; int s = 0;
    for (int i = 0; i < 5; i++) {
        need(x, *off, 1);
        uint8_t b = x->d[(*off)++];
        r |= (uint32_t)(b & 0x7F) << s; s += 7;
        if (!(b & 0x80)) return r;
    }
    die("bad uleb128");
    return 0;
}

/* MUTF-8 string data for string_id idx (NUL-terminated in the file) */
static const char *dex_string(const dex_t *x, uint32_t idx) {
    uint32_t n = rd32(x->d + 56), off = rd32(x->d + 60);
    if (idx >= n) die("string index out of range");
    need(x, off + 4ull * idx, 4);
    uint32_t p = rd32(x->d + off + 4 * idx);
    uleb(x, &p);                          /* utf16 length */
    need(x, p, 1);
    const uint8_t *s = x->d + p;
    if (!memchr(s, 0, x->size - p)) die("unterminated string");
    return (const char *)s;
}

static const char *dex_type(const dex_t *x, uint32_t idx) {
    uint32_t n = rd32(x->d + 64), off = rd32(x->d + 68);
    if (idx >= n) die("type index out of range");
    need(x, off + 4ull * idx, 4);
    return dex_string(x, rd32(x->d + off + 4 * idx));
}

/* width in 16-bit code units of the instruction at insns[pc], 0 if unknown */
static uint32_t insn_width(const uint8_t *insns, uint32_t pc, uint32_t count) {
    uint16_t u = rd16(insns + 2 * pc);
    uint8_t op = (uint8_t)u;
    if (op == 0x00 && u != 0) {                     /* payload pseudo-instructions */
        if (pc + 4 > count) return 0;
        if (u == 0x0100) return rd16(insns + 2 * (pc + 1)) * 2 + 4;
        if (u == 0x0200) return rd16(insns + 2 * (pc + 1)) * 4 + 2;
        if (u == 0x0300) {
            uint32_t w = rd16(insns + 2 * (pc + 1)), n = rd32(insns + 2 * (pc + 2));
            return (uint32_t)(((uint64_t)w * n + 1) / 2 + 4);
        }
        return 0;
    }
    if (op <= 0x01) return 1;
    if (op == 0x02 || op == 0x05 || op == 0x08) return 2;
    if (op == 0x03 || op == 0x06 || op == 0x09) return 3;
    if (op <= 0x12) return 1;
    if (op == 0x13 || op == 0x15 || op == 0x16 || op == 0x19 || op == 0x1a || op == 0x1c) return 2;
    if (op == 0x14 || op == 0x17 || op == 0x1b) return 3;
    if (op == 0x18) return 5;
    if (op <= 0x1e) return 1;                       /* monitor-enter/exit */
    if (op <= 0x20) return 2;                       /* check-cast, instance-of */
    if (op == 0x21) return 1;
    if (op <= 0x23) return 2;                       /* new-instance, new-array */
    if (op <= 0x26) return 3;
    if (op <= 0x28) return 1;                       /* throw, goto */
    if (op == 0x29) return 2;
    if (op <= 0x2c) return 3;
    if (op <= 0x3d) return 2;                       /* cmp*, if-* */
    if (op <= 0x43) return 1;                       /* unused */
    if (op <= 0x6d) return 2;                       /* aget..sput */
    if (op <= 0x72) return 3;                       /* invoke-* */
    if (op == 0x73) return 1;
    if (op <= 0x78) return 3;                       /* invoke-* /range */
    if (op <= 0x7a) return 1;
    if (op <= 0x8f) return 1;                       /* unops */
    if (op <= 0xaf) return 2;                       /* binops */
    if (op <= 0xcf) return 1;                       /* binop/2addr */
    if (op <= 0xe2) return 2;                       /* lit16, lit8 */
    if (op <= 0xf9) return 1;                       /* unused */
    if (op <= 0xfb) return 4;                       /* invoke-polymorphic */
    if (op <= 0xfd) return 3;                       /* invoke-custom */
    return 2;                                       /* const-method-handle/type */
}

typedef struct {
    int found;              /* unpatched sites */
    int patched;            /* already patched sites */
    int boox;               /* Boox new-instance seen in target method */
    uint32_t site_off;      /* dex offset of the if-eqz to patch */
    int16_t old_rel, new_rel;
} result_t;

static int is_boox_new_instance(const dex_t *x, const uint8_t *insns, uint32_t pc) {
    if ((rd16(insns + 2 * pc) & 0xFF) != 0x22) return 0;
    return strncmp(dex_type(x, rd16(insns + 2 * (pc + 1))), BOOX_PREFIX, strlen(BOOX_PREFIX)) == 0;
}

static void scan_code(const dex_t *x, uint32_t code_off, result_t *r) {
    need(x, code_off, 16);
    uint32_t count = rd32(x->d + code_off + 12);
    need(x, code_off + 16, 2ull * count);
    const uint8_t *insns = x->d + code_off + 16;
    uint8_t *start = calloc(count + 1, 1);
    if (!start) die("out of memory");
    for (uint32_t pc = 0; pc < count;) {
        uint32_t w = insn_width(insns, pc, count);
        if (!w || pc + w > count) die("cannot decode target method");
        start[pc] = 1;
        pc += w;
    }
    for (uint32_t pc = 0; pc < count; pc++) {
        if (start[pc] && is_boox_new_instance(x, insns, pc)) r->boox = 1;
    }
    for (uint32_t pc = 0; pc < count; pc++) {
        if (!start[pc] || (rd16(insns + 2 * pc) & 0xFF) != 0x38) continue;    /* if-eqz */
        int16_t rel = (int16_t)rd16(insns + 2 * (pc + 1));
        int64_t t = (int64_t)pc + rel;
        if (t < 0 || t >= count || !start[t]) continue;
        if (is_boox_new_instance(x, insns, (uint32_t)t)) {
            /* end of the Boox block: first return-void at or after t */
            uint32_t ret = (uint32_t)t;
            while (ret < count && !(start[ret] && rd16(insns + 2 * ret) == 0x000e)) ret++;
            if (ret >= count || ret - (uint32_t)t > 32) die("Boox block has no nearby return-void");
            int64_t nrel = (int64_t)ret - pc;
            if (nrel <= 0 || nrel > 0x7FFF) die("branch offset out of range");
            r->found++;
            r->site_off = (uint32_t)(code_off + 16 + 2 * pc);
            r->old_rel = rel;
            r->new_rel = (int16_t)nrel;
        } else if (rd16(insns + 2 * t) == 0x000e) {
            /* already patched: target is the return-void that ends a Boox block before it */
            for (uint32_t n = pc + 2; n < (uint32_t)t; n++) {
                if (!start[n] || !is_boox_new_instance(x, insns, n)) continue;
                uint32_t ret = n;
                while (ret < count && !(start[ret] && rd16(insns + 2 * ret) == 0x000e)) ret++;
                if (ret == (uint32_t)t) { r->patched++; break; }
            }
        }
    }
    free(start);
}

static void scan_dex(const dex_t *x, result_t *r) {
    if (x->size < 0x70 || memcmp(x->d, "dex\n", 4)) die("not a dex file");
    if (rd32(x->d + 40) != 0x12345678) die("unexpected dex endianness");
    uint32_t ncls = rd32(x->d + 96), cls_off = rd32(x->d + 100);
    uint32_t nmeth = rd32(x->d + 88), meth_off = rd32(x->d + 92);
    need(x, cls_off, 32ull * ncls);
    for (uint32_t i = 0; i < ncls; i++) {
        const uint8_t *c = x->d + cls_off + 32 * i;
        if (strcmp(dex_type(x, rd32(c)), TARGET_CLASS)) continue;
        uint32_t p = rd32(c + 24);
        if (!p) continue;
        uint32_t sf = uleb(x, &p), inf = uleb(x, &p), dm = uleb(x, &p), vm = uleb(x, &p);
        for (uint32_t k = 0; k < sf + inf; k++) { uleb(x, &p); uleb(x, &p); }
        for (int pass = 0; pass < 2; pass++) {
            uint32_t idx = 0, n = pass ? vm : dm;
            for (uint32_t k = 0; k < n; k++) {
                idx += uleb(x, &p);
                uleb(x, &p);                            /* access flags */
                uint32_t code = uleb(x, &p);
                if (idx >= nmeth) die("method index out of range");
                need(x, meth_off + 8ull * idx, 8);
                const char *name = dex_string(x, rd32(x->d + meth_off + 8 * idx + 4));
                if (code && !strcmp(name, TARGET_METHOD)) scan_code(x, code, r);
            }
        }
    }
}

/* ---------- zip ---------- */
typedef struct {
    char name[64];
    uint32_t lho, data, size, cd;    /* local header, data offset, size, central dir entry */
} entry_t;

static uint8_t *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) die("cannot open input");
    if (fseek(f, 0, SEEK_END)) die("seek failed");
    long n = ftell(f);
    if (n < 22) die("input too small");
    rewind(f);
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) die("read failed");
    fclose(f);
    *len = (size_t)n;
    return b;
}

int main(int argc, char **argv) {
    int check = argc == 3 && !strcmp(argv[1], "-c");
    if (!check && argc != 3) {
        fprintf(stderr, "usage: amspatch <in.jar> <out.jar> | amspatch -c <in.jar>\n");
        return 1;
    }
    const char *in = check ? argv[2] : argv[1];
    size_t len;
    uint8_t *z = read_file(in, &len);

    /* end of central directory */
    size_t eocd = 0;
    for (size_t i = len - 22 + 1; i-- > 0 && len - i <= 22 + 65535;) {
        if (rd32(z + i) == 0x06054b50) { eocd = i; break; }
    }
    if (!eocd) die("zip end record not found");
    uint32_t cd_n = rd16(z + eocd + 10), cd_off = rd32(z + eocd + 16);

    entry_t ents[32]; int ne = 0;
    uint32_t p = cd_off;
    for (uint32_t i = 0; i < cd_n; i++) {
        if (p + 46 > len || rd32(z + p) != 0x02014b50) die("bad central directory");
        uint32_t fl = rd16(z + p + 28), el = rd16(z + p + 30), cl = rd16(z + p + 32);
        if (p + 46 + fl > len) die("bad central directory name");
        char name[64] = {0};
        if (fl < sizeof name) memcpy(name, z + p + 46, fl);
        int is_dex = fl < sizeof name && fl >= 11 && !strncmp(name, "classes", 7) && !strcmp(name + fl - 4, ".dex");
        if (is_dex) {
            if (ne == 32) die("too many dex entries");
            if (rd16(z + p + 10) != 0) die("dex entry is compressed; unsupported");
            entry_t *e = &ents[ne++];
            memcpy(e->name, name, sizeof name);
            e->cd = p;
            e->lho = rd32(z + p + 42);
            e->size = rd32(z + p + 24);
            if ((uint64_t)e->lho + 30 > len || rd32(z + e->lho) != 0x04034b50) die("bad local header");
            if (rd16(z + e->lho + 6) & 8) die("data descriptor not supported");
            e->data = e->lho + 30 + rd16(z + e->lho + 26) + rd16(z + e->lho + 28);
            if ((uint64_t)e->data + e->size > len) die("dex data out of bounds");
        }
        p += 46 + fl + el + cl;
    }
    if (!ne) die("no classes*.dex in jar");

    result_t total = {0};
    entry_t *hit = NULL; result_t hitr = {0};
    for (int i = 0; i < ne; i++) {
        dex_t x = { z + ents[i].data, ents[i].size };
        if (x.size < 0x70) die("dex too small");
        if (rd32(x.d + 32) != x.size) die("dex file_size does not match zip entry");
        if (rd32(x.d + 8) != adler32_buf(x.d + 12, x.size - 12)) die("dex checksum invalid: input is damaged");
        result_t r = {0};
        scan_dex(&x, &r);
        if (r.found) { hit = &ents[i]; hitr = r; }
        total.found += r.found; total.patched += r.patched; total.boox |= r.boox;
    }

    if (total.found > 1) die("more than one candidate site; refusing to guess");
    if (total.found == 0) {
        if (total.patched) { printf("already patched\n"); return 2; }
        if (!total.boox) { printf("not needed: no Boox code in %s.%s\n", TARGET_CLASS, TARGET_METHOD); return 3; }
        die("Boox code present but the branch layout is unknown");
    }

    uint8_t *dex = z + hit->data;
    uint32_t at = hitr.site_off + 2;
    printf("site: %s+0x%x if-eqz %+d -> %+d (bytes %02x %02x -> %02x %02x)\n",
           hit->name, hitr.site_off, hitr.old_rel, hitr.new_rel,
           dex[at], dex[at + 1], (uint8_t)hitr.new_rel, (uint8_t)((uint16_t)hitr.new_rel >> 8));
    if (check) return 0;

    wr16(dex + at, (uint16_t)hitr.new_rel);
    uint8_t sig[20];
    sha1_buf(dex + 32, hit->size - 32, sig);
    memcpy(dex + 12, sig, 20);
    wr32(dex + 8, adler32_buf(dex + 12, hit->size - 12));
    uint32_t crc = crc32_buf(dex, hit->size);
    wr32(z + hit->lho + 14, crc);
    wr32(z + hit->cd + 16, crc);

    FILE *f = fopen(argv[2], "wb");
    if (!f || fwrite(z, 1, len, f) != len || fclose(f)) die("write failed");
    printf("written: %s (crc %08x)\n", argv[2], crc);
    return 0;
}
