/*
 * NPOTMap -- where each texel of a texture lands. A w x h RGBA8 texture whose
 * texels encode their own coordinate is drawn 1:1 with GL_NEAREST on a
 * 512 x 512 bitmap context (friend of an 800 x 600 32-bit P96 screen) and every
 * pixel is read back. Per size: how many pixels show their own texel, per
 * 32-pixel column strip the right ones and the mean offset of the wrong ones,
 * and a PASS when every pixel is right. The sizes cover each tiling minigl
 * picks (RGBA8: UIF blocks 8 x 8, UIF from 17 pixels wide):
 *
 *   480x270  UIF_NO_XOR, ub_pad 4 (34 blocks high + 4), glTexImage2D and
 *            glTexSubImage2D
 *   300x500  UIF_XOR, ub_pad 1 (63 + 1 = 64 blocks)
 *   100x37   UIF_NO_XOR, no ub_pad
 *   256x256  UIF_XOR, no ub_pad
 *   12x300   UB-linear, 2 blocks wide
 *   6x200    UB-linear, 1 block wide
 *   480x270 mipmapped, drawn at 1/2, 1/4 and 1/8 with GL_NEAREST_MIPMAP_NEAREST:
 *            levels 1 (real size), 2 and 3 (laid out from the power-of-two
 *            padded base); blue carries the level number
 *
 * Usage: NPOTMap
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <intuition/intuition.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <libraries/Picasso96.h>
#include <proto/Picasso96.h>
#include <proto/minigl.h>
#include <string.h>

#define TEMPLATE "CASE/M"
#define S 512

const char ver[] = "$VER: NPOTMap 1.5 (8.12.2026)";
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *P96Base;

static struct Screen *scr;
static struct Window *win;
static struct BitMap *bm;
static struct RastPort rp;
static LONG passed, failed;
static LONG tol = 6;
static STRPTR *wanted;

static BOOL Same(const char *a, const char *b)
{
    char x, y;

    for (;; a++, b++)
    {
        x = *a;
        y = *b;
        if (x >= 'A' && x <= 'Z')
            x = (char) (x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z')
            y = (char) (y - 'A' + 'a');
        if (x != y)
            return FALSE;
        if (x == 0)
            return TRUE;
    }
}

static BOOL Selected(const char *name, BOOL safe)
{
    STRPTR *p;

    if (wanted == NULL)
        return safe;
    for (p = wanted; *p != NULL; p++)
        if (Same((const char *) *p, name) || (safe && Same((const char *) *p, "safe"))
            || Same((const char *) *p, "all"))
            return TRUE;
    return FALSE;
}

static void Count(BOOL ok)
{
    if (ok)
        passed++;
    else
        failed++;
}

static LONG Diff(LONG a, LONG b)
{
    return a > b ? a - b : b - a;
}

static ULONG ReadRGB(struct RastPort *r, LONG x, LONG y)
{
    return p96ReadPixel(r, (UWORD) x, (UWORD) y) & 0xffffff;
}

static BOOL PixelIs(struct RastPort *r, LONG x, LONG y, float fr, float fg, float fb, LONG *got)
{
    ULONG px;
    LONG pr, pg, pb;

    px = ReadRGB(r, x, y);
    pr = (LONG) ((px >> 16) & 0xff);
    pg = (LONG) ((px >> 8) & 0xff);
    pb = (LONG) (px & 0xff);
    if (got != NULL)
    {
        got[0] = pr;
        got[1] = pg;
        got[2] = pb;
    }
    return (BOOL) (Diff(pr, (LONG) (fr * 255.0f + 0.49f)) <= tol && Diff(pg, (LONG) (fg * 255.0f + 0.49f)) <= tol
                   && Diff(pb, (LONG) (fb * 255.0f + 0.49f)) <= tol);
}

static void Want(const char *what, LONG x, LONG y, float r, float g, float b)
{
    LONG got[3];
    BOOL ok;

    ok = PixelIs(&rp, x, y, r, g, b, got);
    Count(ok);
    Printf("%s %-52s got %3ld %3ld %3ld  want %3ld %3ld %3ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what,
           got[0], got[1], got[2], (LONG) (r * 255.0f + 0.49f), (LONG) (g * 255.0f + 0.49f), (LONG) (b * 255.0f + 0.49f));
}

static void WantInt(const char *what, LONG got, LONG want)
{
    BOOL ok;

    ok = (BOOL) (got == want);
    Count(ok);
    Printf("%s %-52s got %ld, want %ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what, got, want);
}

static void ClearErrors(void)
{
    int i;

    for (i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++)
        ;
}

static void Begin(void)
{
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

static void Show(void)
{
    mglSwitchDisplay();
    if (win != NULL)
        BltBitMapRastPort(bm, 0, 0, win->RPort, win->BorderLeft, win->BorderTop, S, S, 0xc0);
}

static void Ortho(void)
{
    glViewport(0, 0, S, S);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, (GLdouble) S, (GLdouble) S, 0.0, -20.0, 20.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static void Reset(void)
{
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    Ortho();
}

static void Nearest(void)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

static GLuint GrayTex(GLubyte v)
{
    static GLubyte texels[4 * 4 * 4];
    GLuint t;
    int i;

    for (i = 0; i < 4 * 4; i++)
    {
        texels[i * 4 + 0] = v;
        texels[i * 4 + 1] = v;
        texels[i * 4 + 2] = v;
        texels[i * 4 + 3] = 255;
    }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    return t;
}

static void DQuad(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1)
{
    glVertex3f(x0, y0, 0.0f);
    glVertex3f(x1, y0, 0.0f);
    glVertex3f(x1, y1, 0.0f);
    glVertex3f(x0, y1, 0.0f);
}

static void AQuad(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1)
{
    glBegin(GL_QUADS);
    DQuad(x0, y0, x1, y1);
    glEnd();
}

static void LitDefaults(void)
{
    static const GLfloat l0pos[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat amb[4] = { 0.2f, 0.2f, 0.2f, 1.0f };
    static const GLfloat dif[4] = { 0.8f, 0.8f, 0.8f, 1.0f };

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glLightfv(GL_LIGHT0, GL_POSITION, l0pos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, white);
    glLightfv(GL_LIGHT0, GL_SPECULAR, white);
    glLightfv(GL_LIGHT1, GL_POSITION, l0pos);
    glLightfv(GL_LIGHT1, GL_AMBIENT, black);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, black);
    glLightfv(GL_LIGHT1, GL_SPECULAR, black);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 0.0f);
    glDisable(GL_LIGHT1);
    glDisable(GL_LIGHT0);
    glDisable(GL_LIGHTING);
    glDisable(GL_NORMALIZE);
}


/* NPOTMap: a W x H RGBA8 texture whose texels encode their own coordinates
 * (R = x & 255, G = y & 255, B = (x >> 8) | ((y >> 8) << 4)), drawn 1:1 with
 * GL_NEAREST at (0,0) on the 512 x 512 bitmap, every pixel read back: which
 * texel landed on each pixel. Pass 1 uploads with glTexImage2D, pass 2 with
 * glTexImage2D(NULL) and one full glTexSubImage2D. Per 32-pixel column strip:
 * how many pixels are right, and the mean (y' - y) of the wrong ones. */
static GLubyte *s_tex;
static int s_nbad;

/* Defect 29: list the first wrong pixels of a case -- where, and what they hold. */
static void Bad(LONG x, LONG y, ULONG px)
{
    if (s_nbad < 24)
        Printf("  BAD (%ld,%ld) = %06lx\n", x, y, px & 0xffffff);
    s_nbad++;
}

static void MapCase(int w, int h, int sub)
{
    GLuint t;
    int x, y, good = 0, strip, bad;
    LONG dy[32], dx[32], nb[32], ng[32];
    ULONG px;

    s_nbad = 0;
    s_tex = (GLubyte *) AllocVec((ULONG) w * h * 4, MEMF_ANY);
    if (s_tex == NULL)
        return;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            GLubyte *p = s_tex + ((ULONG) y * w + x) * 4;
            p[0] = (GLubyte) (x & 255);
            p[1] = (GLubyte) (y & 255);
            p[2] = (GLubyte) ((x >> 8) | ((y >> 8) << 4));
            p[3] = 255;
        }
    for (x = 0; x < 32; x++)
        dy[x] = dx[x] = nb[x] = ng[x] = 0;
    Reset();
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    if (!sub)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, s_tex);
    else
    {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, s_tex);
    }
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(0.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f((GLfloat) w, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f((GLfloat) w, (GLfloat) h, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(0.0f, (GLfloat) h, 0.0f);
    glEnd();
    Show();
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            LONG rx, ry;

            px = ReadRGB(&rp, x, y);
            rx = (LONG) (((px >> 16) & 0xff) | ((px & 0x0f) << 8));
            ry = (LONG) (((px >> 8) & 0xff) | ((px & 0xf0) << 4));
            strip = x / 32;
            if (strip > 31)
                strip = 31;
            if (rx == x && ry == y)
            {
                good++;
                ng[strip]++;
            }
            else
            {
                Bad((LONG) x, (LONG) y, px);
                nb[strip]++;
                dy[strip] += ry - y;
                dx[strip] += rx - x;
                if (good + nb[0] < 0) /* never: keeps the compiler quiet */
                    Printf("");
            }
        }
    Printf("MAP %ldx%ld %s: %ld of %ld pixels show their own texel\n", (LONG) w, (LONG) h,
           (LONG) (sub ? "TexSubImage" : "TexImage"), (LONG) good, (LONG) w * h);
    Count((BOOL) (good == w * h));
    for (x = 0; x * 32 < w && x < 32; x++)
    {
        bad = (int) nb[x];
        Printf("  strip %2ld (x %3ld-%3ld): good %5ld bad %5ld", (LONG) x, (LONG) x * 32, (LONG) x * 32 + 31,
               ng[x], (LONG) bad);
        if (bad)
            Printf("  mean dy %ld dx %ld", dy[x] / bad, dx[x] / bad);
        Printf("\n");
    }
    /* a few exact samples down column 100 and along row 20 */
    for (y = 0; y < h; y += 45)
    {
        px = ReadRGB(&rp, 100, y);
        Printf("  (100,%3ld) -> (%ld,%ld)\n", (LONG) y, (LONG) (((px >> 16) & 0xff) | ((px & 0x0f) << 8)),
               (LONG) (((px >> 8) & 0xff) | ((px & 0xf0) << 4)));
    }
    glDeleteTextures(1, &t);
    FreeVec(s_tex);
    Reset();
}

/* Every level of a w x h texture uploaded, texel (x,y) of level l coloured
 * R = x, G = y, B = 0xA0 + l (level 0: 0xA0 too; its sizes here stay below
 * 256), then a quad of level L's size drawn 1:1 with GL_NEAREST_MIPMAP_NEAREST
 * so the TMU picks level L: how many pixels show their own texel of level L. */
static void MipCase(int w, int h, int L)
{
    GLuint t;
    int x, y, l, lw, lh, good = 0, wrongl = 0;
    ULONG px;
    GLubyte *buf;

    s_nbad = 0;
    buf = (GLubyte *) AllocVec((ULONG) w * h * 4, MEMF_ANY);
    if (buf == NULL)
        return;
    Reset();
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    lw = w;
    lh = h;
    for (l = 0;; l++)
    {
        for (y = 0; y < lh; y++)
            for (x = 0; x < lw; x++)
            {
                GLubyte *q = buf + ((ULONG) y * lw + x) * 4;
                q[0] = (GLubyte) (x & 255);
                q[1] = (GLubyte) (y & 255);
                q[2] = (GLubyte) (0xA0 + l);
                q[3] = 255;
            }
        glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, lw, lh, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
        if (lw == 1 && lh == 1)
            break;
        lw = lw > 1 ? lw / 2 : 1;
        lh = lh > 1 ? lh / 2 : 1;
    }
    lw = w;
    lh = h;
    for (l = 0; l < L; l++)
    {
        lw = lw > 1 ? lw / 2 : 1;
        lh = lh > 1 ? lh / 2 : 1;
    }
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(0.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f((GLfloat) lw, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f((GLfloat) lw, (GLfloat) lh, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(0.0f, (GLfloat) lh, 0.0f);
    glEnd();
    Show();
    for (y = 0; y < lh; y++)
        for (x = 0; x < lw; x++)
        {
            px = ReadRGB(&rp, x, y);
            if ((LONG) (px & 0xff) != 0xA0 + L)
            {
                Bad((LONG) x, (LONG) y, px);
                wrongl++;
            }
            else if ((LONG) ((px >> 16) & 0xff) == x && (LONG) ((px >> 8) & 0xff) == y)
                good++;
        }
    Printf("MIP %ldx%ld level %ld (%ldx%ld): %ld of %ld pixels show their own texel, %ld from another level\n",
           (LONG) w, (LONG) h, (LONG) L, (LONG) lw, (LONG) lh, (LONG) good, (LONG) lw * lh, (LONG) wrongl);
    for (y = 0; y < lh; y += (lh > 4 ? lh / 4 : 1))
    {
        px = ReadRGB(&rp, lw / 2, y);
        Printf("  (%ld,%3ld) -> (%ld,%ld) level %ld\n", (LONG) (lw / 2), (LONG) y, (LONG) ((px >> 16) & 0xff),
               (LONG) ((px >> 8) & 0xff), (LONG) (px & 0xff) - 0xA0);
    }
    Count((BOOL) (good == lw * lh));
    glDeleteTextures(1, &t);
    FreeVec(buf);
    Reset();
}

/* Defect 29's cache test: the 480x270 map drawn, row 0's first 32 pixels read
 * as they are, then again after CacheClearU (every CPU cache line flushed and
 * invalidated). Stale lines show as pixels that change between the two reads. */
static void CacheCase(void)
{
    GLuint t;
    LONG x, y, before = 0, after = 0;
    ULONG a[32], px;

    s_tex = (GLubyte *) AllocVec(480UL * 270 * 4, MEMF_ANY);
    if (s_tex == NULL)
        return;
    for (y = 0; y < 270; y++)
        for (x = 0; x < 480; x++)
        {
            GLubyte *p = s_tex + ((ULONG) y * 480 + x) * 4;
            p[0] = (GLubyte) (x & 255);
            p[1] = (GLubyte) (y & 255);
            p[2] = (GLubyte) ((x >> 8) | ((y >> 8) << 4));
            p[3] = 255;
        }
    Reset();
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 480, 270, 0, GL_RGBA, GL_UNSIGNED_BYTE, s_tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(0.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f(480.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f(480.0f, 270.0f, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(0.0f, 270.0f, 0.0f);
    glEnd();
    Show();
    for (x = 0; x < 32; x++)
    {
        a[x] = ReadRGB(&rp, x, 0);
        if (a[x] != (ULONG) (x << 16))
            before++;
    }
    CacheClearU();
    for (x = 0; x < 32; x++)
    {
        px = ReadRGB(&rp, x, 0);
        if (px != (ULONG) (x << 16))
            after++;
        if (px != a[x])
            Printf("  CHANGED (%ld,0): %06lx -> %06lx\n", x, a[x], px);
    }
    Printf("CACHE row 0, x 0-31: %ld wrong as read, %ld wrong after CacheClearU\n", before, after);
    Count((BOOL) (after == 0));
    glDeleteTextures(1, &t);
    FreeVec(s_tex);
    Reset();
}

/* Defect 29, interior lines: a frame filled red, 32 pixels of row 100 (from x
 * 128, whole cache lines inside the target) read, so the CPU caches them; then
 * green drawn and the same pixels read again, without any cache call. Stale
 * lines would still read red. Five rounds, alternating the colours. */
static void FillRGB(float r, float g, float b)
{
    Reset();
    Begin();
    glColor4f(r, g, b, 1.0f);
    glBegin(GL_QUADS);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glVertex3f(480.0f, 0.0f, 0.0f);
    glVertex3f(480.0f, 270.0f, 0.0f);
    glVertex3f(0.0f, 270.0f, 0.0f);
    glEnd();
    Show();
}

static void InteriorCase(void)
{
    LONG x, k, stale = 0;
    ULONG want, px;

    for (k = 0; k < 6; k++)
    {
        want = (k & 1) ? 0x00ff00UL : 0xff0000UL;
        FillRGB((k & 1) ? 0.0f : 1.0f, (k & 1) ? 1.0f : 0.0f, 0.0f);
        for (x = 128; x < 160; x++)
        {
            px = ReadRGB(&rp, x, 100);
            if (px != want)
            {
                if (stale < 8)
                    Printf("  STALE round %ld (%ld,100) = %06lx want %06lx\n", k, x, px, want);
                stale++;
            }
        }
    }
    Printf("INTERIOR row 100, x 128-159, 6 frames read back to back: %ld stale\n", stale);
    Count((BOOL) (stale == 0));
}

/* Defect 29's control: a cleared frame, nothing drawn, read back over 480x270. */
static void BlankCase(void)
{
    LONG x, y, n = 0;
    ULONG px;

    s_nbad = 0;
    Reset();
    Begin();
    Show();
    for (y = 0; y < 270; y++)
        for (x = 0; x < 480; x++)
        {
            px = ReadRGB(&rp, x, y);
            if (px != 0)
            {
                Bad(x, y, px);
                n++;
            }
        }
    Printf("BLANK 480x270: %ld pixels not black\n", n);
    Count((BOOL) (n == 0));
}

int main(void)
{
    struct RDArgs *rd;
    LONG args[1];
    ULONG id;
    BOOL opened, ctx;
    int rc;

    rc = RETURN_FAIL;
    opened = FALSE;
    ctx = FALSE;
    memset(args, 0, sizeof(args));
    rd = ReadArgs((CONST_STRPTR) TEMPLATE, args, NULL);
    if (rd == NULL)
        return RETURN_ERROR;
    wanted = (STRPTR *) args[0];
    IntuitionBase = (struct IntuitionBase *) OpenLibrary((CONST_STRPTR) "intuition.library", 39);
    GfxBase = (struct GfxBase *) OpenLibrary((CONST_STRPTR) "graphics.library", 39);
    P96Base = OpenLibrary((CONST_STRPTR) "Picasso96API.library", 2);
    if (IntuitionBase == NULL || GfxBase == NULL || P96Base == NULL)
        goto out;
    if (!MiniGLOpen())
        goto out;
    opened = TRUE;
    id = p96BestModeIDTags(P96BIDTAG_NominalWidth, 800, P96BIDTAG_NominalHeight, 600,
                           P96BIDTAG_Depth, 32, P96BIDTAG_FormatsAllowed, RGBFF_B8G8R8A8, TAG_DONE);
    scr = (id != (ULONG) INVALID_ID)
        ? p96OpenScreenTags(P96SA_DisplayID, id, P96SA_Width, 800, P96SA_Height, 600,
                            P96SA_Depth, 32, P96SA_Title, (ULONG) "NPOTMap", TAG_DONE)
        : NULL;
    if (scr == NULL)
        goto out;
    bm = AllocBitMap(S, S, 32, BMF_MINPLANES | BMF_CLEAR, scr->RastPort.BitMap);
    if (bm == NULL)
        goto out;
    InitRastPort(&rp);
    rp.BitMap = bm;
    if (!mglCreateContextFromBitMap(bm))
    {
        Printf("NPOTMap: no context\n");
        goto out;
    }
    ctx = TRUE;
    Printf("NPOTMap: GL_RENDERER %s\n", (LONG) glGetString(GL_RENDERER));
    Ortho();
    {
        ULONG mem = p96GetBitMapAttr(bm, P96BMA_MEMORY);
        Printf("BITMAP memory %08lx (mod 64: %ld), %ld bytes a row\n", mem, (LONG) (mem & 63),
               (LONG) p96GetBitMapAttr(bm, P96BMA_BYTESPERROW));
    }
    BlankCase();
    CacheCase();
    InteriorCase();
    MapCase(480, 270, 0);
    MapCase(480, 270, 1);
    MapCase(300, 500, 0);
    MapCase(100, 37, 0);
    MapCase(256, 256, 0);
    MapCase(12, 300, 0);
    MapCase(6, 200, 0);
    MipCase(480, 270, 1);
    MipCase(480, 270, 2);
    MipCase(480, 270, 3);
    MapCase(480, 270, 0);
    BlankCase();
    mglDeleteContext();
    ctx = FALSE;
    Printf("NPOTMap: %ld passed, %ld failed\n", passed, failed);
    Printf("NPOTMap: done\n");
    rc = RETURN_OK;
out:
    if (ctx)
        mglDeleteContext();
    if (bm != NULL)
        FreeBitMap(bm);
    if (scr != NULL)
        p96CloseScreen(scr);
    if (opened)
        MiniGLClose();
    if (P96Base != NULL)
        CloseLibrary(P96Base);
    if (GfxBase != NULL)
        CloseLibrary((struct Library *) GfxBase);
    if (IntuitionBase != NULL)
        CloseLibrary((struct Library *) IntuitionBase);
    FreeArgs(rd);
    return rc;
}
