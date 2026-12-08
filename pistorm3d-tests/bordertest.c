/*
 * BorderTest -- GL_ARB_texture_border_clamp and GL_EXT_texture_filter_anisotropic
 * on minigl. A bitmap context on a 128 x 128 bitmap, friend of an 800 x 600
 * 32-bit P96 screen; every check reads pixels back.
 *
 *   ext     both names in GL_EXTENSIONS; GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 16
 *           through glGetIntegerv and glGetFloatv; GL_TEXTURE_MAX_ANISOTROPY_EXT
 *           below 1 refused with GL_INVALID_VALUE, 1..1000 taken; the
 *           GL_CLAMP_TO_BORDER wrap taken; GL_TEXTURE_BORDER_COLOR through the
 *           one-value entries (all a 29.1 client has) GL_INVALID_ENUM
 *   border  the default border colour (0,0,0,0) outside [0,1] for every base
 *           format, in the form GL gives it to that format: RGBA, LA, I
 *           transparent black; RGB and L opaque black (alpha 1); ALPHA white
 *           with alpha 0 (GL_MODULATE passes the fragment colour). Drawn twice:
 *           unblended (the colour) and blended over a blue-grey ground (the
 *           alpha). RGB 5-6-5 (bytes and packed), 4-4-4-4 (bytes and packed),
 *           5-5-5-1, 8-8-8-8, L8, A8, LA88, I8, BGRA (when GL_EXT_bgra is
 *           there), a 40 x 24 texture and a 256 x 256 (UIF) one
 *   edge    border against edge: GL_CLAMP_TO_EDGE and GL_CLAMP give the edge
 *           texel, GL_CLAMP_TO_BORDER the border; GL_LINEAR blends the last
 *           texel into the border; s on the border with t repeating
 *   aniso   a 64 x 64 chain, level n's red 36 n, drawn squeezed 2:1 across and
 *           16:1 down (lambda 4): the level read back for anisotropy 1, 2, 4,
 *           8, 16 (want 4, 3, 2, 1, 1), anisotropy 1 drawing what a texture
 *           never set draws, a square (lambda 1) the same with and without,
 *           two anisotropies on one texture in one frame, and GLBench's
 *           floor in perspective: a lower level near the horizon with
 *           anisotropy 16, the same level where the footprint is square
 *   glbench GLBench's tex.wrap.border and tex.aniso.8x.565 checks, as they
 *           draw them
 *
 * The 29.1 SDK has no glTexParameterfv/iv taking four values and no
 * glGetTexParameter: GL_TEXTURE_BORDER_COLOR other than (0,0,0,0) and the
 * texture queries cannot be reached from here.
 *
 * Usage: BorderTest [CASE ext|border|edge|aniso|glbench ...]
 */
#include <stdio.h>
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
#define S 128

/* Not in the 29.1 SDK: the real GL values. */
#ifndef GL_CLAMP_TO_BORDER
#define GL_CLAMP_TO_BORDER                  0x812D
#endif
#ifndef GL_TEXTURE_BORDER_COLOR
#define GL_TEXTURE_BORDER_COLOR             0x1004
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT       0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT   0x84FF
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE                    0x812F
#endif
#ifndef GL_BGRA
#define GL_BGRA                             0x80E1
#endif

const char ver[] = "$VER: BorderTest 1.2 (8.12.2026)";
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

static BOOL Selected(const char *name)
{
    STRPTR *p;

    if (wanted == NULL)
        return TRUE;
    for (p = wanted; *p != NULL; p++)
        if (Same((const char *) *p, name) || Same((const char *) *p, "all"))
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

static ULONG ReadRGB(LONG x, LONG y)
{
    return p96ReadPixel(&rp, (UWORD) x, (UWORD) y) & 0xffffff;
}

static void Got(LONG x, LONG y, LONG *got)
{
    ULONG px = ReadRGB(x, y);

    got[0] = (LONG) ((px >> 16) & 0xff);
    got[1] = (LONG) ((px >> 8) & 0xff);
    got[2] = (LONG) (px & 0xff);
}

static LONG B8(float v)
{
    return (LONG) (v * 255.0f + 0.49f);
}

static void WantTol(const char *what, LONG x, LONG y, float r, float g, float b, LONG t)
{
    LONG got[3];
    BOOL ok;

    Got(x, y, got);
    ok = (BOOL) (Diff(got[0], B8(r)) <= t && Diff(got[1], B8(g)) <= t && Diff(got[2], B8(b)) <= t);
    Count(ok);
    Printf("%s %-56s got %3ld %3ld %3ld  want %3ld %3ld %3ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what,
           got[0], got[1], got[2], B8(r), B8(g), B8(b));
}

static void Want(const char *what, LONG x, LONG y, float r, float g, float b)
{
    WantTol(what, x, y, r, g, b, tol);
}

static void WantInt(const char *what, LONG got, LONG want)
{
    BOOL ok;

    ok = (BOOL) (got == want);
    Count(ok);
    Printf("%s %-56s got %ld, want %ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what, got, want);
}

static void WantTrue(const char *what, BOOL ok, LONG a, LONG b)
{
    Count(ok);
    Printf("%s %-56s (%ld, %ld)\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what, a, b);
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
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    Ortho();
}

/* A quad x0..x1, y0..y1 with s s0..s1 and t t0..t1. */
static void TQuad(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1, GLfloat s0, GLfloat t0, GLfloat s1, GLfloat t1)
{
    glBegin(GL_QUADS);
    glTexCoord2f(s0, t0); glVertex3f(x0, y0, 0.0f);
    glTexCoord2f(s1, t0); glVertex3f(x1, y0, 0.0f);
    glTexCoord2f(s1, t1); glVertex3f(x1, y1, 0.0f);
    glTexCoord2f(s0, t1); glVertex3f(x0, y1, 0.0f);
    glEnd();
}

static void Quad(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1)
{
    glBegin(GL_QUADS);
    glVertex3f(x0, y0, 0.0f);
    glVertex3f(x1, y0, 0.0f);
    glVertex3f(x1, y1, 0.0f);
    glVertex3f(x0, y1, 0.0f);
    glEnd();
}

static GLuint NewTex(GLenum minf, GLenum magf, GLenum wrap)
{
    GLuint t = 0;

    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint) minf);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint) magf);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (GLint) wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (GLint) wrap);
    return t;
}

/* ---- ext --------------------------------------------------------------- */

static void ExtCases(void)
{
    const char *ext = (const char *) glGetString(GL_EXTENSIONS);
    GLint i = 0;
    GLfloat f = 0.0f;
    GLuint t;

    WantInt("GL_ARB_texture_border_clamp in GL_EXTENSIONS",
            (LONG) (ext != NULL && strstr(ext, "GL_ARB_texture_border_clamp") != NULL), 1);
    WantInt("GL_EXT_texture_filter_anisotropic in GL_EXTENSIONS",
            (LONG) (ext != NULL && strstr(ext, "GL_EXT_texture_filter_anisotropic") != NULL), 1);
    ClearErrors();
    glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &i);
    WantInt("glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT)", (LONG) i, 16);
    WantInt("glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT): no error", (LONG) glGetError(), GL_NO_ERROR);
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &f);
    WantInt("glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT) x 100", (LONG) (f * 100.0f + 0.5f), 1600);
    WantInt("glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT): no error", (LONG) glGetError(), GL_NO_ERROR);

    t = NewTex(GL_LINEAR, GL_LINEAR, GL_REPEAT);
    {
        static GLubyte px[4] = { 255, 255, 255, 255 };
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    ClearErrors();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 0);
    WantInt("anisotropy 0 (glTexParameteri): GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, -4);
    WantInt("anisotropy -4 (glTexParameteri): GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 0.5f);
    WantInt("anisotropy 0.5 (glTexParameterf): GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 0.99f);
    WantInt("anisotropy 0.99 (glTexParameterf): GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1);
    WantInt("anisotropy 1 (glTexParameteri): no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 2);
    WantInt("anisotropy 2 (glTexParameteri): no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8.0f);
    WantInt("anisotropy 8.0 (glTexParameterf): no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16);
    WantInt("anisotropy 16 (glTexParameteri): no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1000);
    WantInt("anisotropy 1000 (taken as 16): no error", (LONG) glGetError(), GL_NO_ERROR);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    WantInt("GL_TEXTURE_WRAP_S GL_CLAMP_TO_BORDER: no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    WantInt("GL_TEXTURE_WRAP_T GL_CLAMP_TO_BORDER: no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x1234);
    WantInt("GL_TEXTURE_WRAP_S 0x1234: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    /* glTexParameterf(v) of the colour reaches glTexParameteri with one
     * value: GL's GL_INVALID_ENUM for a one-value colour */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, 1);
    WantInt("GL_TEXTURE_BORDER_COLOR, glTexParameteri: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, 1.0f);
    WantInt("GL_TEXTURE_BORDER_COLOR, glTexParameterf: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glDeleteTextures(1, &t);
    ClearErrors();
}

/* ---- border ------------------------------------------------------------ */

enum { F565, F565P, F4444, F4444P, F1555, F8888, FL8, FA8, FLA88, FI8, FBGRA, FNPOT, FUIF, NFMT };

static const char *const fmtname[NFMT] = {
    "RGB 565 (GL_RGB bytes)", "RGB 565 (packed 5_6_5)", "4444 (GL_RGBA bytes)", "4444 (packed 4_4_4_4)",
    "5551 (GL_RGB5_A1)", "8888 (GL_RGBA8)", "L8", "A8", "LA88", "I8 (GL_INTENSITY)", "BGRA (GL_EXT_bgra)",
    "40x24 RGBA", "256x256 RGB (UIF)"
};

/* the base format's alpha in the border, (0,0,0,0) given: 1 for RGB and L */
static const BOOL border_opaque[NFMT] = {
    TRUE, TRUE, FALSE, FALSE, FALSE, FALSE, TRUE, FALSE, FALSE, FALSE, FALSE, FALSE, TRUE
};

/* Level 0 of format f, w x h, every texel (0.8,0.4,0.2) alpha 0.6 -- L/I 0.6,
 * LA (0.8, alpha 0.5), A 0.6. Returns the texel colour drawn under
 * GL_MODULATE with white in rgb. */
static BOOL Upload(int f, GLsizei w, GLsizei h, float *rgb)
{
    GLubyte *p;
    UWORD *q;
    LONG n = (LONG) w * h, k;
    BOOL ok = TRUE;

    p = (GLubyte *) AllocVec((ULONG) n * 4, MEMF_ANY);
    if (p == NULL)
        return FALSE;
    q = (UWORD *) p;
    rgb[0] = 0.8f; rgb[1] = 0.4f; rgb[2] = 0.2f;
    for (k = 0; k < n; k++)
    {
        switch (f)
        {
        case F565: case FUIF:
            p[k * 3] = 204; p[k * 3 + 1] = 102; p[k * 3 + 2] = 51;
            break;
        case F565P:     /* R5G6B5 from the most significant bit */
            q[k] = (UWORD) ((25 << 11) | (25 << 5) | 6);
            break;
        case F4444P:    /* A4R4G4B4 from the most significant bit */
            q[k] = (UWORD) ((9 << 12) | (12 << 8) | (6 << 4) | 3);
            break;
        case FL8: case FI8:
            p[k] = 153;
            break;
        case FA8:
            p[k] = 153;
            break;
        case FLA88:
            p[k * 2] = 204; p[k * 2 + 1] = 128;
            break;
        case FBGRA:
            p[k * 4] = 51; p[k * 4 + 1] = 102; p[k * 4 + 2] = 204; p[k * 4 + 3] = 153;
            break;
        default:
            p[k * 4] = 204; p[k * 4 + 1] = 102; p[k * 4 + 2] = 51; p[k * 4 + 3] = 153;
            break;
        }
    }
    ClearErrors();
    switch (f)
    {
    case F565: case FUIF:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, p);
        break;
    case F565P:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, MGL_UNSIGNED_SHORT_5_6_5, p);
        rgb[0] = 25.0f / 31.0f; rgb[1] = 25.0f / 63.0f; rgb[2] = 6.0f / 31.0f;
        break;
    case F4444P:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, MGL_UNSIGNED_SHORT_4_4_4_4, p);
        break;
    case F4444: case FNPOT:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p);
        break;
    case F1555:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB5_A1, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p);
        break;
    case F8888:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p);
        break;
    case FL8:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, w, h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, p);
        rgb[0] = rgb[1] = rgb[2] = 0.6f;
        break;
    case FI8:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_INTENSITY, w, h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, p);
        rgb[0] = rgb[1] = rgb[2] = 0.6f;
        break;
    case FA8:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, w, h, 0, GL_ALPHA, GL_UNSIGNED_BYTE, p);
        rgb[0] = rgb[1] = rgb[2] = 1.0f;
        break;
    case FLA88:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE_ALPHA, w, h, 0, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, p);
        rgb[0] = rgb[1] = rgb[2] = 0.8f;
        break;
    case FBGRA:
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, p);
        break;
    }
    if (glGetError() != GL_NO_ERROR)
        ok = FALSE;
    FreeVec(p);
    return ok;
}

/* The ground the blended pass draws on. */
static const float ground[3] = { 0.25f, 0.5f, 0.75f };

static void BorderFormat(int f)
{
    GLuint t;
    GLsizei w = 8, h = 8;
    float rgb[3], br;
    char what[96];

    if (f == FNPOT) { w = 40; h = 24; }
    if (f == FUIF)  { w = 256; h = 256; }
    Reset();
    t = NewTex(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_BORDER);
    if (!Upload(f, w, h, rgb))
    {
        sprintf(what, "%s: upload", fmtname[f]);
        WantInt(what, 0, 1);
        glDeleteTextures(1, &t);
        return;
    }

    /* the colour: unblended, GL_MODULATE with white -- s -1..2 over x 0..96,
     * t 0.25..0.75: x 8 is s -0.73, x 48 s 0.5, x 88 s 1.77 */
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 96.0f, 32.0f, -1.0f, 0.25f, 2.0f, 0.75f);
    Show();
    br = (f == FA8) ? 1.0f : 0.0f;
    sprintf(what, "%s: inside", fmtname[f]);
    Want(what, 48, 16, rgb[0], rgb[1], rgb[2]);
    sprintf(what, "%s: border s<0, colour", fmtname[f]);
    Want(what, 8, 16, br, br, br);
    sprintf(what, "%s: border s>1, colour", fmtname[f]);
    Want(what, 88, 16, br, br, br);

    /* the alpha: blended over the ground */
    Begin();
    glDisable(GL_TEXTURE_2D);
    glColor4f(ground[0], ground[1], ground[2], 1.0f);
    Quad(0.0f, 0.0f, 96.0f, 32.0f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    TQuad(0.0f, 0.0f, 96.0f, 32.0f, -1.0f, 0.25f, 2.0f, 0.75f);
    glDisable(GL_BLEND);
    Show();
    sprintf(what, "%s: border alpha %s", fmtname[f], border_opaque[f] ? "1 (black)" : "0 (ground)");
    if (border_opaque[f])
        Want(what, 8, 16, 0.0f, 0.0f, 0.0f);
    else
        Want(what, 8, 16, ground[0], ground[1], ground[2]);
    glDeleteTextures(1, &t);
    Reset();
}

static void BorderCases(void)
{
    const char *ext = (const char *) glGetString(GL_EXTENSIONS);
    int f;

    for (f = 0; f < NFMT; f++)
    {
        if (f == FBGRA && (ext == NULL || strstr(ext, "GL_EXT_bgra") == NULL))
        {
            Printf("SKIP %s: no GL_EXT_bgra\n", (LONG) fmtname[f]);
            continue;
        }
        BorderFormat(f);
    }
}

/* ---- edge -------------------------------------------------------------- */

/* 8 x 8 RGBA8, left half red, right half green (GLBench's) */
static void Halves(void)
{
    static GLubyte p[8 * 8 * 4];
    int x, y;

    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++)
        {
            GLubyte *q = p + (y * 8 + x) * 4;

            q[0] = (GLubyte) ((x < 4) ? 255 : 0);
            q[1] = (GLubyte) ((x < 4) ? 0 : 255);
            q[2] = 0;
            q[3] = 255;
        }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, p);
}

static void EdgeDraw(GLenum wrap)
{
    GLuint t;

    Reset();
    t = NewTex(GL_LINEAR, GL_LINEAR, wrap);
    Halves();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    /* 8 texels on 32 pixels: s -1..2 over 96, t 0.25..0.75 */
    TQuad(0.0f, 0.0f, 96.0f, 32.0f, -1.0f, 0.25f, 2.0f, 0.75f);
    Show();
    glDeleteTextures(1, &t);
}

static void EdgeCases(void)
{
    GLuint t;

    EdgeDraw(GL_CLAMP_TO_EDGE);
    Want("GL_CLAMP_TO_EDGE: s 1.77 is the edge texel (green)", 88, 16, 0.0f, 1.0f, 0.0f);
    Want("GL_CLAMP_TO_EDGE: s -0.73 is the edge texel (red)", 8, 16, 1.0f, 0.0f, 0.0f);
    Want("GL_CLAMP_TO_EDGE: s 1.016, x 64, still green", 64, 16, 0.0f, 1.0f, 0.0f);

    EdgeDraw(GL_CLAMP);
    Want("GL_CLAMP (minigl: the edge): s 1.77 green", 88, 16, 0.0f, 1.0f, 0.0f);

    EdgeDraw(GL_CLAMP_TO_BORDER);
    Want("GL_CLAMP_TO_BORDER: s 1.77 is the border (black)", 88, 16, 0.0f, 0.0f, 0.0f);
    Want("GL_CLAMP_TO_BORDER: s -0.73 is the border (black)", 8, 16, 0.0f, 0.0f, 0.0f);
    Want("GL_CLAMP_TO_BORDER: s 0.24 the red half", 40, 16, 1.0f, 0.0f, 0.0f);
    Want("GL_CLAMP_TO_BORDER: s 0.77 the green half", 56, 16, 0.0f, 1.0f, 0.0f);
    /* pixel 64's centre is s 1.0156, u 8.125: 0.375 of texel 7, 0.625 border */
    WantTol("GL_CLAMP_TO_BORDER: s 1.016 blends 3/8 green", 64, 16, 0.0f, 0.375f, 0.0f, 16);

    /* s on the border, t repeating: t 0..3 over y 0..96 */
    Reset();
    t = NewTex(GL_NEAREST, GL_NEAREST, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    Halves();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 96.0f, 96.0f, -1.0f, 0.0f, 2.0f, 3.0f);
    Show();
    Want("S border, T repeat: t 2.5, s 0.24 red", 40, 80, 1.0f, 0.0f, 0.0f);
    Want("S border, T repeat: t 2.5, s 1.77 border", 88, 80, 0.0f, 0.0f, 0.0f);
    glDeleteTextures(1, &t);

    /* and the other way round */
    Reset();
    t = NewTex(GL_NEAREST, GL_NEAREST, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    Halves();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 96.0f, 96.0f, -1.0f, -1.0f, 2.0f, 2.0f);
    Show();
    Want("T border, S repeat: t 0.5, s 1.77 (repeat) green", 88, 48, 0.0f, 1.0f, 0.0f);
    Want("T border, S repeat: t 1.77, s 1.77 border", 88, 88, 0.0f, 0.0f, 0.0f);
    Want("T border, S repeat: t -0.73 border", 40, 8, 0.0f, 0.0f, 0.0f);
    glDeleteTextures(1, &t);
    Reset();
}

/* ---- aniso ------------------------------------------------------------- */

/* A 64 x 64 chain, level n (0..6) red 36 n, green 255 - 36 n, blue 128:
 * trilinear between levels n and n+1 at fraction f gives red 36 (n + f). */
static GLuint LevelTex(void)
{
    static GLubyte px[64 * 64 * 4];
    GLuint t;
    int l, s, k;

    t = NewTex(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    for (l = 0, s = 64; s >= 1; l++, s /= 2)
    {
        for (k = 0; k < s * s; k++)
        {
            px[k * 4] = (GLubyte) (36 * l);
            px[k * 4 + 1] = (GLubyte) (255 - 36 * l);
            px[k * 4 + 2] = 128;
            px[k * 4 + 3] = 255;
        }
        glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, s, s, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    return t;
}

/* The level read back at (x, y), x 100. */
static LONG Level100(LONG x, LONG y)
{
    LONG got[3];

    Got(x, y, got);
    return (got[0] * 100 + 18) / 36;
}

/* Squeezed: x 0..64 with s 0..2 (2 texels a pixel across), y 0..16 with
 * t 0..4 (16 a pixel down): lambda 4, the ratio 8. */
static void SqueezeDraw(void)
{
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 64.0f, 16.0f, 0.0f, 0.0f, 2.0f, 4.0f);
    Show();
}

/* GLBench's floor: identity matrices, the top edge at w 8, s and t 0..4. */
static void FloorDraw(void)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glEnable(GL_TEXTURE_2D);
    Begin();
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex4f(-1.0f, -1.0f, 0.0f, 1.0f);
    glTexCoord2f(4.0f, 0.0f); glVertex4f(1.0f, -1.0f, 0.0f, 1.0f);
    glTexCoord2f(4.0f, 4.0f); glVertex4f(8.0f, 8.0f, 0.0f, 8.0f);
    glTexCoord2f(0.0f, 4.0f); glVertex4f(-8.0f, 8.0f, 0.0f, 8.0f);
    glEnd();
    Show();
    Ortho();
}

static void AnisoCases(void)
{
    static const LONG an[5] = { 1, 2, 4, 8, 16 };
    static const LONG want[5] = { 400, 300, 200, 100, 100 };
    LONG lv[5], fresh[3], one[3], iso, ani, i;
    GLuint t;
    char what[96];

    Reset();
    t = LevelTex();

    /* a texture never given an anisotropy against one given 1 */
    SqueezeDraw();
    Got(32, 8, fresh);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1);
    SqueezeDraw();
    Got(32, 8, one);
    WantTrue("anisotropy 1 draws what an unset texture draws",
             (BOOL) (fresh[0] == one[0] && fresh[1] == one[1] && fresh[2] == one[2]),
             (fresh[0] << 16) | (fresh[1] << 8) | fresh[2], (one[0] << 16) | (one[1] << 8) | one[2]);

    for (i = 0; i < 5; i++)
    {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, (GLint) an[i]);
        SqueezeDraw();
        lv[i] = Level100(32, 8);
        sprintf(what, "squeezed 2:16, anisotropy %ld: level x 100", (long) an[i]);
        /* the exact level is the TMU's formula; within 3/4 of a level */
        WantTrue(what, (BOOL) (Diff(lv[i], want[i]) <= 75), lv[i], want[i]);
    }
    WantTrue("squeezed: anisotropy 16 at least 1.5 levels below 1", (BOOL) (lv[4] <= lv[0] - 150), lv[4], lv[0]);
    WantTrue("squeezed: no anisotropy step goes up a level", (BOOL) (lv[1] <= lv[0] + 10 && lv[2] <= lv[1] + 10
             && lv[3] <= lv[2] + 10 && lv[4] <= lv[3] + 10), lv[3], lv[4]);

    /* a square, lambda 1, the same either way */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 32.0f, 32.0f, 0.0f, 0.0f, 1.0f, 1.0f);
    Show();
    iso = Level100(16, 16);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16);
    Begin();
    TQuad(0.0f, 0.0f, 32.0f, 32.0f, 0.0f, 0.0f, 1.0f, 1.0f);
    Show();
    ani = Level100(16, 16);
    WantTrue("square, lambda 1, anisotropy 1: level 1 x 100", (BOOL) (Diff(iso, 100) <= 25), iso, 100);
    WantTrue("square, lambda 1, anisotropy 16: level 1 x 100", (BOOL) (Diff(ani, 100) <= 25), ani, 100);

    /* one frame, one texture, two anisotropies: the second draw must not
     * reuse the first one's sampler record (draw.c's texture-state cache) */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 64.0f, 16.0f, 0.0f, 0.0f, 2.0f, 4.0f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16);
    TQuad(64.0f, 0.0f, 128.0f, 16.0f, 0.0f, 0.0f, 2.0f, 4.0f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1);
    TQuad(0.0f, 32.0f, 64.0f, 48.0f, 0.0f, 0.0f, 2.0f, 4.0f);
    Show();
    WantTrue("one frame: anisotropy 1, then 16: the second lower",
             (BOOL) (Level100(96, 8) <= Level100(32, 8) - 150), Level100(96, 8), Level100(32, 8));
    WantTrue("one frame: back to 1: the first level again",
             (BOOL) (Diff(Level100(32, 40), Level100(32, 8)) <= 5), Level100(32, 40), Level100(32, 8));

    /* the floor: near the horizon (row 4) the footprint is long down the
     * screen, about 5:1 -- a lower level with anisotropy */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1);
    FloorDraw();
    iso = Level100(64, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16);
    FloorDraw();
    ani = Level100(64, 4);
    WantTrue("floor row 4: anisotropy 16 a level or more below 1", (BOOL) (ani <= iso - 100), ani, iso);
    /* at row 33 the footprint is NEARLY square, 2 texels a pixel across and
     * ~1.995 down: lambda 1. With anisotropy the EXT spec's own formula,
     * N = ceil(Pmax / Pmin) samples and lambda' = log2(Pmax / N), already
     * takes N = 2 for a ratio of 1.0025: up to a level lower, never higher
     * (the V3D measured level 0 here, and level 1 on the exact square
     * above). */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 1);
    FloorDraw();
    iso = Level100(64, 33);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16);
    FloorDraw();
    ani = Level100(64, 33);
    WantTrue("floor row 33 (square): level 1 x 100, anisotropy 1", (BOOL) (Diff(iso, 100) <= 25), iso, 100);
    WantTrue("floor row 33 (near square): anisotropy 16 at most a level lower", (BOOL) (ani <= iso + 15 && ani >= iso - 115), ani, iso);

    WantInt("aniso: no GL error", (LONG) glGetError(), GL_NO_ERROR);
    glDeleteTextures(1, &t);
    Reset();
}

/* ---- glbench ----------------------------------------------------------- */

static void GLBenchCases(void)
{
    static const float lev[7][3] = {
        { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f },
        { 1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }
    };
    static GLubyte px[64 * 64 * 3];
    GLfloat mx = 1.0f;
    GLuint t;
    int l, s, k;

    /* tex.wrap.border: 8 x 8 halves, GL_LINEAR, GL_REPLACE, a 64 x 64 quad
     * with s -1..2: x 26 (s 0.24) red, x 47 (s 1.23) the border */
    Reset();
    t = NewTex(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_BORDER);
    Halves();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 64.0f, 64.0f, -1.0f, 0.5f, 2.0f, 0.5f);
    Show();
    Want("GLBench tex.wrap.border: (26,32) red", 26, 32, 1.0f, 0.0f, 0.0f);
    Want("GLBench tex.wrap.border: (47,32) the border, black", 47, 32, 0.0f, 0.0f, 0.0f);
    glDeleteTextures(1, &t);

    /* tex.aniso.8x.565: the maximum at least 8, a GL_RGB chain, level n
     * GLBench's colour n, GL_LINEAR_MIPMAP_LINEAR, anisotropy 8; 64 texels on
     * 32 pixels is level 1, green, within 24 */
    Reset();
    ClearErrors();
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &mx);
    WantTrue("GLBench tex.aniso.8x: maximum 8 or more, no error",
             (BOOL) (glGetError() == GL_NO_ERROR && mx >= 8.0f), (LONG) mx, 8);
    t = NewTex(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (l = 0, s = 64; s >= 1; l++, s /= 2)
    {
        for (k = 0; k < s * s; k++)
        {
            px[k * 3] = (GLubyte) (lev[l < 7 ? l : 6][0] * 255.0f);
            px[k * 3 + 1] = (GLubyte) (lev[l < 7 ? l : 6][1] * 255.0f);
            px[k * 3 + 2] = (GLubyte) (lev[l < 7 ? l : 6][2] * 255.0f);
        }
        glTexImage2D(GL_TEXTURE_2D, l, GL_RGB, s, s, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 32.0f, 32.0f, 0.0f, 0.0f, 1.0f, 1.0f);
    TQuad(32.0f, 0.0f, 57.6f, 25.6f, 0.0f, 0.0f, 1.0f, 1.0f);
    Show();
    WantTol("GLBench tex.aniso.8x.565: (16,16) level 1, green", 16, 16, 0.0f, 1.0f, 0.0f, 24);
    WantInt("glbench: no GL error", (LONG) glGetError(), GL_NO_ERROR);
    glDeleteTextures(1, &t);
    Reset();
}


/* ---- colour (31.x dispatch SDK only) ------------------------------------ */

#ifdef glGetTexParameterfv
/* A border colour of its own through glTexParameterfv/iv, which a library
 * program reaches only with the 31.x header's slots 233-236 (whose header
 * defines glGetTexParameterfv, hence the #ifdef): Mesa's piglit
 * colour (0.1, 0.9, 0.5, 0.8), converted like a texel of each base format,
 * then GL_MODULATE with white and blended over the ground. */
static void ColourFormat(int f)
{
    static const GLfloat col[4] = { 0.1f, 0.9f, 0.5f, 0.8f };
    GLuint t;
    float rgb[3], c[4], back[4];
    char what[96];
    int k;

    Reset();
    t = NewTex(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_BORDER);
    if (!Upload(f, 8, 8, rgb))
    {
        sprintf(what, "%s: upload", fmtname[f]);
        WantInt(what, 0, 1);
        glDeleteTextures(1, &t);
        return;
    }
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, col);
    sprintf(what, "%s: glTexParameterfv border colour", fmtname[f]);
    WantInt(what, (LONG) glGetError(), GL_NO_ERROR);
    for (k = 0; k < 4; k++)
        back[k] = -1.0f;
    glGetTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, back);
    sprintf(what, "%s: glGetTexParameterfv border x 1000", fmtname[f]);
    WantTrue(what, (BOOL) (back[0] > 0.095f && back[0] < 0.105f && back[1] > 0.895f && back[1] < 0.905f &&
                           back[2] > 0.495f && back[2] < 0.505f && back[3] > 0.795f && back[3] < 0.805f),
             (LONG) (back[0] * 1000.0f), (LONG) (back[3] * 1000.0f));

    /* the converted colour (GL 1.3 table 3.15: L = R, I = R, A only alpha;
     * this driver's alpha texels are white) */
    c[0] = col[0]; c[1] = col[1]; c[2] = col[2]; c[3] = col[3];
    if (f == FL8 || f == FLA88 || f == FI8)
        c[1] = c[2] = c[0];
    if (f == FA8)
        c[0] = c[1] = c[2] = 1.0f;
    if (f == FI8)
        c[3] = c[0];
    if (border_opaque[f])               /* no alpha of its own: 1 */
        c[3] = 1.0f;

    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 96.0f, 32.0f, -1.0f, 0.25f, 2.0f, 0.75f);
    Show();
    sprintf(what, "%s: own border, colour", fmtname[f]);
    Want(what, 88, 16, c[0], c[1], c[2]);

    Begin();
    glDisable(GL_TEXTURE_2D);
    glColor4f(ground[0], ground[1], ground[2], 1.0f);
    Quad(0.0f, 0.0f, 96.0f, 32.0f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    TQuad(0.0f, 0.0f, 96.0f, 32.0f, -1.0f, 0.25f, 2.0f, 0.75f);
    glDisable(GL_BLEND);
    Show();
    sprintf(what, "%s: own border, alpha %d%% over the ground", fmtname[f], (int) (c[3] * 100.0f + 0.5f));
    Want(what, 88, 16, c[0] * c[3] + ground[0] * (1.0f - c[3]), c[1] * c[3] + ground[1] * (1.0f - c[3]),
         c[2] * c[3] + ground[2] * (1.0f - c[3]));
    glDeleteTextures(1, &t);
    Reset();
}

static void ColourCases(void)
{
    static const GLint red[4] = { 0x7FFFFFFF, 0, 0, 0x7FFFFFFF };
    static const int fmts[6] = { F8888, F565, FL8, FLA88, FI8, FA8 };
    GLuint t;
    GLint v[4];
    float rgb[3];
    int i;

    for (i = 0; i < 6; i++)
        ColourFormat(fmts[i]);

    /* glTexParameteriv: GL's integer colour, 2^31-1 = 1.0 */
    Reset();
    t = NewTex(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_BORDER);
    Upload(F8888, 8, 8, rgb);
    glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, red);
    WantInt("glTexParameteriv border colour", (LONG) glGetError(), GL_NO_ERROR);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TQuad(0.0f, 0.0f, 96.0f, 32.0f, -1.0f, 0.25f, 2.0f, 0.75f);
    Show();
    Want("glTexParameteriv: the border red", 88, 16, 1.0f, 0.0f, 0.0f);

    /* the queries through the dispatch */
    v[0] = 0;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, v);
    WantInt("glGetTexParameteriv GL_TEXTURE_WRAP_S", (LONG) v[0], GL_CLAMP_TO_BORDER);
    v[0] = 0;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, v);
    WantInt("glGetTexParameteriv GL_TEXTURE_MAG_FILTER", (LONG) v[0], GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8);
    v[0] = 0;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, v);
    WantInt("glGetTexParameteriv anisotropy", (LONG) v[0], 8);
    WantInt("colour: no GL error", (LONG) glGetError(), GL_NO_ERROR);
    glDeleteTextures(1, &t);
    Reset();
}
#endif

static void Run(void)
{
    if (Selected("ext"))
        ExtCases();
    if (Selected("border"))
        BorderCases();
    if (Selected("edge"))
        EdgeCases();
    if (Selected("aniso"))
        AnisoCases();
    if (Selected("glbench"))
        GLBenchCases();
#ifdef glGetTexParameterfv
    if (Selected("colour"))
        ColourCases();
#endif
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
                            P96SA_Depth, 32, P96SA_Title, (ULONG) "BorderTest", TAG_DONE)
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
        Printf("BorderTest: no context\n");
        goto out;
    }
    ctx = TRUE;
    Printf("BorderTest: GL_RENDERER %s\n", (LONG) glGetString(GL_RENDERER));
    Ortho();
    Run();
    mglDeleteContext();
    ctx = FALSE;
    Printf("BorderTest: %ld passed, %ld failed\n", passed, failed);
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
