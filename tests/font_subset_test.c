// Checks that the Noto Sans the native interfaces embed (native/common/fonts/embedded, written by
// tools/subset_fonts.py) draws every character it keeps exactly as the full font does, read with
// the stb_truetype that DPF's NanoVG builds in (fontstash): the same vertical metrics, advances,
// bearings, outlines, rasterised bitmaps and kerning for every pair, and the same box for a
// character it does not have. Bible B33.
//
//   cc -O2 -I <dpf>/dgl/src/nanovg tests/font_subset_test.c -lm -o font_subset_test
//   ./font_subset_test native/common/fonts          (exit 0 = identical)
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char* slurp(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* d = malloc(n);
    if (fread(d, 1, n, f) != (size_t)n) { fprintf(stderr, "cannot read %s\n", path); exit(2); }
    fclose(f);
    return d;
}

static int fails = 0;
#define FAIL(...) do { if (fails++ < 20) fprintf(stderr, __VA_ARGS__); } while (0)

static void same_glyph(const stbtt_fontinfo* a, int ga, const stbtt_fontinfo* b, int gb, int cp)
{
    int adv1, lsb1, adv2, lsb2;
    stbtt_GetGlyphHMetrics(a, ga, &adv1, &lsb1);
    stbtt_GetGlyphHMetrics(b, gb, &adv2, &lsb2);
    if (adv1 != adv2 || lsb1 != lsb2) FAIL("U+%04X: metrics %d/%d vs %d/%d\n", cp, adv1, lsb1, adv2, lsb2);

    stbtt_vertex *v1, *v2;
    int n1 = stbtt_GetGlyphShape(a, ga, &v1), n2 = stbtt_GetGlyphShape(b, gb, &v2);
    int diff = n1 != n2;
    for (int i = 0; !diff && i < n1; ++i)  // field by field: stb leaves padding and unused fields unset
        diff = v1[i].type != v2[i].type || v1[i].x != v2[i].x || v1[i].y != v2[i].y || v1[i].cx != v2[i].cx
            || v1[i].cy != v2[i].cy;  // cx1, cy1 belong to cubic curves (CFF), never set for TrueType
    if (diff) FAIL("U+%04X: outline differs\n", cp);
    stbtt_FreeShape(a, v1);
    stbtt_FreeShape(b, v2);

    static const float px[] = { 9.f, 11.f, 12.5f, 14.f, 18.f, 26.f, 40.f };
    for (int i = 0; i < (int)(sizeof(px) / sizeof(px[0])); ++i) {
        float s1 = stbtt_ScaleForPixelHeight(a, px[i]), s2 = stbtt_ScaleForPixelHeight(b, px[i]);
        int w1, h1, x1, y1, w2, h2, x2, y2;
        unsigned char* m1 = stbtt_GetGlyphBitmapSubpixel(a, s1, s1, 0.37f, 0.f, ga, &w1, &h1, &x1, &y1);
        unsigned char* m2 = stbtt_GetGlyphBitmapSubpixel(b, s2, s2, 0.37f, 0.f, gb, &w2, &h2, &x2, &y2);
        if (s1 != s2 || w1 != w2 || h1 != h2 || x1 != x2 || y1 != y2 || (w1 * h1 > 0 && memcmp(m1, m2, w1 * h1)))
            FAIL("U+%04X: bitmap at %.1f px differs\n", cp, px[i]);
        stbtt_FreeBitmap(m1, NULL);
        stbtt_FreeBitmap(m2, NULL);
    }
}

static int check(const char* dir, const char* weight)
{
    char p1[1024], p2[1024];
    snprintf(p1, sizeof p1, "%s/NotoSans-%s.ttf", dir, weight);
    snprintf(p2, sizeof p2, "%s/embedded/NotoSans-%s.ttf", dir, weight);
    unsigned char *d1 = slurp(p1), *d2 = slurp(p2);
    stbtt_fontinfo a, b;
    if (!stbtt_InitFont(&a, d1, 0) || !stbtt_InitFont(&b, d2, 0)) { fprintf(stderr, "stb cannot read %s\n", weight); return 1; }
    int before = fails;

    int as1, ds1, lg1, as2, ds2, lg2;
    stbtt_GetFontVMetrics(&a, &as1, &ds1, &lg1);
    stbtt_GetFontVMetrics(&b, &as2, &ds2, &lg2);
    if (as1 != as2 || ds1 != ds2 || lg1 != lg2) FAIL("%s: vertical metrics differ\n", weight);

    int* cps = malloc(sizeof(int) * 0x110000);
    int n = 0, missing = 0;
    for (int cp = 0; cp < 0x110000; ++cp) {
        int g2 = stbtt_FindGlyphIndex(&b, cp);
        if (!g2) continue;
        int g1 = stbtt_FindGlyphIndex(&a, cp);
        if (!g1) { FAIL("U+%04X is in the subset only\n", cp); continue; }
        same_glyph(&a, g1, &b, g2, cp);
        cps[n++] = cp;
    }
    // a character the subset leaves out draws the full font's missing-character box
    same_glyph(&a, 0, &b, 0, 0);
    for (int cp = 0x0400; cp < 0x0500; ++cp) missing += stbtt_FindGlyphIndex(&b, cp) == 0;

    long pairs = 0, kerned = 0;
    for (int i = 0; i < n; ++i) {
        int g1a = stbtt_FindGlyphIndex(&a, cps[i]), g1b = stbtt_FindGlyphIndex(&b, cps[i]);
        for (int j = 0; j < n; ++j) {
            int k1 = stbtt_GetGlyphKernAdvance(&a, g1a, stbtt_FindGlyphIndex(&a, cps[j]));
            int k2 = stbtt_GetGlyphKernAdvance(&b, g1b, stbtt_FindGlyphIndex(&b, cps[j]));
            if (k1 != k2) FAIL("%s: kerning U+%04X U+%04X %d vs %d\n", weight, cps[i], cps[j], k1, k2);
            kerned += k1 != 0;
            ++pairs;
        }
    }
    printf("%s: %d characters, %ld pairs (%ld kerned), %d Cyrillic left out: %s\n", weight, n, pairs, kerned,
           missing, fails == before ? "identical" : "DIFFERENT");
    free(cps);
    free(d1);
    free(d2);
    return fails != before;
}

int main(int argc, char** argv)
{
    const char* dir = argc > 1 ? argv[1] : "native/common/fonts";
    int bad = check(dir, "Regular") | check(dir, "Bold");
    return bad ? 1 : 0;
}
