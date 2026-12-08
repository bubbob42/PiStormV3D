/*
 * BGRATest -- GL_EXT_bgra and GL 1.2's packed 32-bit texel types on minigl:
 * a 2x2 texture (red, green, blue, and a half-alpha mix) uploaded as GL_BGRA
 * bytes, GL_BGRA with GL_UNSIGNED_INT_8_8_8_8 and _REV, GL_RGBA with both,
 * and GL_BGR bytes, through glTexImage2D and glTexSubImage2D; each drawn and
 * read back; the packed types again under GL_UNPACK_SWAP_BYTES, and GL_BGRA
 * as floats. Then glReadPixels with GL_BGRA and GL_BGR, two refused
 * combinations, and GL_SGIS_texture_lod's level and LOD clamps on a 64 x 64
 * chain (level 0 a one-texel checker, the others one colour each). A bitmap context on a 128 x 128 bitmap, friend of an 800 x 600
 * 32-bit P96 screen.
 *
 * Usage: BGRATest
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

const char ver[] = "$VER: BGRATest 1.2 (8.12.2026)";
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
#ifndef GL_BGRA
#define GL_BGR                      0x80E0
#define GL_BGRA                     0x80E1
#define GL_UNSIGNED_INT_8_8_8_8     0x8035
#define GL_UNSIGNED_INT_8_8_8_8_REV 0x8367
#endif
#ifndef GL_TEXTURE_MIN_LOD
#define GL_TEXTURE_MIN_LOD          0x813A
#define GL_TEXTURE_MAX_LOD          0x813B
#define GL_TEXTURE_BASE_LEVEL       0x813C
#define GL_TEXTURE_MAX_LEVEL        0x813D
#endif
#ifndef GL_UNPACK_SWAP_BYTES
#define GL_UNPACK_SWAP_BYTES        0x0CF0
#endif

/* One 2x2 texture, texels red, green, blue, and (0.5,0.25,0.75) with alpha
 * 0.5, given in `format`/`type`; drawn 1:1 enlarged (each texel 32x32) with
 * GL_NEAREST and GL_REPLACE; each quadrant read back. */
static const GLubyte want[4][4] = {
    { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 }, { 128, 64, 192, 128 }
};

static void Pack(GLubyte *d, int k, GLenum format, GLenum type)
{
    const GLubyte *c = want[k];

    if (format == GL_BGR)
    {
        d[0] = c[2]; d[1] = c[1]; d[2] = c[0];
    }
    else if (format == GL_BGRA && type == GL_UNSIGNED_INT_8_8_8_8_REV)
    {   /* the GLuint A<<24|R<<16|G<<8|B, big-endian: A,R,G,B */
        d[0] = c[3]; d[1] = c[0]; d[2] = c[1]; d[3] = c[2];
    }
    else if (format == GL_BGRA)
    {   /* bytes, or 8_8_8_8: B,G,R,A */
        d[0] = c[2]; d[1] = c[1]; d[2] = c[0]; d[3] = c[3];
    }
    else if (type == GL_UNSIGNED_INT_8_8_8_8_REV)
    {   /* GL_RGBA: A<<24|B<<16|G<<8|R -> A,B,G,R */
        d[0] = c[3]; d[1] = c[2]; d[2] = c[1]; d[3] = c[0];
    }
    else
    {   /* GL_RGBA bytes or 8_8_8_8: R,G,B,A */
        d[0] = c[0]; d[1] = c[1]; d[2] = c[2]; d[3] = c[3];
    }
}

/* swap: the texels packed as the other 8-8-8-8 type, uploaded as `type`
 * under GL_UNPACK_SWAP_BYTES, which reverses each GLuint's bytes. */
static void CaseS(const char *name, GLenum format, GLenum type, int sub, int swap)
{
    GLubyte tex[2 * 2 * 4];
    int k, bpp = (format == GL_BGR) ? 3 : 4;
    GLenum ptype = type;
    GLuint t;
    char what[64];

    if (swap)
        ptype = (type == GL_UNSIGNED_INT_8_8_8_8) ? GL_UNSIGNED_INT_8_8_8_8_REV : GL_UNSIGNED_INT_8_8_8_8;
    for (k = 0; k < 4; k++)
        Pack(tex + k * bpp, k, format, ptype);
    Reset();
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_SWAP_BYTES, swap ? GL_TRUE : GL_FALSE);
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    ClearErrors();
    if (!sub)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, format, type, tex);
    else
    {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 2, 2, format, type, tex);
    }
    glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_FALSE);
    sprintf(what, "%s: no GL error", name);
    WantInt(what, (LONG) glGetError(), GL_NO_ERROR);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(0.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f(64.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f(64.0f, 64.0f, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(0.0f, 64.0f, 0.0f);
    glEnd();
    Show();
    for (k = 0; k < 4; k++)
    {
        sprintf(what, "%s: texel %d", name, k);
        Want(what, (k & 1) * 32 + 16, (k >> 1) * 32 + 16, want[k][0] / 255.0f, want[k][1] / 255.0f, want[k][2] / 255.0f);
    }
    glDeleteTextures(1, &t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    Reset();
}

static void Case(const char *name, GLenum format, GLenum type, int sub)
{
    CaseS(name, format, type, sub, 0);
}

/* The same texture as GL_BGRA floats: converted to bytes, then uploaded as
 * GL_BGRA bytes. */
static void FloatCase(void)
{
    GLfloat tex[2 * 2 * 4];
    GLuint t;
    int k;
    char what[64];

    for (k = 0; k < 4; k++)
    {
        tex[k * 4 + 0] = want[k][2] / 255.0f;
        tex[k * 4 + 1] = want[k][1] / 255.0f;
        tex[k * 4 + 2] = want[k][0] / 255.0f;
        tex[k * 4 + 3] = want[k][3] / 255.0f;
    }
    Reset();
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    ClearErrors();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_BGRA, GL_FLOAT, tex);
    WantInt("BGRA floats: no GL error", (LONG) glGetError(), GL_NO_ERROR);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(0.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f(64.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f(64.0f, 64.0f, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(0.0f, 64.0f, 0.0f);
    glEnd();
    Show();
    for (k = 0; k < 4; k++)
    {
        sprintf(what, "BGRA floats: texel %d", k);
        Want(what, (k & 1) * 32 + 16, (k >> 1) * 32 + 16, want[k][0] / 255.0f, want[k][1] / 255.0f, want[k][2] / 255.0f);
    }
    glDeleteTextures(1, &t);
    Reset();
}

/* --- GL_SGIS_texture_lod: a 64 x 64 chain, level 0 a one-texel black and
 * white checker, levels 1-6 red, green, blue, yellow, cyan, magenta. */
static const GLubyte lodcol[7][3] = {
    { 0, 0, 0 }, { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 255, 255, 0 }, { 0, 255, 255 }, { 255, 0, 255 }
};

static GLuint LodTex(void)
{
    static GLubyte px[64 * 64 * 4];
    GLuint t;
    int l, s, x, y, i;

    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    for (l = 0, s = 64; s >= 1; l++, s /= 2)
    {
        for (y = 0; y < s; y++)
            for (x = 0; x < s; x++)
            {
                i = (y * s + x) * 4;
                if (l == 0)
                    px[i] = px[i + 1] = px[i + 2] = (GLubyte) (((x ^ y) & 1) ? 255 : 0);
                else
                {
                    px[i] = lodcol[l][0];
                    px[i + 1] = lodcol[l][1];
                    px[i + 2] = lodcol[l][2];
                }
                px[i + 3] = 255;
            }
        glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, s, s, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    return t;
}

/* The chain drawn at (0,0) as a side x side quad: 64 is lambda 0, 16 is 2. */
static void LodDraw(int side)
{
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(0.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f((GLfloat) side, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f((GLfloat) side, (GLfloat) side, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(0.0f, (GLfloat) side, 0.0f);
    glEnd();
    Show();
}

/* A pixel of level 0 point-sampled: black or white, never the grey a
 * bilinear sample of the checker gives. */
static void WantPure(const char *what, LONG x, LONG y)
{
    ULONG px = ReadRGB(&rp, x, y);
    LONG r = (LONG) ((px >> 16) & 0xff), g = (LONG) ((px >> 8) & 0xff), b = (LONG) (px & 0xff);
    BOOL ok = (BOOL) (Diff(r, g) <= tol && Diff(g, b) <= tol && (r <= tol || r >= 255 - tol));

    Count(ok);
    Printf("%s %-52s got %3ld %3ld %3ld  want 0 or 255\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what, r, g, b);
}

static void LodCases(void)
{
    GLuint t;

    Reset();
    t = LodTex();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ClearErrors();

    /* the chain as it is: lambda 2 is level 2 */
    LodDraw(16);
    Want("lod: 16x16, lambda 2: level 2 (green)", 8, 8, 0.0f, 1.0f, 0.0f);

    /* GL_TEXTURE_MAX_LEVEL 0: still minified, so GL_NEAREST from level 0,
     * not the GL_LINEAR mag filter */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    LodDraw(16);
    WantPure("lod: MAX_LEVEL 0, minified: level 0 point-sampled", 5, 5);
    WantPure("lod: MAX_LEVEL 0, minified: level 0 point-sampled", 10, 6);

    /* MAX_LEVEL 1, MIN_LOD 3: lambda 3, but no level past 1 */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_LOD, 3);
    LodDraw(64);
    Want("lod: MAX_LEVEL 1, MIN_LOD 3: level 1 (red)", 32, 32, 1.0f, 0.0f, 0.0f);

    /* MAX_LEVEL back, MIN_LOD 3: level 3 */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1000);
    LodDraw(64);
    Want("lod: MIN_LOD 3: level 3 (blue)", 32, 32, 0.0f, 0.0f, 1.0f);

    /* MIN_LOD 0, MAX_LOD 1, lambda 2: level 1 */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_LOD, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LOD, 1);
    LodDraw(16);
    Want("lod: MAX_LOD 1, lambda 2: level 1 (red)", 8, 8, 1.0f, 0.0f, 0.0f);

    /* BASE_LEVEL 2, drawn at level 2's own size: GL takes lambda from the
     * base level, so 0 -- level 2 itself (from level 0's size it would be
     * 2, and level 4 yellow) */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LOD, 1000);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 2);
    LodDraw(16);
    Want("lod: BASE_LEVEL 2, drawn at its size: level 2 (green)", 8, 8, 0.0f, 1.0f, 0.0f);

    WantInt("lod: no GL error", (LONG) glGetError(), GL_NO_ERROR);
    glDeleteTextures(1, &t);
    Reset();
}

/* glReadPixels with GL_BGRA and GL_BGR: the quadrants drawn in the four colours. */
static void ReadCase(void)
{
    GLubyte px[4];
    int k;
    char what[64];

    Reset();
    Begin();
    for (k = 0; k < 4; k++)
    {
        GLfloat x = (GLfloat) ((k & 1) * 32), y = (GLfloat) ((k >> 1) * 32);

        glColor4f(want[k][0] / 255.0f, want[k][1] / 255.0f, want[k][2] / 255.0f, 1.0f);
        glBegin(GL_QUADS);
        glVertex3f(x, y, 0.0f); glVertex3f(x + 32.0f, y, 0.0f);
        glVertex3f(x + 32.0f, y + 32.0f, 0.0f); glVertex3f(x, y + 32.0f, 0.0f);
        glEnd();
    }
    Show();
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    for (k = 0; k < 4; k++)
    {
        int wx = (k & 1) * 32 + 16, wy = (k >> 1) * 32 + 16;

        ClearErrors();
        glReadPixels(wx, S - 1 - wy, 1, 1, GL_BGRA, GL_UNSIGNED_BYTE, px);
        sprintf(what, "glReadPixels GL_BGRA quadrant %d: B,G,R", k);
        WantInt(what, (LONG) ((px[0] << 16) | (px[1] << 8) | px[2]),
                (LONG) ((want[k][2] << 16) | (want[k][1] << 8) | want[k][0]));
        glReadPixels(wx, S - 1 - wy, 1, 1, GL_BGR, GL_UNSIGNED_BYTE, px);
        sprintf(what, "glReadPixels GL_BGR quadrant %d: B,G,R", k);
        WantInt(what, (LONG) ((px[0] << 16) | (px[1] << 8) | px[2]),
                (LONG) ((want[k][2] << 16) | (want[k][1] << 8) | want[k][0]));
    }
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
}

static void Run(void)
{
    const char *ext = (const char *) glGetString(GL_EXTENSIONS);

    WantInt("GL_EXT_bgra in GL_EXTENSIONS", (LONG) (ext != NULL && strstr(ext, "GL_EXT_bgra") != NULL), 1);
    Case("BGRA bytes", GL_BGRA, GL_UNSIGNED_BYTE, 0);
    Case("BGRA 8_8_8_8", GL_BGRA, GL_UNSIGNED_INT_8_8_8_8, 0);
    Case("BGRA 8_8_8_8_REV", GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, 0);
    Case("RGBA 8_8_8_8", GL_RGBA, GL_UNSIGNED_INT_8_8_8_8, 0);
    Case("RGBA 8_8_8_8_REV", GL_RGBA, GL_UNSIGNED_INT_8_8_8_8_REV, 0);
    Case("BGR bytes", GL_BGR, GL_UNSIGNED_BYTE, 0);
    Case("BGRA 8_8_8_8_REV, TexSubImage", GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, 1);
    Case("BGR, TexSubImage", GL_BGR, GL_UNSIGNED_BYTE, 1);
    CaseS("RGBA 8_8_8_8, swapped", GL_RGBA, GL_UNSIGNED_INT_8_8_8_8, 0, 1);
    CaseS("BGRA 8_8_8_8_REV, swapped, TexSubImage", GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, 1, 1);
    FloatCase();
    ClearErrors();
    {
        GLubyte one[4] = { 0, 0, 0, 0 };
        GLuint t;

        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        /* Not BGRA with MiniGL's own packed 16-bit types: those take their
         * format from the type and ignore `format` (MiniGL's rule, kept by
         * minigl.library 31.0), so that is no error. */
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_BGR, GL_UNSIGNED_INT_8_8_8_8_REV, one);
        WantInt("BGR with a packed 8-8-8-8 type: GL_INVALID_OPERATION", (LONG) glGetError(), GL_INVALID_OPERATION);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGB, GL_UNSIGNED_INT_8_8_8_8, one);
        WantInt("RGB with a packed 8-8-8-8 type: GL_INVALID_OPERATION", (LONG) glGetError(), GL_INVALID_OPERATION);
        glDeleteTextures(1, &t);
    }
    ReadCase();
    LodCases();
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
                            P96SA_Depth, 32, P96SA_Title, (ULONG) "BGRATest", TAG_DONE)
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
        Printf("BGRATest: no context\n");
        goto out;
    }
    ctx = TRUE;
    Printf("BGRATest: GL_RENDERER %s\n", (LONG) glGetString(GL_RENDERER));
    Ortho();
    Run();
    mglDeleteContext();
    ctx = FALSE;
    Printf("BGRATest: %ld passed, %ld failed\n", passed, failed);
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
