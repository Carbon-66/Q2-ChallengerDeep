/* The game's notice pages (no .ipg, the wrong .ipg, low memory, a ship or sea that couldn't be
 * read): a captain's note on parchment over the night sea, in Crimson Text baked into the
 * program by tools/pagefont.py, since these show when the .ipg's own fonts aren't to be had.
 *
 * message(title, body) lays out body's paragraphs (split at '\n') on the parchment:
 *   plain    the text, wrapped and centred
 *   ">..."   a path or name to copy, in bold on a darker band
 *   "~..."   the footer, small, at the bottom of the note */
#include <stdint.h>
#include <string.h>

#include "ps.h"

typedef struct {
    int16_t adv16; /* advance, 1/16 px */
    int8_t xo, yo; /* the bitmap's corner from the pen on the baseline */
    uint8_t w, h;
    uint32_t off; /* into bits: rows of 4-bit greys, two a byte, low first */
} PGlyph;

typedef struct {
    int ascent, descent;
    const PGlyph *g; /* ' ' to '~' */
    const uint8_t *bits;
} PFont;

#include "pagefont.h"

#define INK 0x3a2410      /* brown-black ink */
#define TITLE_INK 0x7a1e12 /* oxblood */
#define CARD_X 30          /* the note: clear of the glass's corners */
#define CARD_Y 28
#define CARD_W (VIEW_W - 2 * CARD_X)
#define CARD_H (VIEW_H - 2 * CARD_Y)
#define TEXT_W (CARD_W - 40)

static uint32_t mix(uint32_t a, uint32_t b, int t) { /* t 0-256 of b */
    uint32_t rb = ((a & 0xff00ffu) * (unsigned)(256 - t) + (b & 0xff00ffu) * (unsigned)t) >> 8 & 0xff00ffu;
    uint32_t g = ((a & 0x00ff00u) * (unsigned)(256 - t) + (b & 0x00ff00u) * (unsigned)t) >> 8 & 0x00ff00u;
    return rb | g;
}

static unsigned hash(unsigned x, unsigned y) {
    unsigned h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* smooth value noise, 0-255, cells of s px */
static int noise(int x, int y, int s) {
    int cx = x / s, cy = y / s, fx = (x % s) * 256 / s, fy = (y % s) * 256 / s;
    int a = (int)(hash((unsigned)cx, (unsigned)cy) & 255), b = (int)(hash((unsigned)cx + 1, (unsigned)cy) & 255);
    int c = (int)(hash((unsigned)cx, (unsigned)cy + 1) & 255), d = (int)(hash((unsigned)cx + 1, (unsigned)cy + 1) & 255);
    int top = a + ((b - a) * fx >> 8), bot = c + ((d - c) * fx >> 8);
    return top + ((bot - top) * fy >> 8);
}

static int glyph_w(const PFont *f, const char *s, int n) {
    int w = 0;
    for (int i = 0; i < n && s[i]; ++i) {
        unsigned ch = (unsigned char)s[i];
        if (ch >= 32 && ch < 127) w += f->g[ch - 32].adv16;
    }
    return (w + 8) >> 4;
}

static void draw_text(uint32_t *fr, const PFont *f, const char *s, int n, int x, int base, uint32_t c) {
    int pen = x << 4;
    for (int i = 0; i < n && s[i]; ++i) {
        unsigned ch = (unsigned char)s[i];
        if (ch < 32 || ch >= 127) continue;
        const PGlyph *g = &f->g[ch - 32];
        const uint8_t *b = f->bits + g->off;
        int gx = ((pen + 8) >> 4) + g->xo, gy = base + g->yo, stride = (g->w + 1) / 2;
        for (int y = 0; y < g->h; ++y) {
            int py = gy + y;
            if (py < 0 || py >= VIEW_H) continue;
            for (int xx = 0; xx < g->w; ++xx) {
                int px = gx + xx;
                if (px < 0 || px >= VIEW_W) continue;
                int v = b[y * stride + xx / 2] >> ((xx & 1) * 4) & 15;
                if (v) fr[py * VIEW_W + px] = mix(fr[py * VIEW_W + px], c, v * 256 / 15);
            }
        }
        pen += g->adv16;
    }
}

/* the next line of p that fits width w: its length; *next where the one after starts */
static int wrap(const PFont *f, const char *p, int w, const char **next) {
    int n = 0, last_space = -1;
    while (p[n] && p[n] != '\n') {
        if (p[n] == ' ') last_space = n;
        if (glyph_w(f, p, n + 1) > w && last_space > 0) {
            *next = p + last_space + 1;
            return last_space;
        }
        ++n;
    }
    *next = p + n;
    return n;
}

/* the night sea behind the note: deep water, and light from above */
static void sea(uint32_t *fr) {
    for (int y = 0; y < VIEW_H; ++y)
        for (int x = 0; x < VIEW_W; ++x) {
            int t = y * 256 / VIEW_H;
            uint32_t c = mix(0x123a56, 0x040c16, t);
            /* slanted shafts of light, fading with depth */
            int ray = noise(x + y / 2 + 400, 7, 23) - 150;
            if (ray > 0) c = mix(c, 0x3a7a96, ray * (256 - t) / 640);
            fr[y * VIEW_W + x] = c;
        }
}

/* parchment: warm paper, mottled, darker and burnt toward its torn edge */
static void parchment(uint32_t *fr) {
    for (int y = CARD_Y - 4; y < CARD_Y + CARD_H + 4; ++y)
        for (int x = CARD_X - 4; x < CARD_X + CARD_W + 4; ++x) {
            if (x < 0 || y < 0 || x >= VIEW_W || y >= VIEW_H) continue;
            /* distance in from the edge, the edge itself ragged */
            int dx = x - CARD_X < CARD_X + CARD_W - 1 - x ? x - CARD_X : CARD_X + CARD_W - 1 - x;
            int dy = y - CARD_Y < CARD_Y + CARD_H - 1 - y ? y - CARD_Y : CARD_Y + CARD_H - 1 - y;
            int r = 14; /* rounded corners */
            int d = dx < dy ? dx : dy;
            if (dx < r && dy < r) {
                int ex = r - dx, ey = r - dy;
                d = r - (int)fsqrt((float)(ex * ex + ey * ey));
            }
            d += (noise(x, y, 5) - 128) / 40;
            if (d < 0) {
                if (d > -4) fr[y * VIEW_W + x] = mix(fr[y * VIEW_W + x], 0, 90 + d * 20); /* its shadow */
                continue;
            }
            int m = noise(x, y, 31) / 2 + noise(x + 77, y + 31, 9) / 4 + (int)(hash((unsigned)x, (unsigned)y) & 31);
            uint32_t c = mix(0xf0dfb4, 0xd7bc84, m);
            if (d < 22) c = mix(c, 0x9c6a34, (22 - d) * (22 - d) * 150 / 484);
            if (d < 2) c = mix(c, 0x4a2a10, 200);
            fr[y * VIEW_W + x] = c;
        }
    /* a dashed rule inside the edge, as on a chart */
    for (int x = CARD_X + 14; x < CARD_X + CARD_W - 14; ++x)
        if ((x / 4) & 1) {
            fr[(CARD_Y + 10) * VIEW_W + x] = mix(fr[(CARD_Y + 10) * VIEW_W + x], 0x6a4420, 150);
            fr[(CARD_Y + CARD_H - 11) * VIEW_W + x] = mix(fr[(CARD_Y + CARD_H - 11) * VIEW_W + x], 0x6a4420, 150);
        }
    for (int y = CARD_Y + 14; y < CARD_Y + CARD_H - 14; ++y)
        if ((y / 4) & 1) {
            fr[y * VIEW_W + CARD_X + 10] = mix(fr[y * VIEW_W + CARD_X + 10], 0x6a4420, 150);
            fr[y * VIEW_W + CARD_X + CARD_W - 11] = mix(fr[y * VIEW_W + CARD_X + CARD_W - 11], 0x6a4420, 150);
        }
}

/* a rule with a compass diamond in its middle */
static void divider(uint32_t *fr, int y) {
    int cx = VIEW_W / 2;
    for (int x = cx - 90; x <= cx + 90; ++x) {
        int a = 200 - (x < cx ? cx - x : x - cx) * 2;
        if (a > 0 && (x < cx - 9 || x > cx + 9)) fr[y * VIEW_W + x] = mix(fr[y * VIEW_W + x], 0x6a4420, a);
    }
    for (int dy = -6; dy <= 6; ++dy) {
        int w = 6 - (dy < 0 ? -dy : dy);
        for (int dx = -w; dx <= w; ++dx)
            fr[(y + dy) * VIEW_W + cx + dx] = mix(fr[(y + dy) * VIEW_W + cx + dx], dx == 0 || dy == 0 ? TITLE_INK : 0x6a4420, 230);
    }
}

static int layout(uint32_t *fr, const char *body, int y);

void page_render(uint32_t *fr, const char *title, const char *body) {
    sea(fr);
    parchment(fr);
    int y = CARD_Y + 22;
    /* the title, wrapped if it must be */
    for (const char *p = title, *next; *p; p = next) {
        int n = wrap(&pf_title, p, TEXT_W, &next);
        draw_text(fr, &pf_title, p, n, (VIEW_W - glyph_w(&pf_title, p, n)) / 2, y + pf_title.ascent - 4, TITLE_INK);
        y += pf_title.ascent + 2;
        if (*next == '\n') ++next;
    }
    divider(fr, y + 6);
    y += 20;
    /* the text, centred between the rule and the footer: measured, then drawn */
    int top = y, room = CARD_Y + CARD_H - 40 - top;
    y = top + (room - layout(0, body, 0)) / 2;
    if (y < top) y = top;
    layout(fr, body, y);
}

/* lays body out from y (draws it if fr): the height it takes, footer aside */
static int layout(uint32_t *fr, const char *body, int y) {
    const int line = pf_body.ascent + pf_body.descent - 1, y0 = y;
    for (const char *p = body; p && *p;) {
        const char *end = strchr(p, '\n');
        int len = end ? (int)(end - p) : (int)strlen(p);
        char para[400];
        if (len > (int)sizeof para - 1) len = sizeof para - 1;
        memcpy(para, p, (size_t)len);
        para[len] = 0;
        p = end ? end + 1 : 0;
        if (!len) {
            y += line / 2;
            continue;
        }
        if (para[0] == '~') { /* the footer */
            int base = CARD_Y + CARD_H - 22;
            if (fr) draw_text(fr, &pf_small, para + 1, len - 1, (VIEW_W - glyph_w(&pf_small, para + 1, len - 1)) / 2, base, 0x6a4420);
            continue;
        }
        const PFont *f = para[0] == '>' ? &pf_bold : &pf_body;
        const char *t = para[0] == '>' ? para + 1 : para;
        if (para[0] == '>') { /* a darker band behind what's to be copied */
            int w = glyph_w(f, t, (int)strlen(t)) + 16, x0 = (VIEW_W - w) / 2;
            for (int yy = y + 2; fr && yy < y + line + 4; ++yy)
                for (int xx = x0; xx < x0 + w; ++xx) fr[yy * VIEW_W + xx] = mix(fr[yy * VIEW_W + xx], 0x8a5a2a, 70);
            y += 4;
        }
        for (const char *q = t, *next; *q; q = next) {
            int n = wrap(f, q, TEXT_W, &next);
            if (fr) draw_text(fr, f, q, n, (VIEW_W - glyph_w(f, q, n)) / 2, y + f->ascent, para[0] == '>' ? TITLE_INK : INK);
            y += line;
        }
        y += para[0] == '>' ? 8 : 4;
    }
    return y - y0;
}
