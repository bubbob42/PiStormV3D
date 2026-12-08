/*
 * UnitsTest -- four texture units and GL_ARB_texture_env_combine / _dot3 /
 * _crossbar on minigl 31.x (the extended draw: shaders generated for the
 * texture state). A bitmap context on a 128 x 128 bitmap, friend of an
 * 800 x 600 32-bit P96 screen; every check reads pixels back and prints
 * PASS or FAIL with what it got and what it wanted.
 *
 *   ext      the three names in GL_EXTENSIONS; GL_MAX_TEXTURE_UNITS_ARB 4;
 *            GL_ACTIVE_TEXTURE_ARB / GL_CLIENT_ACTIVE_TEXTURE_ARB after units 2
 *            and 3 are made active; glIsEnabled(GL_TEXTURE_2D) and
 *            GL_TEXTURE_COORD_ARRAY on units 2 and 3; unit 4 refused by
 *            glActiveTextureARB, glClientActiveTextureARB, glMultiTexCoord2fARB;
 *            every GL_COMBINE parameter refusing what GL refuses
 *            (GL_INVALID_ENUM, GL_INVALID_VALUE for a scale)
 *   units    three and four units GL_MODULATE as GLBench's tex.units.3/4 draw
 *            them; four distinct colours; unit 2 alone; units 0 and 3; each
 *            unit's own coordinates (a black|white texture sampled by the
 *            coordinate of its unit only, and glMultiTexCoord2fARB changing
 *            between the vertices of a block); GL_FLAT; GL_FLAT with a colour
 *            a vertex on units 0, 1 and 2 (and on units 0 and 1 with
 *            GL_COMBINE): each triangle of a block, of a strip and of an array
 *            draw, and each quad, in its provoking vertex's colour; GL_REPLACE,
 *            GL_ADD, GL_BLEND, GL_DECAL and a GL_LUMINANCE texture on unit 2
 *   combine  every RGB function (REPLACE, MODULATE, ADD, ADD_SIGNED,
 *            INTERPOLATE, SUBTRACT, DOT3_RGB, DOT3_RGBA) with sources TEXTURE,
 *            PRIMARY_COLOR, CONSTANT, PREVIOUS, TEXTUREn and all four
 *            operands; GL_RGB_SCALE 2 and 4; the alpha functions and
 *            GL_ALPHA_SCALE (the alpha shown as grey: GL_SRC_ALPHA, GL_ZERO over
 *            a white source); GLBench's four tex.combine checks and the
 *            crossbar one, with its values
 *   board    the Motherboard's board: DOT3 x colour x light map x detail with
 *            GL_RGB_SCALE 2, immediate mode, glMultiTexCoord2fARB on units 0-3
 *   lit      a lit draw (one light, then two: the multi-light shader) with
 *            unit 1 GL_COMBINE GL_INTERPOLATE(PREVIOUS, TEXTURE, CONSTANT alpha),
 *            the Motherboard ball's combiner
 *   fogat    the alpha test and fog on an extended draw, against the same on
 *            the variant path
 *   old      a GLQuake-like two-unit GL_MODULATE draw (the variant path) right,
 *            also after extended draws that changed the blend and cull state;
 *            an array draw and a display list with three units; a GL_COMPILE
 *            list that binds textures on units 2 and 3 leaves the bindings it
 *            found (the next extended draw in them), glCallList binds its own
 *
 * Wanted values are GL 1.3's equations (3.8.13), worked out beside each check.
 *
 * Build like the other PiStorm3D tests, against the MiniGL 29.1 SDK:
 *   m68k-amigaos-gcc -std=gnu99 -noixemul -m68020 -m68881 -O2 -Wall -Wno-pointer-sign \
 *     -Wno-unused-function -I$MGLSDK/minigl-shared-library/include -I$P96 unitstest.c \
 *     -L$MGLSDK/lib -lminigl -lm -lamiga -o UnitsTest
 *
 * Usage: UnitsTest [CASE ext|units|combine|board|lit|fogat|old ...]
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

/* Real GL values (the 29.1 SDK has some positionally, some not at all). */
#define T_MAX_UNITS           0x84E2
#define T_ACTIVE              0x84E0
#define T_CLIENT_ACTIVE       0x84E1
#define T_TEX0                0x84C0
#define T_COMBINE             0x8570
#define T_COMBINE_RGB         0x8571
#define T_COMBINE_ALPHA       0x8572
#define T_RGB_SCALE           0x8573
#define T_ADD_SIGNED          0x8574
#define T_INTERPOLATE         0x8575
#define T_CONSTANT            0x8576
#define T_PRIMARY             0x8577
#define T_PREVIOUS            0x8578
#define T_SRC0_RGB            0x8580
#define T_SRC0_ALPHA          0x8588
#define T_OP0_RGB             0x8590
#define T_OP0_ALPHA           0x8598
#define T_SUBTRACT            0x84E7
#define T_DOT3_RGB            0x86AE
#define T_DOT3_RGBA           0x86AF
#define T_ALPHA_SCALE         0x0D1C
#define T_TEXTURE             0x1702
#ifndef GL_ADD
#define GL_ADD                0x0104
#endif

const char ver[] = "$VER: UnitsTest 1.1 (8.12.2026)";
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *P96Base;

static struct Screen *scr;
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

static LONG B8(float v)
{
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    return (LONG) (v * 255.0f + 0.49f);
}

static void Want(const char *what, LONG x, LONG y, float r, float g, float b)
{
    ULONG px = p96ReadPixel(&rp, (UWORD) x, (UWORD) y) & 0xffffff;
    LONG got[3];
    BOOL ok;

    got[0] = (LONG) ((px >> 16) & 0xff);
    got[1] = (LONG) ((px >> 8) & 0xff);
    got[2] = (LONG) (px & 0xff);
    ok = (BOOL) (Diff(got[0], B8(r)) <= tol && Diff(got[1], B8(g)) <= tol && Diff(got[2], B8(b)) <= tol);
    Count(ok);
    Printf("%s %-58s got %3ld %3ld %3ld  want %3ld %3ld %3ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what,
           got[0], got[1], got[2], B8(r), B8(g), B8(b));
}

static void WantInt(const char *what, LONG got, LONG want)
{
    BOOL ok = (BOOL) (got == want);

    Count(ok);
    Printf("%s %-58s got %ld, want %ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what, got, want);
}

static void ClearErrors(void)
{
    int i;

    for (i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++)
        ;
}

static void Begin(float r, float g, float b)
{
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

static void Show(void)
{
    mglSwitchDisplay();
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

/* GL 1.3's combine defaults on the active unit. */
static void CombineDefaults(void)
{
    static const GLfloat zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, T_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 1, T_PREVIOUS);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 2, T_CONSTANT);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_ALPHA, T_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_ALPHA + 1, T_PREVIOUS);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_ALPHA + 2, T_CONSTANT);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 1, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 2, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_ALPHA + 1, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_ALPHA + 2, GL_SRC_ALPHA);
    glTexEnvf(GL_TEXTURE_ENV, T_RGB_SCALE, 1.0f);
    glTexEnvf(GL_TEXTURE_ENV, T_ALPHA_SCALE, 1.0f);
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, (GLfloat *) zero);
}

static void Reset(void)
{
    int u;

    for (u = 3; u >= 0; u--)
    {
        glActiveTextureARB((GLenum) (T_TEX0 + u));
        glDisable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        CombineDefaults();
    }
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glShadeModel(GL_SMOOTH);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    Ortho();
    ClearErrors();
}

/* The unit u active, its texture bound and enabled (0: disabled), mode set. */
static void Unit(int u, GLuint tex, GLint mode)
{
    glActiveTextureARB((GLenum) (T_TEX0 + u));
    if (tex == 0)
    {
        glDisable(GL_TEXTURE_2D);
        return;
    }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, mode);
}

static void EnvColour(int u, float r, float g, float b, float a)
{
    GLfloat c[4];

    c[0] = r; c[1] = g; c[2] = b; c[3] = a;
    glActiveTextureARB((GLenum) (T_TEX0 + u));
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, c);
}

/* Unit u's RGB function and its three arguments (source, operand). */
static void CombRGB(int u, GLint f, GLint s0, GLint o0, GLint s1, GLint o1, GLint s2, GLint o2, float scale)
{
    glActiveTextureARB((GLenum) (T_TEX0 + u));
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, T_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, f);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, s0);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB, o0);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 1, s1);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 1, o1);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 2, s2);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 2, o2);
    glTexEnvf(GL_TEXTURE_ENV, T_RGB_SCALE, scale);
}

static void CombAlpha(int u, GLint f, GLint s0, GLint o0, GLint s1, GLint o1, GLint s2, GLint o2, float scale)
{
    glActiveTextureARB((GLenum) (T_TEX0 + u));
    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_ALPHA, f);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_ALPHA, s0);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_ALPHA, o0);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_ALPHA + 1, s1);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_ALPHA + 1, o1);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_ALPHA + 2, s2);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_ALPHA + 2, o2);
    glTexEnvf(GL_TEXTURE_ENV, T_ALPHA_SCALE, scale);
}

/* An 8 x 8 texture of one colour, GL_NEAREST, internal format `ifmt`. */
static GLuint Solid(float r, float g, float b, float a, GLint ifmt)
{
    static GLubyte px[8 * 8 * 4];
    GLuint t = 0;
    int i;

    for (i = 0; i < 64; i++)
    {
        px[i * 4 + 0] = (GLubyte) B8(r);
        px[i * 4 + 1] = (GLubyte) B8(g);
        px[i * 4 + 2] = (GLubyte) B8(b);
        px[i * 4 + 3] = (GLubyte) B8(a);
    }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, ifmt, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return t;
}

/* 8 x 8: the left half black, the right half white, GL_NEAREST, clamped. */
static GLuint Halves(void)
{
    static GLubyte px[8 * 8 * 4];
    GLuint t = 0;
    int x, y;

    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++)
        {
            GLubyte v = (GLubyte) (x < 4 ? 0 : 255);
            GLubyte *p = &px[(y * 8 + x) * 4];

            p[0] = p[1] = p[2] = v;
            p[3] = 255;
        }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return t;
}

/* A quad x0..x1, y0..y1 with s,t 0..1 on units 0..nu-1 (GLBench's Square). */
static void Square(float x0, float y0, float x1, float y1, int nu)
{
    int u;

    glBegin(GL_QUADS);
    for (u = 0; u < nu; u++)
        glMultiTexCoord2fARB((GLenum) (T_TEX0 + u), 0.0f, 0.0f);
    glVertex2f(x0, y0);
    for (u = 0; u < nu; u++)
        glMultiTexCoord2fARB((GLenum) (T_TEX0 + u), 1.0f, 0.0f);
    glVertex2f(x1, y0);
    for (u = 0; u < nu; u++)
        glMultiTexCoord2fARB((GLenum) (T_TEX0 + u), 1.0f, 1.0f);
    glVertex2f(x1, y1);
    for (u = 0; u < nu; u++)
        glMultiTexCoord2fARB((GLenum) (T_TEX0 + u), 0.0f, 1.0f);
    glVertex2f(x0, y1);
    glEnd();
}

/* The texture objects every case uses. */
static GLuint tW, tC0, tC1, tC2, tC3, tT, tT2, tHalf, tLum, tDecal;

static void MakeTextures(void)
{
    glActiveTextureARB(T_TEX0);
    tW    = Solid(1.0f, 1.0f, 1.0f, 1.0f, GL_RGBA);
    tC0   = Solid(1.0f, 0.5f, 1.0f, 1.0f, GL_RGBA);    /* GLBench's unit colours */
    tC1   = Solid(0.5f, 1.0f, 1.0f, 1.0f, GL_RGBA);
    tC2   = Solid(1.0f, 1.0f, 0.5f, 1.0f, GL_RGBA);
    tC3   = Solid(1.0f, 1.0f, 1.0f, 1.0f, GL_RGBA);
    tT    = Solid(0.8f, 0.4f, 0.2f, 0.5f, GL_RGBA);    /* GLBench's environment texture */
    tT2   = Solid(0.1f, 0.2f, 0.3f, 0.6f, GL_RGBA);
    tHalf = Halves();
    tLum  = Solid(0.5f, 0.5f, 0.5f, 1.0f, GL_LUMINANCE);
    tDecal= Solid(0.0f, 0.0f, 1.0f, 0.5f, GL_RGBA);
}

/* ---- ext -------------------------------------------------------------------------- */

static void ExtCases(void)
{
    const char *ext = (const char *) glGetString(GL_EXTENSIONS);
    GLint i = 0;

    Reset();
    WantInt("GL_ARB_texture_env_combine in GL_EXTENSIONS",
            (LONG) (ext != NULL && strstr(ext, "GL_ARB_texture_env_combine") != NULL), 1);
    WantInt("GL_ARB_texture_env_dot3 in GL_EXTENSIONS",
            (LONG) (ext != NULL && strstr(ext, "GL_ARB_texture_env_dot3") != NULL), 1);
    WantInt("GL_ARB_texture_env_crossbar in GL_EXTENSIONS",
            (LONG) (ext != NULL && strstr(ext, "GL_ARB_texture_env_crossbar") != NULL), 1);
    glGetIntegerv(T_MAX_UNITS, &i);
    WantInt("glGetIntegerv(GL_MAX_TEXTURE_UNITS_ARB)", (LONG) i, 4);
    WantInt("  no error", (LONG) glGetError(), GL_NO_ERROR);

    glActiveTextureARB(T_TEX0 + 3);
    WantInt("glActiveTextureARB(GL_TEXTURE3_ARB): no error", (LONG) glGetError(), GL_NO_ERROR);
    glGetIntegerv(T_ACTIVE, &i);
    WantInt("glGetIntegerv(GL_ACTIVE_TEXTURE_ARB) after it", (LONG) i, T_TEX0 + 3);
    glEnable(GL_TEXTURE_2D);
    WantInt("glIsEnabled(GL_TEXTURE_2D) on unit 3 after glEnable", (LONG) glIsEnabled(GL_TEXTURE_2D), 1);
    glActiveTextureARB(T_TEX0 + 2);
    WantInt("glIsEnabled(GL_TEXTURE_2D) on unit 2 (never enabled)", (LONG) glIsEnabled(GL_TEXTURE_2D), 0);
    glActiveTextureARB(T_TEX0 + 3);
    glDisable(GL_TEXTURE_2D);
    WantInt("glIsEnabled(GL_TEXTURE_2D) on unit 3 after glDisable", (LONG) glIsEnabled(GL_TEXTURE_2D), 0);
    glActiveTextureARB(T_TEX0 + 4);
    WantInt("glActiveTextureARB(GL_TEXTURE0_ARB + 4): GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glGetIntegerv(T_ACTIVE, &i);
    WantInt("  the active unit kept", (LONG) i, T_TEX0 + 3);
    glMultiTexCoord2fARB(T_TEX0 + 4, 0.0f, 0.0f);
    WantInt("glMultiTexCoord2fARB(unit 4): GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glMultiTexCoord2fARB(T_TEX0 + 3, 0.0f, 0.0f);
    WantInt("glMultiTexCoord2fARB(unit 3): no error", (LONG) glGetError(), GL_NO_ERROR);

    glClientActiveTextureARB(T_TEX0 + 2);
    WantInt("glClientActiveTextureARB(GL_TEXTURE2_ARB): no error", (LONG) glGetError(), GL_NO_ERROR);
    glGetIntegerv(T_CLIENT_ACTIVE, &i);
    WantInt("glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE_ARB)", (LONG) i, T_TEX0 + 2);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    WantInt("glIsEnabled(GL_TEXTURE_COORD_ARRAY) on client unit 2", (LONG) glIsEnabled(GL_TEXTURE_COORD_ARRAY), 1);
    glClientActiveTextureARB(T_TEX0);
    WantInt("  unit 0's array untouched by it", (LONG) glIsEnabled(GL_TEXTURE_COORD_ARRAY), 0);
    glClientActiveTextureARB(T_TEX0 + 2);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTextureARB(T_TEX0 + 4);
    WantInt("glClientActiveTextureARB(unit 4): GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glClientActiveTextureARB(T_TEX0);

    /* every parameter, refused where GL refuses it */
    glActiveTextureARB(T_TEX0 + 1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, T_COMBINE);
    WantInt("GL_TEXTURE_ENV_MODE GL_COMBINE: no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, T_DOT3_RGBA);
    WantInt("GL_COMBINE_RGB GL_DOT3_RGBA: no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_ALPHA, T_DOT3_RGB);
    WantInt("GL_COMBINE_ALPHA GL_DOT3_RGB: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, GL_DECAL);
    WantInt("GL_COMBINE_RGB GL_DECAL: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 1, T_TEX0 + 3);
    WantInt("GL_SOURCE1_RGB GL_TEXTURE3 (crossbar): no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, T_TEX0 + 4);
    WantInt("GL_SOURCE0_RGB GL_TEXTURE4: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_ALPHA + 2, 0x1234);
    WantInt("GL_SOURCE2_ALPHA 0x1234: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 2, GL_ONE_MINUS_SRC_ALPHA);
    WantInt("GL_OPERAND2_RGB GL_ONE_MINUS_SRC_ALPHA: no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_ALPHA, GL_SRC_COLOR);
    WantInt("GL_OPERAND0_ALPHA GL_SRC_COLOR: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexEnvf(GL_TEXTURE_ENV, T_RGB_SCALE, 4.0f);
    WantInt("GL_RGB_SCALE 4 (glTexEnvf): no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexEnvf(GL_TEXTURE_ENV, T_RGB_SCALE, 3.0f);
    WantInt("GL_RGB_SCALE 3: GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    {
        GLfloat h = 0.5f;

        glTexEnvfv(GL_TEXTURE_ENV, T_ALPHA_SCALE, &h);
        WantInt("GL_ALPHA_SCALE 0.5 (glTexEnvfv): GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
        h = 2.0f;
        glTexEnvfv(GL_TEXTURE_ENV, T_ALPHA_SCALE, &h);
        WantInt("GL_ALPHA_SCALE 2 (glTexEnvfv): no error", (LONG) glGetError(), GL_NO_ERROR);
    }
    glTexEnvi(GL_TEXTURE_ENV, 0x8579, GL_MODULATE);
    WantInt("an unknown pname 0x8579: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, 0x8571);
    WantInt("GL_TEXTURE_ENV_MODE GL_COMBINE_RGB: GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    Printf("NOTE the combine state itself cannot be read back: minigl has no glGetTexEnv*\n");
    Reset();
}

/* ---- units ------------------------------------------------------------------------ */

/* Two GL_TRIANGLES at x, y (40 x 40 each, 48 apart) with a colour a vertex:
 * red, green, BLUE, then blue, red, YELLOW -- the last of each its provoking
 * vertex, the current colour yellow after it. */
static void FlatPair(float x, float y)
{
    glBegin(GL_TRIANGLES);
    glColor3f(1.0f, 0.0f, 0.0f); glVertex2f(x, y);
    glColor3f(0.0f, 1.0f, 0.0f); glVertex2f(x + 40.0f, y);
    glColor3f(0.0f, 0.0f, 1.0f); glVertex2f(x, y + 40.0f);
    glColor3f(0.0f, 0.0f, 1.0f); glVertex2f(x + 48.0f, y);
    glColor3f(1.0f, 0.0f, 0.0f); glVertex2f(x + 88.0f, y);
    glColor3f(1.0f, 1.0f, 0.0f); glVertex2f(x + 48.0f, y + 40.0f);
    glEnd();
}

/* GL_FLAT with a colour a vertex on an extended draw: its program reads the
 * primary colour, so each primitive takes its provoking vertex's -- with
 * units 0 and 1 enabled too, which the two-unit shaders (no colour read) made
 * the flat paths draw in one colour for the block. */
static void FlatCases(void)
{
    static GLfloat va[6 * 2] = { 48, 48, 88, 48, 48, 88,  96, 48, 124, 48, 96, 76 };
    static GLfloat ca[6 * 4] = { 1, 0, 0, 1,  0, 1, 0, 1,  0, 1, 1, 1,
                                 0, 1, 0, 1,  0, 0, 1, 1,  1, 0, 0, 1 };

    /* units 0, 1 and 2 in white, GL_MODULATE: the colours as they are */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glShadeModel(GL_FLAT);
    Unit(0, tW, GL_MODULATE); Unit(1, tW, GL_MODULATE); Unit(2, tW, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    FlatPair(0.0f, 0.0f);
    /* a strip: (v0 v1 v2) in v2's blue, (v1 v2 v3) in v3's magenta */
    glBegin(GL_TRIANGLE_STRIP);
    glColor3f(1.0f, 0.0f, 0.0f); glVertex2f(0.0f, 48.0f);
    glColor3f(0.0f, 1.0f, 0.0f); glVertex2f(0.0f, 88.0f);
    glColor3f(0.0f, 0.0f, 1.0f); glVertex2f(40.0f, 48.0f);
    glColor3f(1.0f, 0.0f, 1.0f); glVertex2f(40.0f, 88.0f);
    glEnd();
    /* an array draw with a colour array: cyan, then red */
    glClientActiveTextureARB(T_TEX0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, va);
    glColorPointer(4, GL_FLOAT, 0, ca);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    /* quads: magenta, then yellow, both halves */
    glBegin(GL_QUADS);
    glColor3f(1.0f, 0.0f, 0.0f); glVertex2f(0.0f, 96.0f);
    glColor3f(0.0f, 1.0f, 0.0f); glVertex2f(40.0f, 96.0f);
    glColor3f(0.0f, 0.0f, 1.0f); glVertex2f(40.0f, 128.0f);
    glColor3f(1.0f, 0.0f, 1.0f); glVertex2f(0.0f, 128.0f);
    glColor3f(0.0f, 1.0f, 1.0f); glVertex2f(48.0f, 96.0f);
    glColor3f(1.0f, 0.0f, 0.0f); glVertex2f(88.0f, 96.0f);
    glColor3f(0.0f, 1.0f, 0.0f); glVertex2f(88.0f, 128.0f);
    glColor3f(1.0f, 1.0f, 0.0f); glVertex2f(48.0f, 128.0f);
    glEnd();
    Show();
    Want("GL_FLAT units 0-2, triangle 1: its third vertex's blue", 10, 10, 0.0f, 0.0f, 1.0f);
    Want("GL_FLAT units 0-2, triangle 2: its third vertex's yellow", 58, 10, 1.0f, 1.0f, 0.0f);
    Want("GL_FLAT units 0-2, strip triangle 1: v2's blue", 8, 56, 0.0f, 0.0f, 1.0f);
    Want("GL_FLAT units 0-2, strip triangle 2: v3's magenta", 32, 80, 1.0f, 0.0f, 1.0f);
    Want("GL_FLAT units 0-2, array triangle 1: cyan", 56, 56, 0.0f, 1.0f, 1.0f);
    Want("GL_FLAT units 0-2, array triangle 2: red", 102, 54, 1.0f, 0.0f, 0.0f);
    Want("GL_FLAT units 0-2, quad 1, one half: its fourth vertex's magenta", 8, 104, 1.0f, 0.0f, 1.0f);
    Want("GL_FLAT units 0-2, quad 1, the other half", 32, 120, 1.0f, 0.0f, 1.0f);
    Want("GL_FLAT units 0-2, quad 2, one half: yellow", 56, 104, 1.0f, 1.0f, 0.0f);
    Want("GL_FLAT units 0-2, quad 2, the other half", 80, 120, 1.0f, 1.0f, 0.0f);

    /* units 0 and 1 only, unit 1 GL_COMBINE GL_MODULATE(TEXTURE, PREVIOUS):
     * an extended draw on the two units */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glShadeModel(GL_FLAT);
    Unit(0, tW, GL_MODULATE); Unit(1, tW, GL_MODULATE);
    CombRGB(1, GL_MODULATE, T_TEXTURE, GL_SRC_COLOR, T_PREVIOUS, GL_SRC_COLOR, T_CONSTANT, GL_SRC_ALPHA, 1.0f);
    glActiveTextureARB(T_TEX0);
    FlatPair(0.0f, 0.0f);
    Show();
    Want("GL_FLAT units 0-1 GL_COMBINE, triangle 1: blue", 10, 10, 0.0f, 0.0f, 1.0f);
    Want("GL_FLAT units 0-1 GL_COMBINE, triangle 2: yellow", 58, 10, 1.0f, 1.0f, 0.0f);
    Reset();
}

static void UnitsCases(void)
{
    /* GLBench tex.units.3 and .4: (1,.5,1) x (.5,1,1) x (1,1,.5) [x 1] = .5 .5 .5 */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    Unit(0, tC0, GL_MODULATE); Unit(1, tC1, GL_MODULATE); Unit(2, tC2, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    Square(0.0f, 0.0f, 32.0f, 32.0f, 3);
    Unit(3, tC3, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    Square(32.0f, 0.0f, 64.0f, 32.0f, 4);
    Show();
    Want("units.3 GLBench (three units modulated)", 16, 16, 0.5f, 0.5f, 0.5f);
    Want("units.4 GLBench (four units modulated)", 48, 16, 0.5f, 0.5f, 0.5f);

    /* four distinct: (.9,.8,.7)(.5,1,1)(1,.6,1)(1,1,.4) with primary (1,.5,1) */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    {
        GLuint a = Solid(0.9f, 0.8f, 0.7f, 1.0f, GL_RGBA), c = Solid(1.0f, 0.6f, 1.0f, 1.0f, GL_RGBA),
               d = Solid(1.0f, 1.0f, 0.4f, 1.0f, GL_RGBA);

        Unit(0, a, GL_MODULATE); Unit(1, tC1, GL_MODULATE); Unit(2, c, GL_MODULATE); Unit(3, d, GL_MODULATE);
        glColor4f(1.0f, 0.5f, 1.0f, 1.0f);
        Square(0.0f, 0.0f, 32.0f, 32.0f, 4);
        /* unit 2 alone: (1,.6,1) x primary (1,.5,1) */
        Unit(0, 0, 0); Unit(1, 0, 0); Unit(3, 0, 0);
        Square(32.0f, 0.0f, 64.0f, 32.0f, 4);
        /* units 0 and 3: (.9,.8,.7) x (1,1,.4) x (1,.5,1) */
        Unit(0, a, GL_MODULATE); Unit(2, 0, 0); Unit(3, d, GL_MODULATE);
        Square(64.0f, 0.0f, 96.0f, 32.0f, 4);
        Show();
        Want("units.4 distinct colours x primary", 16, 16, 0.9f * 0.5f * 1.0f, 0.8f * 1.0f * 0.6f * 0.5f, 0.7f * 0.4f);
        Want("unit 2 alone x primary", 48, 16, 1.0f, 0.3f, 1.0f);
        Want("units 0 and 3 x primary", 80, 16, 0.9f, 0.4f, 0.28f);
        glDeleteTextures(1, &a); glDeleteTextures(1, &c); glDeleteTextures(1, &d);
    }

    /* each unit's own coordinates: black|white on units 2 and 3, white on 0 */
    Reset();
    Begin(0.2f, 0.2f, 0.2f);
    Unit(0, tW, GL_MODULATE); Unit(2, tHalf, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    glBegin(GL_QUADS);
    glMultiTexCoord2fARB(T_TEX0, 0.0f, 0.0f); glMultiTexCoord2fARB(T_TEX0 + 2, 0.75f, 0.5f); glVertex2f(0.0f, 40.0f);
    glMultiTexCoord2fARB(T_TEX0 + 1, 0.1f, 0.1f);   /* unit 1: off, ignored */
    glVertex2f(32.0f, 40.0f);
    glVertex2f(32.0f, 72.0f);
    glVertex2f(0.0f, 72.0f);
    glEnd();
    Unit(2, 0, 0); Unit(3, tHalf, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    glBegin(GL_QUADS);
    glMultiTexCoord2fARB(T_TEX0 + 2, 0.9f, 0.5f);   /* unit 2's (off now) */
    glMultiTexCoord2fARB(T_TEX0 + 3, 0.2f, 0.5f);
    glVertex2f(40.0f, 40.0f); glVertex2f(72.0f, 40.0f); glVertex2f(72.0f, 72.0f); glVertex2f(40.0f, 72.0f);
    glEnd();
    /* unit 3's s changing between the vertices: 0 at the left, 1 at the right */
    glBegin(GL_QUADS);
    glMultiTexCoord2fARB(T_TEX0 + 3, 0.0f, 0.5f); glVertex2f(80.0f, 40.0f);
    glMultiTexCoord2fARB(T_TEX0 + 3, 1.0f, 0.5f); glVertex2f(120.0f, 40.0f);
    glVertex2f(120.0f, 72.0f);
    glMultiTexCoord2fARB(T_TEX0 + 3, 0.0f, 0.5f); glVertex2f(80.0f, 72.0f);
    glEnd();
    Show();
    Want("unit 2 samples at its own s 0.75 (white)", 16, 56, 1.0f, 1.0f, 1.0f);
    Want("unit 3 samples at its own s 0.2 (black), not unit 2's", 56, 56, 0.0f, 0.0f, 0.0f);
    Want("unit 3's s per vertex: left end black", 84, 56, 0.0f, 0.0f, 0.0f);
    Want("unit 3's s per vertex: right end white", 116, 56, 1.0f, 1.0f, 1.0f);

    /* GL_FLAT, three units in white: the current colour */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glShadeModel(GL_FLAT);
    Unit(0, tW, GL_MODULATE); Unit(1, tW, GL_MODULATE); Unit(2, tW, GL_MODULATE);
    glColor4f(1.0f, 0.5f, 0.25f, 1.0f);
    Square(0.0f, 80.0f, 32.0f, 112.0f, 3);
    Show();
    Want("GL_FLAT, three units: the colour", 16, 96, 1.0f, 0.5f, 0.25f);
    FlatCases();

    /* the GL 1.1 environments on unit 2, after unit 0 GL_MODULATE of (.5,.5,.5) */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    {
        GLuint g = Solid(0.5f, 0.5f, 0.5f, 1.0f, GL_RGBA), r = Solid(0.3f, 0.6f, 0.9f, 1.0f, GL_RGB);

        Unit(0, g, GL_MODULATE);
        Unit(2, r, GL_REPLACE);
        Square(0.0f, 0.0f, 24.0f, 24.0f, 3);            /* (.3,.6,.9) */
        Unit(2, r, GL_ADD);
        Square(32.0f, 0.0f, 56.0f, 24.0f, 3);           /* .5 + (.3,.6,.9) clamped = (.8,1,1) */
        Unit(2, r, GL_BLEND);
        EnvColour(2, 0.0f, 1.0f, 0.0f, 1.0f);
        Square(64.0f, 0.0f, 88.0f, 24.0f, 3);           /* .5(1-Ct) + Cc Ct = (.35,.8,.05) */
        Unit(2, tDecal, GL_DECAL);
        Square(96.0f, 0.0f, 120.0f, 24.0f, 3);          /* .5(1-.5) + (0,0,1).5 = (.25,.25,.75) */
        Unit(2, tLum, GL_MODULATE);
        glColor4f(1.0f, 0.8f, 0.6f, 1.0f);
        Square(0.0f, 32.0f, 24.0f, 56.0f, 3);           /* (.5,.4,.3) x L .5 = (.25,.2,.15) */
        Show();
        Want("unit 2 GL_REPLACE", 12, 12, 0.3f, 0.6f, 0.9f);
        Want("unit 2 GL_ADD (clamped)", 44, 12, 0.8f, 1.0f, 1.0f);
        Want("unit 2 GL_BLEND, env colour green", 76, 12, 0.35f, 0.8f, 0.05f);
        Want("unit 2 GL_DECAL, texel alpha .5", 108, 12, 0.25f, 0.25f, 0.75f);
        Want("unit 2 GL_MODULATE of a GL_LUMINANCE texture", 12, 44, 0.25f, 0.2f, 0.15f);
        glDeleteTextures(1, &g); glDeleteTextures(1, &r);
    }
    Reset();
}

/* ---- combine ---------------------------------------------------------------------- */

/* Unit 0 GL_COMBINE on T = (.8,.4,.2,.5), primary P = (.5,.5,1,.8), constant K = (.25,.5,.75,.25),
 * drawn into cell n of an 8 x 8 grid of 16-pixel cells. */
static void Cell(int n)
{
    float x = (float) ((n % 8) * 16), y = (float) ((n / 8) * 16);

    glActiveTextureARB(T_TEX0);
    Square(x + 1.0f, y + 1.0f, x + 15.0f, y + 15.0f, 2);
}

static void WantCell(const char *what, int n, float r, float g, float b)
{
    Want(what, (n % 8) * 16 + 8, (n / 8) * 16 + 8, r, g, b);
}

static void CombineSetup(void)
{
    Reset();
    Unit(0, tT, T_COMBINE);
    EnvColour(0, 0.25f, 0.5f, 0.75f, 0.25f);
    glColor4f(0.5f, 0.5f, 1.0f, 0.8f);
}

static void CombineCases(void)
{
    const GLint C = GL_SRC_COLOR, IC = GL_ONE_MINUS_SRC_COLOR, A = GL_SRC_ALPHA, IA = GL_ONE_MINUS_SRC_ALPHA;

    Begin(0.0f, 0.0f, 0.0f);
    CombineSetup();
    CombRGB(0, GL_REPLACE, T_TEXTURE, C, 0x8578, C, T_CONSTANT, A, 1.0f);   Cell(0);
    CombRGB(0, GL_REPLACE, T_PRIMARY, C, T_PREVIOUS, C, T_CONSTANT, A, 1.0f); Cell(1);
    CombRGB(0, GL_REPLACE, T_CONSTANT, C, T_PREVIOUS, C, T_CONSTANT, A, 1.0f); Cell(2);
    CombRGB(0, GL_REPLACE, T_PREVIOUS, C, T_PREVIOUS, C, T_CONSTANT, A, 1.0f); Cell(3);
    CombRGB(0, GL_MODULATE, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f); Cell(4);
    CombRGB(0, GL_ADD, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f);      Cell(5);
    CombRGB(0, T_ADD_SIGNED, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f); Cell(6);
    CombRGB(0, T_INTERPOLATE, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f); Cell(7);
    CombRGB(0, T_INTERPOLATE, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, C, 1.0f); Cell(8);
    CombRGB(0, T_SUBTRACT, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f);   Cell(9);
    CombRGB(0, T_SUBTRACT, T_PRIMARY, C, T_TEXTURE, C, T_CONSTANT, A, 1.0f);   Cell(10);
    CombRGB(0, GL_REPLACE, T_TEXTURE, IC, T_PRIMARY, C, T_CONSTANT, A, 1.0f);  Cell(11);
    CombRGB(0, GL_REPLACE, T_CONSTANT, A, T_PRIMARY, C, T_CONSTANT, A, 1.0f);  Cell(12);
    CombRGB(0, GL_REPLACE, T_CONSTANT, IA, T_PRIMARY, C, T_CONSTANT, A, 1.0f); Cell(13);
    CombRGB(0, GL_MODULATE, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 2.0f);  Cell(14);
    CombRGB(0, GL_MODULATE, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 4.0f);  Cell(15);
    CombRGB(0, T_INTERPOLATE, T_TEXTURE, IC, T_CONSTANT, C, T_PRIMARY, IA, 1.0f); Cell(16);
    CombRGB(0, GL_MODULATE, T_TEXTURE, A, T_PRIMARY, IC, T_CONSTANT, A, 1.0f); Cell(17);
    /* GLBench's dot3: primary (1,.5,.5): 4((.8-.5)(1-.5) + (.4-.5)0 + (.2-.5)0) = .6 */
    glColor4f(1.0f, 0.5f, 0.5f, 1.0f);
    CombRGB(0, T_DOT3_RGB, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f);   Cell(18);
    CombRGB(0, T_DOT3_RGB, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 2.0f);   Cell(19);
    CombRGB(0, T_DOT3_RGB, T_TEXTURE, IC, T_PRIMARY, C, T_CONSTANT, A, 1.0f);  Cell(20);
    glColor4f(0.5f, 0.5f, 1.0f, 0.8f);
    Show();
    WantCell("REPLACE(TEXTURE)", 0, 0.8f, 0.4f, 0.2f);
    WantCell("REPLACE(PRIMARY_COLOR)", 1, 0.5f, 0.5f, 1.0f);
    WantCell("REPLACE(CONSTANT)", 2, 0.25f, 0.5f, 0.75f);
    WantCell("REPLACE(PREVIOUS) on unit 0: the primary colour", 3, 0.5f, 0.5f, 1.0f);
    WantCell("MODULATE(TEXTURE, PRIMARY)", 4, 0.4f, 0.2f, 0.2f);
    WantCell("ADD(TEXTURE, PRIMARY), clamped", 5, 1.0f, 0.9f, 1.0f);
    WantCell("ADD_SIGNED(TEXTURE, PRIMARY)", 6, 0.8f, 0.4f, 0.7f);
    WantCell("INTERPOLATE(TEXTURE, PRIMARY, CONSTANT alpha .25)", 7, 0.575f, 0.475f, 0.8f);
    WantCell("INTERPOLATE(TEXTURE, PRIMARY, CONSTANT colour)", 8, 0.575f, 0.45f, 0.4f);
    WantCell("SUBTRACT(TEXTURE, PRIMARY), clamped at 0", 9, 0.3f, 0.0f, 0.0f);
    WantCell("SUBTRACT(PRIMARY, TEXTURE)", 10, 0.0f, 0.1f, 0.8f);
    WantCell("REPLACE(1 - TEXTURE colour)", 11, 0.2f, 0.6f, 0.8f);
    WantCell("REPLACE(CONSTANT alpha) into RGB", 12, 0.25f, 0.25f, 0.25f);
    WantCell("REPLACE(1 - CONSTANT alpha) into RGB", 13, 0.75f, 0.75f, 0.75f);
    WantCell("MODULATE x GL_RGB_SCALE 2", 14, 0.8f, 0.4f, 0.4f);
    WantCell("MODULATE x GL_RGB_SCALE 4, clamped", 15, 1.0f, 0.8f, 0.8f);
    /* a0 = 1 - T, a1 = K, a2 = 1 - P alpha = .2: a0 .2 + a1 .8 */
    WantCell("INTERPOLATE(1-TEXTURE, CONSTANT, 1-PRIMARY alpha)", 16,
             0.2f * 0.2f + 0.25f * 0.8f, 0.6f * 0.2f + 0.5f * 0.8f, 0.8f * 0.2f + 0.75f * 0.8f);
    WantCell("MODULATE(TEXTURE alpha, 1-PRIMARY colour)", 17, 0.5f * 0.5f, 0.5f * 0.5f, 0.0f);
    WantCell("DOT3_RGB(TEXTURE, PRIMARY) (GLBench's)", 18, 0.6f, 0.6f, 0.6f);
    WantCell("DOT3_RGB x GL_RGB_SCALE 2", 19, 1.0f, 1.0f, 1.0f);
    /* 4((.2-.5)(.5) + (.6-.5)0 + (.8-.5)0) = -.6 -> 0 */
    WantCell("DOT3_RGB(1-TEXTURE, PRIMARY), clamped at 0", 20, 0.0f, 0.0f, 0.0f);

    /* the alpha functions, shown as grey: RGB REPLACE(CONSTANT) white, blended
     * GL_SRC_ALPHA, GL_ZERO -- the pixel is the alpha */
    Begin(0.0f, 0.0f, 0.0f);
    CombineSetup();
    EnvColour(0, 1.0f, 1.0f, 1.0f, 0.25f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ZERO);
    CombRGB(0, GL_REPLACE, T_CONSTANT, C, T_PREVIOUS, C, T_CONSTANT, A, 1.0f);
    CombAlpha(0, GL_REPLACE, T_TEXTURE, A, T_PREVIOUS, A, T_CONSTANT, A, 1.0f);   Cell(0);
    CombAlpha(0, GL_MODULATE, T_TEXTURE, A, T_PRIMARY, A, T_CONSTANT, A, 1.0f);   Cell(1);
    CombAlpha(0, GL_ADD, T_TEXTURE, A, T_PRIMARY, A, T_CONSTANT, A, 1.0f);        Cell(2);
    CombAlpha(0, T_ADD_SIGNED, T_TEXTURE, A, T_CONSTANT, A, T_CONSTANT, A, 1.0f); Cell(3);
    CombAlpha(0, T_INTERPOLATE, T_TEXTURE, A, T_PRIMARY, A, T_CONSTANT, A, 1.0f); Cell(4);
    CombAlpha(0, T_SUBTRACT, T_TEXTURE, A, T_CONSTANT, A, T_CONSTANT, A, 1.0f);   Cell(5);
    CombAlpha(0, GL_MODULATE, T_TEXTURE, A, T_PRIMARY, A, T_CONSTANT, A, 2.0f);   Cell(6);
    CombAlpha(0, GL_REPLACE, T_TEXTURE, IA, T_PRIMARY, A, T_CONSTANT, A, 1.0f);   Cell(7);
    CombAlpha(0, GL_MODULATE, T_TEXTURE, A, T_PRIMARY, A, T_CONSTANT, A, 1.0f);
    /* DOT3_RGBA writes the alpha too: with GLBench's dot3 values .6, so
     * the pixel is .6 x .6 */
    glColor4f(1.0f, 0.5f, 0.5f, 1.0f);
    CombRGB(0, T_DOT3_RGBA, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f);     Cell(8);
    glColor4f(0.5f, 0.5f, 1.0f, 0.8f);
    glDisable(GL_BLEND);
    Show();
    WantCell("alpha REPLACE(TEXTURE)", 0, 0.5f, 0.5f, 0.5f);
    WantCell("alpha MODULATE(TEXTURE, PRIMARY)", 1, 0.4f, 0.4f, 0.4f);
    WantCell("alpha ADD, clamped", 2, 1.0f, 1.0f, 1.0f);
    WantCell("alpha ADD_SIGNED(TEXTURE, CONSTANT)", 3, 0.25f, 0.25f, 0.25f);
    WantCell("alpha INTERPOLATE(TEXTURE, PRIMARY, CONSTANT)", 4, 0.725f, 0.725f, 0.725f);
    WantCell("alpha SUBTRACT(TEXTURE, CONSTANT)", 5, 0.25f, 0.25f, 0.25f);
    WantCell("alpha MODULATE x GL_ALPHA_SCALE 2", 6, 0.8f, 0.8f, 0.8f);
    WantCell("alpha REPLACE(1 - TEXTURE alpha)", 7, 0.5f, 0.5f, 0.5f);
    WantCell("DOT3_RGBA: the dot product in alpha too", 8, 0.36f, 0.36f, 0.36f);

    /* PREVIOUS and TEXTUREn: unit 0 MODULATE(T, P) = (.4,.2,.2); unit 1 T2 = (.1,.2,.3) */
    Begin(0.0f, 0.0f, 0.0f);
    CombineSetup();
    CombRGB(0, GL_MODULATE, T_TEXTURE, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f);
    Unit(1, tT2, T_COMBINE);
    CombRGB(1, GL_ADD, T_PREVIOUS, C, T_TEXTURE, C, T_CONSTANT, A, 1.0f);       Cell(0);
    CombRGB(1, GL_MODULATE, T_TEX0, C, T_PRIMARY, C, T_CONSTANT, A, 1.0f);      Cell(1);
    CombRGB(1, GL_REPLACE, T_PRIMARY, C, T_TEXTURE, C, T_CONSTANT, A, 1.0f);    Cell(2);
    /* unit 2 reading unit 1's texel; unit 1 passes the previous on */
    CombRGB(1, GL_REPLACE, T_PREVIOUS, C, T_TEXTURE, C, T_CONSTANT, A, 1.0f);
    Unit(2, tW, T_COMBINE);
    CombRGB(2, GL_ADD, T_PREVIOUS, C, T_TEX0 + 1, C, T_CONSTANT, A, 1.0f);      Cell(3);
    Show();
    WantCell("unit 1 ADD(PREVIOUS, TEXTURE)", 0, 0.5f, 0.4f, 0.5f);
    WantCell("unit 1 MODULATE(TEXTURE0 crossbar, PRIMARY)", 1, 0.4f, 0.2f, 0.2f);
    WantCell("unit 1 REPLACE(PRIMARY_COLOR)", 2, 0.5f, 0.5f, 1.0f);
    WantCell("unit 2 ADD(PREVIOUS, TEXTURE1 crossbar)", 3, 0.5f, 0.4f, 0.5f);

    /* GLBench's four tex.combine checks and the crossbar one, as it draws them */
    Begin(0.0f, 0.0f, 0.0f);
    Reset();
    {
        static const GLfloat envc_interp[4] = { 0.0f, 0.0f, 0.0f, 0.25f };
        GLuint t1 = Solid(0.0f, 0.6f, 0.9f, 1.0f, GL_RGBA);
        int k;

        for (k = 0; k < 5; k++)
        {
            Unit(0, tT, T_COMBINE);
            glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, T_TEXTURE);
            glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 1, T_PRIMARY);
            glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB, GL_SRC_COLOR);
            glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 1, GL_SRC_COLOR);
            if (k == 0)
            {
                glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, (GLfloat *) envc_interp);
                glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, T_INTERPOLATE);
                glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 2, T_CONSTANT);
                glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 2, GL_SRC_ALPHA);
            }
            else if (k == 1)
                glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, T_ADD_SIGNED);
            else if (k == 2)
                glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, T_SUBTRACT);
            else if (k == 3)
                glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, T_DOT3_RGB);
            else
            {
                glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, GL_REPLACE);
                glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, T_TEX0 + 1);
                Unit(1, t1, T_COMBINE);
                glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, GL_REPLACE);
                glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, T_PREVIOUS);
                glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB, GL_SRC_COLOR);
                glActiveTextureARB(T_TEX0);
            }
            if (k == 3)
                glColor4f(1.0f, 0.5f, 0.5f, 1.0f);
            else
                glColor4f(0.5f, 0.5f, 1.0f, 1.0f);
            glActiveTextureARB(T_TEX0);
            Square((float) (k * 24), 96.0f, (float) (k * 24 + 20), 116.0f, (k == 4) ? 2 : 1);
        }
        Show();
        Want("GLBench tex.combine.interpolate", 10, 106, 0.575f, 0.475f, 0.8f);
        Want("GLBench tex.combine.addsigned", 34, 106, 0.8f, 0.4f, 0.7f);
        Want("GLBench tex.combine.subtract", 58, 106, 0.3f, 0.0f, 0.0f);
        Want("GLBench tex.combine.dot3", 82, 106, 0.6f, 0.6f, 0.6f);
        Want("GLBench tex.combine.crossbar", 106, 106, 0.0f, 0.6f, 0.9f);
        glDeleteTextures(1, &t1);
    }
    Reset();
}

/* ---- board ------------------------------------------------------------------------ */

static void BoardVertex(float x, float y, float u, float v)
{
    glMultiTexCoord2fARB(T_TEX0, u, v);
    glMultiTexCoord2fARB(T_TEX0 + 1, u, v);
    glMultiTexCoord2fARB(T_TEX0 + 2, x / (float) S, y / (float) S);
    glMultiTexCoord2fARB(T_TEX0 + 3, u * 10.0f, v * 10.0f);
    glVertex3f(x, y, 0.0f);
}

static void BoardCases(void)
{
    /* normal map (.5,.5,1) = up; the light (.3,.8,.5) as GLBench passes it:
     * (.5+.5x, .5+.5z, .5+.5y) = (.65,.75,.9). DOT3: 4(0 + 0 + .5 x .4) = .8.
     * x base (.9,.6,.3) x light map .75 x detail .6 x 2 */
    GLuint nm = Solid(0.5f, 0.5f, 1.0f, 1.0f, GL_RGB), base = Solid(0.9f, 0.6f, 0.3f, 1.0f, GL_RGB),
           lmap = Solid(0.75f, 0.75f, 0.75f, 1.0f, GL_RGB), det = Solid(0.6f, 0.6f, 0.6f, 1.0f, GL_RGB);
    float d = 0.8f * 0.75f * 0.6f * 2.0f;
    int i, j;

    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    Unit(0, nm, T_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, T_DOT3_RGB);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, T_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 1, T_PRIMARY);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 1, GL_SRC_COLOR);
    Unit(1, base, GL_MODULATE);
    Unit(2, lmap, GL_MODULATE);
    Unit(3, det, T_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, T_PREVIOUS);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 1, T_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 1, GL_SRC_COLOR);
    glTexEnvf(GL_TEXTURE_ENV, T_RGB_SCALE, 2.0f);
    glActiveTextureARB(T_TEX0);
    glColor4f(0.65f, 0.75f, 0.9f, 1.0f);
    /* a 4 x 4 grid of quads, as the board is drawn */
    glBegin(GL_QUADS);
    for (j = 0; j < 4; j++)
        for (i = 0; i < 4; i++)
        {
            float x = (float) (i * 32), y = (float) (j * 32);

            BoardVertex(x, y + 32.0f, (float) i / 4.0f, (float) (j + 1) / 4.0f);
            BoardVertex(x + 32.0f, y + 32.0f, (float) (i + 1) / 4.0f, (float) (j + 1) / 4.0f);
            BoardVertex(x + 32.0f, y, (float) (i + 1) / 4.0f, (float) j / 4.0f);
            BoardVertex(x, y, (float) i / 4.0f, (float) j / 4.0f);
        }
    glEnd();
    Show();
    Want("Motherboard board (DOT3 x base x light map x detail, x2)", 16, 16, 0.9f * d, 0.6f * d, 0.3f * d);
    Want("  another quad of the grid", 112, 112, 0.9f * d, 0.6f * d, 0.3f * d);
    Unit(3, 0, 0);
    glActiveTextureARB(T_TEX0 + 3);
    glTexEnvf(GL_TEXTURE_ENV, T_RGB_SCALE, 1.0f);
    glDeleteTextures(1, &nm); glDeleteTextures(1, &base); glDeleteTextures(1, &lmap); glDeleteTextures(1, &det);
    Reset();
}

/* ---- lit -------------------------------------------------------------------------- */

static void LitCases(void)
{
    static const GLfloat zero[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat dir[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static const GLfloat d8[4] = { 0.8f, 0.8f, 0.8f, 1.0f };
    static const GLfloat d1[4] = { 0.1f, 0.1f, 0.1f, 1.0f };
    GLuint chk = Solid(1.0f, 0.5f, 0.25f, 1.0f, GL_RGB), refl = Solid(0.0f, 0.0f, 1.0f, 1.0f, GL_RGB);
    int pass;

    for (pass = 0; pass < 2; pass++)
    {
        /* lit .8 (one light) or .9 (two: the multi-light shader); unit 0
         * MODULATE (1,.5,.25); unit 1 INTERPOLATE(PREVIOUS, TEXTURE, CONSTANT
         * alpha .72) with (0,0,1): prev .72 + tex .28 -- the ball's combiner */
        float l = pass ? 0.9f : 0.8f;

        Reset();
        Begin(0.0f, 0.0f, 0.0f);
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, (GLfloat *) zero);
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, (GLfloat *) white);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, (GLfloat *) zero);
        glLightfv(GL_LIGHT0, GL_POSITION, (GLfloat *) dir);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, (GLfloat *) d8);
        glLightfv(GL_LIGHT0, GL_SPECULAR, (GLfloat *) zero);
        glEnable(GL_LIGHT0);
        if (pass)
        {
            glLightfv(GL_LIGHT1, GL_POSITION, (GLfloat *) dir);
            glLightfv(GL_LIGHT1, GL_DIFFUSE, (GLfloat *) d1);
            glLightfv(GL_LIGHT1, GL_SPECULAR, (GLfloat *) zero);
            glEnable(GL_LIGHT1);
        }
        glEnable(GL_LIGHTING);
        Unit(0, chk, GL_MODULATE);
        Unit(1, refl, T_COMBINE);
        EnvColour(1, 0.0f, 0.0f, 0.0f, 0.72f);
        CombRGB(1, T_INTERPOLATE, T_PREVIOUS, GL_SRC_COLOR, T_TEXTURE, GL_SRC_COLOR, T_CONSTANT, GL_SRC_ALPHA, 1.0f);
        glActiveTextureARB(T_TEX0);
        glNormal3f(0.0f, 0.0f, 1.0f);
        Square(16.0f, 16.0f, 48.0f, 48.0f, 2);
        /* the same with three units: unit 2 MODULATE of (.5,1,1) after it */
        Unit(2, tC1, GL_MODULATE);
        glActiveTextureARB(T_TEX0);
        Square(64.0f, 16.0f, 96.0f, 48.0f, 3);
        Show();
        Want(pass ? "lit, two lights, unit 1 INTERPOLATE (the ball)" : "lit, one light, unit 1 INTERPOLATE (the ball)",
             32, 32, l * 0.72f, l * 0.5f * 0.72f, l * 0.25f * 0.72f + 0.28f);
        Want(pass ? "  and unit 2 MODULATE, three units" : "  and unit 2 MODULATE, three units",
             80, 32, 0.5f * l * 0.72f, l * 0.5f * 0.72f, l * 0.25f * 0.72f + 0.28f);
        glDisable(GL_LIGHT1);
        glDisable(GL_LIGHT0);
        glDisable(GL_LIGHTING);
    }
    glDeleteTextures(1, &chk); glDeleteTextures(1, &refl);
    Reset();
}

/* ---- fogat ------------------------------------------------------------------------ */

static void FogAtCases(void)
{
    static const GLfloat red[4] = { 1.0f, 0.0f, 0.0f, 1.0f };

    /* the alpha test on a combiner's alpha: CONSTANT alpha .25 */
    Reset();
    Begin(0.0f, 0.0f, 1.0f);
    Unit(0, tW, T_COMBINE);
    EnvColour(0, 0.0f, 1.0f, 0.0f, 0.25f);
    CombRGB(0, GL_REPLACE, T_CONSTANT, GL_SRC_COLOR, T_PREVIOUS, GL_SRC_COLOR, T_CONSTANT, GL_SRC_ALPHA, 1.0f);
    CombAlpha(0, GL_REPLACE, T_CONSTANT, GL_SRC_ALPHA, T_PREVIOUS, GL_SRC_ALPHA, T_CONSTANT, GL_SRC_ALPHA, 1.0f);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    Square(0.0f, 0.0f, 24.0f, 24.0f, 1);
    glAlphaFunc(GL_LESS, 0.5f);
    Square(32.0f, 0.0f, 56.0f, 24.0f, 1);
    glDisable(GL_ALPHA_TEST);
    /* four units with the alpha test */
    Unit(1, tW, GL_MODULATE); Unit(2, tW, GL_MODULATE); Unit(3, tW, GL_MODULATE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GEQUAL, 0.2f);
    glActiveTextureARB(T_TEX0);
    Square(64.0f, 0.0f, 88.0f, 24.0f, 4);
    glDisable(GL_ALPHA_TEST);
    Show();
    Want("alpha test GL_GREATER .5 on alpha .25: discarded", 12, 12, 0.0f, 0.0f, 1.0f);
    Want("alpha test GL_LESS .5 on alpha .25: drawn", 44, 12, 0.0f, 1.0f, 0.0f);
    Want("alpha test GL_GEQUAL .2, four units: drawn", 76, 12, 0.0f, 1.0f, 0.0f);

    /* linear fog 0..1 at eye depth .5 (z = -.5 under this glOrtho): half the
     * fog colour (red); the variant path (unit 0 only) as the control */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 0.0f);
    glFogf(GL_FOG_END, 1.0f);
    glFogfv(GL_FOG_COLOR, (GLfloat *) red);
    glEnable(GL_FOG);
    glColor4f(0.2f, 0.4f, 0.6f, 1.0f);
    Unit(0, tW, GL_MODULATE);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(0.0f, 32.0f, -0.5f);
    glVertex3f(24.0f, 32.0f, -0.5f); glVertex3f(24.0f, 56.0f, -0.5f); glVertex3f(0.0f, 56.0f, -0.5f);
    glEnd();
    Unit(2, tW, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    glBegin(GL_QUADS);
    glVertex3f(32.0f, 32.0f, -0.5f); glVertex3f(56.0f, 32.0f, -0.5f); glVertex3f(56.0f, 56.0f, -0.5f); glVertex3f(32.0f, 56.0f, -0.5f);
    glEnd();
    glDisable(GL_FOG);
    Show();
    Want("fog, unit 0 only (the variant path, the control)", 12, 44, 0.6f, 0.2f, 0.3f);
    Want("fog, units 0 and 2 (the extended path)", 44, 44, 0.6f, 0.2f, 0.3f);
    Reset();
}

/* ---- old -------------------------------------------------------------------------- */

static void OldCases(void)
{
    GLuint lm = Solid(0.5f, 0.5f, 0.5f, 1.0f, GL_RGB), base = Solid(0.8f, 0.6f, 0.4f, 1.0f, GL_RGB);
    static GLfloat va[4 * 3] = { 0, 80, 0, 24, 80, 0, 24, 104, 0, 0, 104, 0 };
    static GLfloat ta[4 * 2] = { 0, 0, 1, 0, 1, 1, 0, 1 };
    GLuint list;

    /* GLQuake's lightmapped surface: unit 0 base x unit 1 light map */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    Unit(0, base, GL_MODULATE); Unit(1, lm, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    Square(0.0f, 0.0f, 24.0f, 24.0f, 2);
    /* an extended draw with blending and culling of its own, then the
     * two-unit draw again: its state sent again */
    Unit(2, tW, GL_MODULATE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glActiveTextureARB(T_TEX0);
    Square(32.0f, 0.0f, 56.0f, 24.0f, 3);
    Square(32.0f, 0.0f, 56.0f, 24.0f, 3);
    glDisable(GL_BLEND);
    Unit(2, 0, 0);
    glActiveTextureARB(T_TEX0);
    Square(64.0f, 0.0f, 88.0f, 24.0f, 2);
    Show();
    Want("GLQuake-like two units modulated (the variant path)", 12, 12, 0.4f, 0.3f, 0.2f);
    Want("three units, blended GL_ONE, GL_ONE twice", 44, 12, 0.8f, 0.6f, 0.4f);
    Want("two units again after it: unblended", 76, 12, 0.4f, 0.3f, 0.2f);

    /* an array draw and a display list with three units (unit 2's coordinate
     * the current one: a solid texture) */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    Unit(0, base, GL_MODULATE); Unit(2, lm, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    glClientActiveTextureARB(T_TEX0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, va);
    glTexCoordPointer(2, GL_FLOAT, 0, ta);
    glDrawArrays(GL_QUADS, 0, 4);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    Square(32.0f, 80.0f, 56.0f, 104.0f, 3);
    glEndList();
    glCallList(list);
    glDeleteLists(list, 1);
    Show();
    Want("array draw, units 0 and 2", 12, 92, 0.4f, 0.3f, 0.2f);
    Want("display list, units 0 and 2", 44, 92, 0.4f, 0.3f, 0.2f);
    glDeleteTextures(1, &lm); glDeleteTextures(1, &base);

    /* GL_COMPILE: a glBindTexture in the list runs at once, and glEndList puts
     * back every unit's binding glNewList found. Units 2 and 3 bound to
     * (1,1,.5) and (1,.5,1), the list binding (.1,.2,.3) and (.8,.4,.2) there:
     * the next draw in the first two, (1,.5,.5); after glCallList in the
     * list's, (.08,.08,.06). The active unit is unit 0 again after it. */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    Unit(0, tW, GL_MODULATE); Unit(2, tC2, GL_MODULATE); Unit(3, tC0, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glActiveTextureARB(T_TEX0 + 2);
    glBindTexture(GL_TEXTURE_2D, tT2);
    glActiveTextureARB(T_TEX0 + 3);
    glBindTexture(GL_TEXTURE_2D, tT);
    glEndList();
    {
        GLint active = 0;

        glGetIntegerv(T_ACTIVE, &active);
        WantInt("GL_COMPILE: the active unit after glEndList", active, T_TEX0);
    }
    Square(0.0f, 0.0f, 24.0f, 24.0f, 4);
    glCallList(list);
    glActiveTextureARB(T_TEX0);
    Square(32.0f, 0.0f, 56.0f, 24.0f, 4);
    glDeleteLists(list, 1);
    Show();
    Want("GL_COMPILE binding units 2 and 3: the draw after it in the textures before it", 12, 12, 1.0f, 0.5f, 0.5f);
    Want("glCallList of it: the list's textures on units 2 and 3", 44, 12, 0.08f, 0.08f, 0.06f);
    Reset();
}

static void Run(void)
{
    MakeTextures();
    if (Selected("ext"))
        ExtCases();
    if (Selected("units"))
        UnitsCases();
    if (Selected("combine"))
        CombineCases();
    if (Selected("board"))
        BoardCases();
    if (Selected("lit"))
        LitCases();
    if (Selected("fogat"))
        FogAtCases();
    if (Selected("old"))
        OldCases();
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
                            P96SA_Depth, 32, P96SA_Title, (ULONG) "UnitsTest", TAG_DONE)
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
        Printf("UnitsTest: no context\n");
        goto out;
    }
    ctx = TRUE;
    Printf("UnitsTest: GL_RENDERER %s\n", (LONG) glGetString(GL_RENDERER));
    Ortho();
    Run();
    mglDeleteContext();
    ctx = FALSE;
    Printf("UnitsTest: %ld passed, %ld failed\n", passed, failed);
    rc = failed ? RETURN_WARN : RETURN_OK;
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
