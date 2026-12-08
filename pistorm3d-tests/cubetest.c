/*
 * CubeTest -- GL_ARB_texture_cube_map and texture coordinate generation per
 * unit (GL_REFLECTION_MAP, GL_NORMAL_MAP, GL_R) on minigl 31.x: stage C of
 * GLBench's Motherboard support, drawn through the generated shaders. A bitmap
 * context on a 128 x 128 bitmap, friend of an 800 x 600 32-bit P96 screen;
 * every check reads pixels back and prints PASS or FAIL with what it got and
 * what it wanted.
 *
 *   ext     the two names in GL_EXTENSIONS; GL_MAX_CUBE_MAP_TEXTURE_SIZE; the
 *           cube map binding and enable per unit (glGetIntegerv, glIsEnabled);
 *           GL_TEXTURE_GEN_R and GL_TEXTURE_GEN_S per unit; a GL_COMPILE list
 *           binding cube maps leaves the bindings it found, glCallList binds
 *           its own; the errors: a cube
 *           map bound as 2D and back, a face not square, a face upload with no
 *           cube map bound, the proxy target, GL_R's GL_SPHERE_MAP, GL_Q
 *   cube    GLBench's tex.cube exactly: a 16 x 16 GL_RGB cube map, NEAREST,
 *           six colours, glTexCoord4f(dir, 1) on unit 0, GL_REPLACE
 *   faces   each face picked by its major axis, negative axes too, and each
 *           face's s and t orientation (GL 1.3 table 3.21): a face's red its
 *           own, its green the s half, its blue the t half -- a flipped or
 *           swapped face shows in one channel; a longer direction (the TMU
 *           divides by the major axis)
 *   mip     a mipmapped cube map (64 x 64, seven levels, NEAREST_MIPMAP_
 *           NEAREST, every face and level its own colour): each face's level
 *           0 magnified and level 2 minified
 *   sub     glTexSubImage2D into a face; glCopyTexSubImage2D into a face; an
 *           incomplete cube map (five faces) turns the unit off
 *   unit1   a cube map on unit 1 (GL_NORMAL_MAP texgen on unit 1) with unit 0's
 *           2D texture by its own coordinate; unit 0's own texgen
 *           (GL_OBJECT_LINEAR, the variant path's) beside unit 1's; the cube
 *           map taking precedence over a 2D texture on the same unit
 *   refl    GLBench's tnl.texgen.reflection and .normalmap exactly (unlit,
 *           GL_REPLACE), then lit (one light, GL_MODULATE: GPU lighting with
 *           the generated cube coordinates); GL_R's own planes
 *           (GL_OBJECT_LINEAR, GL_EYE_LINEAR on S, T and R)
 *   array   the Motherboard's chrome: glInterleavedArrays(GL_T2F_N3F_V3F),
 *           glLockArraysEXT, glDrawElements, GL_REFLECTION_MAP on S, T, R
 *   ball    the Motherboard's ball: lit, unit 0 GL_MODULATE 2D texture from the
 *           array, unit 1 cube map with GL_REFLECTION_MAP and GL_COMBINE
 *           INTERPOLATE(PREVIOUS, TEXTURE, CONSTANT alpha .72)
 *   matrix  unit 0's texture matrix on a cube map's s,t,r (a turn, a move)
 *   old     the variant path afterwards: GLBench's tnl.texgen.sphere (unit 0,
 *           GL_SPHERE_MAP) and a plain 2D draw
 *   glu     gluBuild2DMipmaps once a face (GL 1.3's idiom): a 1-texel checker,
 *           each face its colour; level 0 magnified (a black and a coloured
 *           texel), level 2 minified (the checker's average, half the colour)
 *   incomp  a cube map enabled but incomplete (five faces) over an enabled 2D
 *           texture: the unit acts as disabled (the primary colour), alone and
 *           beside a 2D texture on unit 1 -- never the unit's 2D texture
 *   param   (CubeTest31 only: built against a 31.x header with the
 *           glGetTexParameter* slots, which needs stage A's library too)
 *           glTexParameteri/fv on GL_TEXTURE_CUBE_MAP read back with
 *           glGetTexParameteriv/fv: GL_TEXTURE_WRAP_R (default GL_REPEAT,
 *           GL_CLAMP_TO_EDGE, GL_CLAMP), the filters, the border colour and the
 *           maximum anisotropy on a cube map; a 2D texture's WRAP_R GL_REPEAT
 *
 * Wanted values come from GL 1.3 (2.10.4 for texgen, 3.8.6 table 3.21 for the
 * face and its s,t), worked out beside each check.
 *
 * Build like the other PiStorm3D tests, against the MiniGL 29.1 SDK:
 *   m68k-amigaos-gcc -std=gnu99 -noixemul -m68020 -m68881 -O2 -Wall -Wno-pointer-sign \
 *     -Wno-unused-function -I$MGLSDK/minigl-shared-library/include -I$P96 cubetest.c \
 *     -L$MGLSDK/lib -lminigl -lm -lamiga -o CubeTest
 *
 * CubeTest31: the same source against this repo's 31.x include directory and
 * the client import library (libminigl_dispatch.a), as BorderTest31:
 *   m68k-amigaos-gcc ... -I<repo>/minigl-shared-library/include -I$P96 cubetest.c \
 *     -L<build> -lminigl_dispatch -lm -lamiga -o CubeTest31
 *
 * Usage: CubeTest [CASE ext|cube|faces|mip|sub|unit1|refl|array|ball|matrix|old|glu|incomp|param ...]
 */
#include <stdio.h>
#include <math.h>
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

/* Real GL values (the 29.1 SDK has some, not these). */
#define T_NORMAL_MAP          0x8511
#define T_REFLECTION_MAP      0x8512
#define T_CUBE_MAP            0x8513
#define T_CUBE_BINDING        0x8514
#define T_CUBE_POS_X          0x8515
#define T_PROXY_CUBE_MAP      0x851B
#define T_MAX_CUBE_SIZE       0x851C
#define T_R                   0x2002
#define T_Q                   0x2003
#define T_GEN_R               0x0C62
#define T_GEN_Q               0x0C63
#define T_T2F_N3F_V3F         0x2A2B
#define T_TEX0                0x84C0
#define T_COMBINE             0x8570
#define T_COMBINE_RGB         0x8571
#define T_INTERPOLATE         0x8575
#define T_CONSTANT            0x8576
#define T_PREVIOUS            0x8578
#define T_SRC0_RGB            0x8580
#define T_OP0_RGB             0x8590
#define T_TEXTURE             0x1702

const char ver[] = "$VER: CubeTest 1.1 (8.12.2026)";
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *P96Base;

static struct Screen *scr;
static struct BitMap *bm;
static struct RastPort rp;
static LONG passed, failed;
static LONG tol = 6;
static STRPTR *wanted;

/* GLBench's face colours, +X -X +Y -Y +Z -Z (ft_tex.c, ft_tnl.c) */
static const float face_col[6][3] =
{
    { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f },
    { 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f }
};
static const char *face_name[6] = { "+X", "-X", "+Y", "-Y", "+Z", "-Z" };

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

/* Pixel space: vertex (x, y) is pixel (x, y), y down. */
static void Ortho(void)
{
    glViewport(0, 0, S, S);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, (GLdouble) S, (GLdouble) S, 0.0, -20.0, 20.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

/* GLBench's FarOrtho (ft_tnl.c): the frame 5000 units away, vertex (x, y, 0)
 * at eye (x - 32, y - 32, -5000) -- here with y down, so vertex (x, y) is
 * still pixel (x, y); eye space is GLBench's exactly. */
static void FarOrtho(void)
{
    glViewport(0, 0, S, S);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-32.0, 96.0, 96.0, -32.0, 1.0, 10000.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(-32.0f, -32.0f, -5000.0f);
}

static void TexGenOff(void)
{
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    glDisable(T_GEN_R);
}

static void Reset(void)
{
    int u;

    for (u = 3; u >= 0; u--)
    {
        glActiveTextureARB((GLenum) (T_TEX0 + u));
        glDisable(GL_TEXTURE_2D);
        glDisable(T_CUBE_MAP);
        TexGenOff();
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    }
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);
    glDisable(GL_NORMALIZE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glShadeModel(GL_SMOOTH);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glNormal3f(0.0f, 0.0f, 1.0f);
    Ortho();
    ClearErrors();
}

/* ---- textures --------------------------------------------------------------------- */

/* A cube map, `size` x `size` GL_RGB faces each of one colour (col[f]),
 * GL_NEAREST: GLBench's tex.cube and tnl.texgen textures at 16. */
static GLuint CubeSolid(const float col[6][3], int size)
{
    static GLubyte px[64 * 64 * 3];
    GLuint t = 0;
    int f, k;

    glGenTextures(1, &t);
    glBindTexture(T_CUBE_MAP, t);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    for (f = 0; f < 6; f++)
    {
        for (k = 0; k < size * size; k++)
        {
            px[k * 3] = (GLubyte) B8(col[f][0]);
            px[k * 3 + 1] = (GLubyte) B8(col[f][1]);
            px[k * 3 + 2] = (GLubyte) B8(col[f][2]);
        }
        glTexImage2D((GLenum) (T_CUBE_POS_X + f), 0, GL_RGB, size, size, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    }
    return t;
}

/* The orientation texture: 16 x 16 a face, red the face's own (.1 + .15 f),
 * green .25 for s < 1/2 and .75 above, blue the same for t (row 0 is t 0). */
static float QR(int f) { return 0.1f + 0.15f * (float) f; }
static float QH(int half) { return half ? 0.75f : 0.25f; }

static GLuint CubeQuadrants(void)
{
    static GLubyte px[16 * 16 * 3];
    GLuint t = 0;
    int f, x, y;

    glGenTextures(1, &t);
    glBindTexture(T_CUBE_MAP, t);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    for (f = 0; f < 6; f++)
    {
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++)
            {
                GLubyte *p = &px[(y * 16 + x) * 3];

                p[0] = (GLubyte) B8(QR(f));
                p[1] = (GLubyte) B8(QH(x >= 8));
                p[2] = (GLubyte) B8(QH(y >= 8));
            }
        glTexImage2D((GLenum) (T_CUBE_POS_X + f), 0, GL_RGB, 16, 16, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    }
    return t;
}

/* The direction whose face is f and whose face coordinates are s, t: GL 1.3
 * table 3.21 inverted with m_a = 1 (s_c = 2s - 1, t_c = 2t - 1). */
static void DirFor(int f, float s, float t, float *d)
{
    float sc = 2.0f * s - 1.0f, tc = 2.0f * t - 1.0f;

    switch (f)
    {
        case 0: d[0] = 1.0f;  d[1] = -tc;   d[2] = -sc;   break;   /* +X: sc -rz, tc -ry */
        case 1: d[0] = -1.0f; d[1] = -tc;   d[2] = sc;    break;   /* -X: sc  rz, tc -ry */
        case 2: d[0] = sc;    d[1] = 1.0f;  d[2] = tc;    break;   /* +Y: sc  rx, tc  rz */
        case 3: d[0] = sc;    d[1] = -1.0f; d[2] = -tc;   break;   /* -Y: sc  rx, tc -rz */
        case 4: d[0] = sc;    d[1] = -tc;   d[2] = 1.0f;  break;   /* +Z: sc  rx, tc -ry */
        default: d[0] = -sc;  d[1] = -tc;   d[2] = -1.0f; break;   /* -Z: sc -rx, tc -ry */
    }
}

/* A quad x0..x1, y0..y1 with one texture coordinate (dir, 1) on unit 0. */
static void DirQuad(float x0, float y0, float x1, float y1, const float *d)
{
    glBegin(GL_QUADS);
    glTexCoord4f(d[0], d[1], d[2], 1.0f);
    glVertex2f(x0, y0);
    glVertex2f(x1, y0);
    glVertex2f(x1, y1);
    glVertex2f(x0, y1);
    glEnd();
}

/* GLBench's NQuad (ft_tnl.c): a quad at z 0 with one normal. */
static void NQuad(float x0, float y0, float x1, float y1, float nx, float ny, float nz)
{
    glBegin(GL_QUADS);
    glNormal3f(nx, ny, nz);
    glVertex3f(x0, y0, 0.0f);
    glVertex3f(x1, y0, 0.0f);
    glVertex3f(x1, y1, 0.0f);
    glVertex3f(x0, y1, 0.0f);
    glEnd();
}

static float Dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void Unit3(float *v)
{
    float l = (float) sqrt((double) Dot(v, v));

    if (l > 0.0f)
    {
        v[0] /= l;
        v[1] /= l;
        v[2] /= l;
    }
}

/* the cube face (s, t, r) selects: its major axis (GLBench's Face) */
static int Face(const float *v)
{
    float ax = v[0] < 0.0f ? -v[0] : v[0];
    float ay = v[1] < 0.0f ? -v[1] : v[1];
    float az = v[2] < 0.0f ? -v[2] : v[2];

    if (ax >= ay && ax >= az)
        return (v[0] > 0.0f) ? 0 : 1;
    if (ay >= az)
        return (v[1] > 0.0f) ? 2 : 3;
    return (v[2] > 0.0f) ? 4 : 5;
}

/* GL_REFLECTION_MAP's r = u - 2 n (n.u), u the unit eye vector of (x, y)
 * under FarOrtho (GLBench's FarU, the pixel centre) */
static void Refl(float x, float y, const float *n, float *r)
{
    float u[3], d;
    int i;

    u[0] = x + 0.5f - 32.0f;
    u[1] = y + 0.5f - 32.0f;
    u[2] = -5000.0f;
    Unit3(u);
    d = Dot(n, u);
    for (i = 0; i < 3; i++)
        r[i] = u[i] - 2.0f * n[i] * d;
}

static void TexGenAll(GLenum mode)
{
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, mode);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, mode);
    glTexGeni(T_R, GL_TEXTURE_GEN_MODE, mode);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
    glEnable(T_GEN_R);
}

/* ---- ext -------------------------------------------------------------------------- */

static void ExtCases(void)
{
    const char *ext = (const char *) glGetString(GL_EXTENSIONS);
    GLint i = 0;
    GLuint c1 = 0, c2 = 0, t2 = 0;
    static GLubyte px[16 * 16 * 3];

    Reset();
    WantInt("GL_ARB_texture_cube_map in GL_EXTENSIONS",
            (LONG) (ext != NULL && strstr(ext, "GL_ARB_texture_cube_map") != NULL), 1);
    WantInt("GL_EXT_texture_cube_map in GL_EXTENSIONS",
            (LONG) (ext != NULL && strstr(ext, "GL_EXT_texture_cube_map") != NULL), 1);
    glGetIntegerv(T_MAX_CUBE_SIZE, &i);
    WantInt("glGetIntegerv(GL_MAX_CUBE_MAP_TEXTURE_SIZE)", (LONG) i, 4096);
    i = -1;
    glGetIntegerv(T_CUBE_BINDING, &i);
    WantInt("GL_TEXTURE_BINDING_CUBE_MAP at the start", (LONG) i, 0);
    WantInt("  no error", (LONG) glGetError(), GL_NO_ERROR);

    /* the binding and enable are per unit */
    glGenTextures(1, &c1);
    glGenTextures(1, &c2);
    glGenTextures(1, &t2);
    glActiveTextureARB(T_TEX0);
    glBindTexture(T_CUBE_MAP, c1);
    glEnable(T_CUBE_MAP);
    glActiveTextureARB(T_TEX0 + 2);
    glBindTexture(T_CUBE_MAP, c2);
    glGetIntegerv(T_CUBE_BINDING, &i);
    WantInt("GL_TEXTURE_BINDING_CUBE_MAP on unit 2", (LONG) i, (LONG) c2);
    WantInt("glIsEnabled(GL_TEXTURE_CUBE_MAP) on unit 2", (LONG) glIsEnabled(T_CUBE_MAP), 0);
    glActiveTextureARB(T_TEX0);
    glGetIntegerv(T_CUBE_BINDING, &i);
    WantInt("GL_TEXTURE_BINDING_CUBE_MAP on unit 0", (LONG) i, (LONG) c1);
    WantInt("glIsEnabled(GL_TEXTURE_CUBE_MAP) on unit 0", (LONG) glIsEnabled(T_CUBE_MAP), 1);
    WantInt("  no error", (LONG) glGetError(), GL_NO_ERROR);

    /* texgen enables are per unit, GL_R among them */
    glActiveTextureARB(T_TEX0 + 1);
    glEnable(T_GEN_R);
    glEnable(GL_TEXTURE_GEN_S);
    WantInt("glEnable(GL_TEXTURE_GEN_R): no error", (LONG) glGetError(), GL_NO_ERROR);
    WantInt("glIsEnabled(GL_TEXTURE_GEN_R) on unit 1", (LONG) glIsEnabled(T_GEN_R), 1);
    WantInt("glIsEnabled(GL_TEXTURE_GEN_S) on unit 1", (LONG) glIsEnabled(GL_TEXTURE_GEN_S), 1);
    glActiveTextureARB(T_TEX0);
    WantInt("glIsEnabled(GL_TEXTURE_GEN_R) on unit 0", (LONG) glIsEnabled(T_GEN_R), 0);
    WantInt("glIsEnabled(GL_TEXTURE_GEN_S) on unit 0", (LONG) glIsEnabled(GL_TEXTURE_GEN_S), 0);
    glTexGeni(T_R, GL_TEXTURE_GEN_MODE, T_REFLECTION_MAP);
    WantInt("glTexGeni(GL_R, GL_REFLECTION_MAP): no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexGeni(T_R, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    WantInt("glTexGeni(GL_R, GL_SPHERE_MAP): GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexGeni(T_Q, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
    WantInt("glTexGeni(GL_Q): GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glEnable(T_GEN_Q);
    WantInt("glEnable(GL_TEXTURE_GEN_Q): GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glActiveTextureARB(T_TEX0 + 1);
    TexGenOff();
    glActiveTextureARB(T_TEX0);

    /* the errors */
    glBindTexture(GL_TEXTURE_2D, c1);
    WantInt("glBindTexture(GL_TEXTURE_2D, a cube map): GL_INVALID_OPERATION", (LONG) glGetError(), GL_INVALID_OPERATION);
    glBindTexture(GL_TEXTURE_2D, t2);
    glBindTexture(T_CUBE_MAP, t2);
    WantInt("glBindTexture(GL_TEXTURE_CUBE_MAP, a 2D texture): GL_INVALID_OPERATION", (LONG) glGetError(), GL_INVALID_OPERATION);
    glGetIntegerv(T_CUBE_BINDING, &i);
    WantInt("  the cube map binding left alone", (LONG) i, (LONG) c1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glTexImage2D(T_CUBE_POS_X, 0, GL_RGB, 16, 8, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    WantInt("glTexImage2D(a face, 16 x 8): GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    glTexImage2D(T_PROXY_CUBE_MAP, 0, GL_RGB, 16, 16, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    WantInt("glTexImage2D(GL_PROXY_TEXTURE_CUBE_MAP): GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glTexImage2D(T_CUBE_MAP, 0, GL_RGB, 16, 16, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    WantInt("glTexImage2D(GL_TEXTURE_CUBE_MAP itself): GL_INVALID_ENUM", (LONG) glGetError(), GL_INVALID_ENUM);
    glBindTexture(T_CUBE_MAP, 0);
    glTexImage2D(T_CUBE_POS_X, 0, GL_RGB, 16, 16, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    WantInt("glTexImage2D(a face) with no cube map bound: GL_INVALID_OPERATION", (LONG) glGetError(), GL_INVALID_OPERATION);
    glBindTexture(T_CUBE_MAP, c1);
    glTexImage2D(T_CUBE_POS_X + 5, 0, GL_RGB, 16, 16, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    WantInt("glTexImage2D(GL_TEXTURE_CUBE_MAP_NEGATIVE_Z, 16 x 16): no error", (LONG) glGetError(), GL_NO_ERROR);
    glTexParameteri(T_CUBE_MAP, 0x8072 /* GL_TEXTURE_WRAP_R */, GL_REPEAT);
    WantInt("glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R): no error", (LONG) glGetError(), GL_NO_ERROR);
    /* GL_COMPILE: a cube map bind in the list runs at once, and glEndList
     * puts back the cube map bindings glNewList found, every unit's */
    {
        GLuint list = glGenLists(1);

        glActiveTextureARB(T_TEX0 + 3);
        glBindTexture(T_CUBE_MAP, c2);
        glActiveTextureARB(T_TEX0);
        glNewList(list, GL_COMPILE);
        glBindTexture(T_CUBE_MAP, c2);
        glActiveTextureARB(T_TEX0 + 3);
        glBindTexture(T_CUBE_MAP, c1);
        glActiveTextureARB(T_TEX0);
        glEndList();
        glGetIntegerv(T_CUBE_BINDING, &i);
        WantInt("GL_COMPILE binding cube maps: unit 0's binding as found", (LONG) i, (LONG) c1);
        glActiveTextureARB(T_TEX0 + 3);
        glGetIntegerv(T_CUBE_BINDING, &i);
        WantInt("  unit 3's as found", (LONG) i, (LONG) c2);
        glActiveTextureARB(T_TEX0);
        glCallList(list);
        glGetIntegerv(T_CUBE_BINDING, &i);
        WantInt("  glCallList binds the list's: unit 0", (LONG) i, (LONG) c2);
        glActiveTextureARB(T_TEX0 + 3);
        glGetIntegerv(T_CUBE_BINDING, &i);
        WantInt("  unit 3", (LONG) i, (LONG) c1);
        glBindTexture(T_CUBE_MAP, 0);
        glActiveTextureARB(T_TEX0);
        glBindTexture(T_CUBE_MAP, c1);
        glDeleteLists(list, 1);
        WantInt("  no error", (LONG) glGetError(), GL_NO_ERROR);
    }
    glDeleteTextures(1, &c1);
    glGetIntegerv(T_CUBE_BINDING, &i);
    WantInt("glDeleteTextures of the bound cube map: binding 0", (LONG) i, 0);
    glDeleteTextures(1, &c2);
    glDeleteTextures(1, &t2);
    Reset();
}

/* ---- cube: GLBench's tex.cube ----------------------------------------------------- */

static void CubeCases(void)
{
    static const float fc[6][3] =
    {
        { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f },
        { 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f }
    };
    static const float dir[6][3] =
    {
        { 1.0f, 0.1f, 0.1f }, { -1.0f, 0.1f, 0.1f }, { 0.1f, 1.0f, 0.1f },
        { 0.1f, -1.0f, 0.1f }, { 0.1f, 0.1f, 1.0f }, { 0.1f, 0.1f, -1.0f }
    };
    GLuint t;
    int k;
    char what[64];

    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    t = CubeSolid(fc, 16);
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, t);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    for (k = 0; k < 6; k++)
    {
        float x = (float) (k * 10 + 2);

        glBegin(GL_QUADS);
        glTexCoord4f(dir[k][0], dir[k][1], dir[k][2], 1.0f);
        glVertex2f(x, 20.0f);
        glVertex2f(x + 10.0f, 20.0f);
        glVertex2f(x + 10.0f, 44.0f);
        glVertex2f(x, 44.0f);
        glEnd();
    }
    glDisable(T_CUBE_MAP);
    WantInt("tex.cube draws: no error", (LONG) glGetError(), GL_NO_ERROR);
    Show();
    for (k = 0; k < 6; k++)
    {
        sprintf(what, "tex.cube face %s", face_name[k]);
        Want(what, k * 10 + 2 + 5, 32, fc[k][0], fc[k][1], fc[k][2]);
    }
    glDeleteTextures(1, &t);
    Reset();
}

/* ---- faces: each face and its orientation ----------------------------------------- */

static void FacesCases(void)
{
    static const float qs[4] = { 0.25f, 0.75f, 0.25f, 0.75f };
    static const float qt[4] = { 0.25f, 0.25f, 0.75f, 0.75f };
    GLuint t;
    int f, q;
    float d[3];
    char what[80];

    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    t = CubeQuadrants();
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, t);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    /* face f's four quadrants in a 2 x 2 block of 8 x 8 quads at (20 f, 4) */
    for (f = 0; f < 6; f++)
        for (q = 0; q < 4; q++)
        {
            float x = (float) (f * 20 + 2 + (q & 1) * 9), y = (float) (4 + (q >> 1) * 9);

            DirFor(f, qs[q], qt[q], d);
            DirQuad(x, y, x + 8.0f, y + 8.0f, d);
        }
    /* a longer direction, 2.5 times: the same texels (+Z's quadrant 1, -X's 2) */
    DirFor(4, 0.75f, 0.25f, d);
    d[0] *= 2.5f; d[1] *= 2.5f; d[2] *= 2.5f;
    DirQuad(2.0f, 40.0f, 10.0f, 48.0f, d);
    DirFor(1, 0.25f, 0.75f, d);
    d[0] *= 2.5f; d[1] *= 2.5f; d[2] *= 2.5f;
    DirQuad(12.0f, 40.0f, 20.0f, 48.0f, d);
    Show();
    for (f = 0; f < 6; f++)
        for (q = 0; q < 4; q++)
        {
            LONG x = (LONG) (f * 20 + 2 + (q & 1) * 9 + 4), y = (LONG) (4 + (q >> 1) * 9 + 4);

            sprintf(what, "face %s s %s t %s (red: face, green: s, blue: t)", face_name[f],
                    qs[q] < 0.5f ? "lo" : "hi", qt[q] < 0.5f ? "lo" : "hi");
            Want(what, x, y, QR(f), QH(qs[q] > 0.5f), QH(qt[q] > 0.5f));
        }
    Want("+Z s hi t lo, direction 2.5 times as long", 6, 44, QR(4), QH(1), QH(0));
    Want("-X s lo t hi, direction 2.5 times as long", 16, 44, QR(1), QH(0), QH(1));
    glDisable(T_CUBE_MAP);
    glDeleteTextures(1, &t);
    Reset();
}

/* ---- mip: a mipmapped cube map ---------------------------------------------------- */

static float MipR(int f) { return 0.1f + 0.16f * (float) f; }
static float MipG(int l) { return 0.1f + 0.13f * (float) l; }
static float MipB(int l) { return 0.9f - 0.12f * (float) l; }

static void MipCases(void)
{
    static GLubyte px[64 * 64 * 3];
    GLuint t = 0;
    int f, l, k, w;
    float d[4][3];
    char what[80];

    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glGenTextures(1, &t);
    glBindTexture(T_CUBE_MAP, t);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    /* level 0 of every face first, then the levels above (the order GLBench
     * and gluBuild2DMipmaps-style loaders use differ; both must work) */
    for (l = 0; l < 7; l++)
        for (f = 0; f < 6; f++)
        {
            w = 64 >> l;
            for (k = 0; k < w * w; k++)
            {
                px[k * 3] = (GLubyte) B8(MipR(f));
                px[k * 3 + 1] = (GLubyte) B8(MipG(l));
                px[k * 3 + 2] = (GLubyte) B8(MipB(l));
            }
            glTexImage2D((GLenum) (T_CUBE_POS_X + f), l, GL_RGB, w, w, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
        }
    WantInt("seven levels of six faces: no error", (LONG) glGetError(), GL_NO_ERROR);
    glEnable(T_CUBE_MAP);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    for (f = 0; f < 6; f++)
    {
        float x = (float) (f * 21);

        /* magnified: s,t .4 to .6 (12.8 texels) over 18 pixels -- level 0 */
        DirFor(f, 0.4f, 0.4f, d[0]); DirFor(f, 0.6f, 0.4f, d[1]);
        DirFor(f, 0.6f, 0.6f, d[2]); DirFor(f, 0.4f, 0.6f, d[3]);
        glBegin(GL_QUADS);
        glTexCoord4f(d[0][0], d[0][1], d[0][2], 1.0f); glVertex2f(x, 4.0f);
        glTexCoord4f(d[1][0], d[1][1], d[1][2], 1.0f); glVertex2f(x + 18.0f, 4.0f);
        glTexCoord4f(d[2][0], d[2][1], d[2][2], 1.0f); glVertex2f(x + 18.0f, 22.0f);
        glTexCoord4f(d[3][0], d[3][1], d[3][2], 1.0f); glVertex2f(x, 22.0f);
        glEnd();
        /* minified: the whole face (64 texels) over 14 pixels, 4.6 texels a
         * pixel -- LOD 2.2, level 2 (NEAREST_MIPMAP_NEAREST rounds) */
        DirFor(f, 0.0f, 0.0f, d[0]); DirFor(f, 1.0f, 0.0f, d[1]);
        DirFor(f, 1.0f, 1.0f, d[2]); DirFor(f, 0.0f, 1.0f, d[3]);
        glBegin(GL_QUADS);
        glTexCoord4f(d[0][0], d[0][1], d[0][2], 1.0f); glVertex2f(x, 30.0f);
        glTexCoord4f(d[1][0], d[1][1], d[1][2], 1.0f); glVertex2f(x + 14.0f, 30.0f);
        glTexCoord4f(d[2][0], d[2][1], d[2][2], 1.0f); glVertex2f(x + 14.0f, 44.0f);
        glTexCoord4f(d[3][0], d[3][1], d[3][2], 1.0f); glVertex2f(x, 44.0f);
        glEnd();
    }
    Show();
    for (f = 0; f < 6; f++)
    {
        sprintf(what, "mipmapped cube %s, magnified: level 0", face_name[f]);
        Want(what, f * 21 + 9, 13, MipR(f), MipG(0), MipB(0));
        sprintf(what, "mipmapped cube %s, minified 4.6x: level 2", face_name[f]);
        Want(what, f * 21 + 7, 37, MipR(f), MipG(2), MipB(2));
    }
    glDisable(T_CUBE_MAP);
    glDeleteTextures(1, &t);
    Reset();
}

/* ---- sub: sub-images, copies, an incomplete cube map ------------------------------ */

static void SubCases(void)
{
    static GLubyte white[8 * 8 * 3];
    static const float fc[6][3] =
    {
        { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f },
        { 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 0.0f }
    };
    GLuint t, t5 = 0;
    float d[3];
    int k;

    for (k = 0; k < 8 * 8 * 3; k++)
        white[k] = 255;
    Reset();
    t = CubeSolid(fc, 16);
    /* +Z's middle 8 x 8 white */
    glTexSubImage2D(T_CUBE_POS_X + 4, 0, 4, 4, 8, 8, GL_RGB, GL_UNSIGNED_BYTE, white);
    WantInt("glTexSubImage2D(+Z): no error", (LONG) glGetError(), GL_NO_ERROR);
    /* -X from the framebuffer: a clear of (.3, .6, .9) */
    Begin(0.3f, 0.6f, 0.9f);
    glCopyTexSubImage2D(T_CUBE_POS_X + 1, 0, 0, 0, 0, 0, 16, 16);
    WantInt("glCopyTexSubImage2D(-X): no error", (LONG) glGetError(), GL_NO_ERROR);
    Begin(0.0f, 0.0f, 0.0f);
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, t);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    DirFor(4, 0.5f, 0.5f, d);
    DirQuad(2.0f, 2.0f, 14.0f, 14.0f, d);
    DirFor(4, 0.125f, 0.125f, d);
    DirQuad(18.0f, 2.0f, 30.0f, 14.0f, d);
    DirFor(1, 0.5f, 0.5f, d);
    DirQuad(34.0f, 2.0f, 46.0f, 14.0f, d);
    DirFor(0, 0.5f, 0.5f, d);
    DirQuad(50.0f, 2.0f, 62.0f, 14.0f, d);

    /* five faces: incomplete, the unit is off -- the primary colour */
    glGenTextures(1, &t5);
    glBindTexture(T_CUBE_MAP, t5);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    for (k = 0; k < 5; k++)
        glTexImage2D((GLenum) (T_CUBE_POS_X + k), 0, GL_RGB, 8, 8, 0, GL_RGB, GL_UNSIGNED_BYTE, white);
    glColor4f(0.2f, 0.4f, 0.6f, 1.0f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    DirFor(0, 0.5f, 0.5f, d);
    DirQuad(66.0f, 2.0f, 78.0f, 14.0f, d);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    Show();
    Want("glTexSubImage2D: +Z's middle white", 8, 8, 1.0f, 1.0f, 1.0f);
    Want("  +Z's corner still blue", 24, 8, 0.0f, 0.0f, 1.0f);
    Want("glCopyTexSubImage2D: -X the clear colour", 40, 8, 0.3f, 0.6f, 0.9f);
    Want("  +X untouched", 56, 8, 1.0f, 0.0f, 0.0f);
    Want("five faces of six: no texture, the primary colour", 72, 8, 0.2f, 0.4f, 0.6f);
    glDisable(T_CUBE_MAP);
    glDeleteTextures(1, &t);
    glDeleteTextures(1, &t5);
    Reset();
}

/* ---- unit1: a cube map on unit 1, texgen per unit ---------------------------------- */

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

static GLuint Solid2D(float r, float g, float b)
{
    static GLubyte px[8 * 8 * 4];
    GLuint t = 0;
    int i;

    for (i = 0; i < 64; i++)
    {
        px[i * 4 + 0] = (GLubyte) B8(r);
        px[i * 4 + 1] = (GLubyte) B8(g);
        px[i * 4 + 2] = (GLubyte) B8(b);
        px[i * 4 + 3] = 255;
    }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return t;
}

static void Unit1Cases(void)
{
    GLuint cube, halves, solid;
    static const GLfloat sx[4] = { 1.0f / 32.0f, 0.0f, 0.0f, 0.0f };

    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glActiveTextureARB(T_TEX0 + 1);
    cube = CubeSolid(face_col, 16);
    glActiveTextureARB(T_TEX0);
    halves = Halves();
    solid = Solid2D(0.8f, 0.6f, 0.4f);

    /* unit 0: the halves by s 0..1 across x 0..32; unit 1: the cube map by
     * GL_NORMAL_MAP from the normal (0, -1, .2): -Y, magenta */
    glActiveTextureARB(T_TEX0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, halves);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glActiveTextureARB(T_TEX0 + 1);
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, cube);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    TexGenAll(T_NORMAL_MAP);
    glActiveTextureARB(T_TEX0);
    glNormal3f(0.0f, -1.0f, 0.2f);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(32.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(32.0f, 16.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, 16.0f);
    glEnd();

    /* unit 0's own texgen, GL_OBJECT_LINEAR on S (the variant path's mode),
     * beside unit 1's: s = x / 32, the same halves */
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
    glTexGenfv(GL_S, GL_OBJECT_PLANE, (GLfloat *) sx);
    glEnable(GL_TEXTURE_GEN_S);
    glNormal3f(0.2f, 0.1f, 1.0f);   /* unit 1: +Z, blue */
    glBegin(GL_QUADS);
    glTexCoord2f(0.9f, 0.5f); glVertex2f(0.0f, 20.0f);
    glVertex2f(32.0f, 20.0f);
    glVertex2f(32.0f, 36.0f);
    glVertex2f(0.0f, 36.0f);
    glEnd();
    glDisable(GL_TEXTURE_GEN_S);

    /* unit 1 off; unit 0 a 2D texture and a cube map both enabled: the cube
     * map (GL_NORMAL_MAP on unit 0 now) takes precedence */
    glActiveTextureARB(T_TEX0 + 1);
    glDisable(T_CUBE_MAP);
    TexGenOff();
    glActiveTextureARB(T_TEX0);
    glBindTexture(GL_TEXTURE_2D, solid);
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, cube);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    TexGenAll(T_NORMAL_MAP);
    glNormal3f(-1.0f, 0.3f, 0.2f);  /* -X, cyan */
    glBegin(GL_QUADS);
    glTexCoord2f(0.5f, 0.5f); glVertex2f(40.0f, 0.0f);
    glVertex2f(56.0f, 0.0f);
    glVertex2f(56.0f, 16.0f);
    glVertex2f(40.0f, 16.0f);
    glEnd();
    TexGenOff();
    glDisable(T_CUBE_MAP);
    /* and the 2D texture again with the cube map off */
    glBegin(GL_QUADS);
    glTexCoord2f(0.5f, 0.5f); glVertex2f(60.0f, 0.0f);
    glVertex2f(76.0f, 0.0f);
    glVertex2f(76.0f, 16.0f);
    glVertex2f(60.0f, 16.0f);
    glEnd();
    WantInt("unit 1 draws: no error", (LONG) glGetError(), GL_NO_ERROR);
    Show();
    Want("unit 0 halves x unit 1 cube (-Y): left black", 8, 8, 0.0f, 0.0f, 0.0f);
    Want("  right: -Y's magenta", 24, 8, 1.0f, 0.0f, 1.0f);
    Want("unit 0 GL_OBJECT_LINEAR s beside unit 1's map: left black", 8, 28, 0.0f, 0.0f, 0.0f);
    Want("  right: +Z's blue", 24, 28, 0.0f, 0.0f, 1.0f);
    Want("2D and cube map on one unit: the cube map's -X", 48, 8, 0.0f, 1.0f, 1.0f);
    Want("  the cube map off: the 2D texture", 68, 8, 0.8f, 0.6f, 0.4f);
    glDeleteTextures(1, &cube);
    glDeleteTextures(1, &halves);
    glDeleteTextures(1, &solid);
    Reset();
}

/* ---- refl: GLBench's tnl.texgen.reflection / .normalmap, unlit and lit ------------ */

static const float refl_n[6][3] =
{
    { 0.8660254f, 0.0f, 0.5f }, { -0.8660254f, 0.0f, 0.5f }, { 0.0f, 0.8660254f, 0.5f },
    { 0.0f, -0.8660254f, 0.5f }, { 0.0f, 0.0f, 1.0f }, { 0.98480775f, 0.0f, 0.17364818f }
};
static const float nmap_n[6][3] =
{
    { 1.0f, 0.2f, 0.3f }, { -1.0f, 0.2f, 0.3f }, { 0.2f, 1.0f, 0.3f },
    { 0.2f, -1.0f, 0.3f }, { 0.2f, 0.3f, 1.0f }, { 0.2f, 0.3f, -1.0f }
};

static void LightOn(float d)
{
    static const GLfloat zero[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat dir[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    GLfloat dl[4];

    dl[0] = dl[1] = dl[2] = d;
    dl[3] = 1.0f;
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, (GLfloat *) zero);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, (GLfloat *) white);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, (GLfloat *) zero);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, (GLfloat *) zero);
    glLightfv(GL_LIGHT0, GL_AMBIENT, (GLfloat *) zero);
    glLightfv(GL_LIGHT0, GL_POSITION, (GLfloat *) dir);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dl);
    glLightfv(GL_LIGHT0, GL_SPECULAR, (GLfloat *) zero);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHTING);
}

/* p 0 reflection, 1 normal map; lit 0: GLBench's (REPLACE), 1: lit by a
 * light of .5 along z (GL_MODULATE: the face colour times .5 N.L) */
static void ReflPass(GLuint cube, int p, int lit)
{
    int k, i;
    float r[3], n[3], l;
    char what[96];

    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    FarOrtho();
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, cube);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, lit ? GL_MODULATE : GL_REPLACE);
    TexGenAll(p ? T_NORMAL_MAP : T_REFLECTION_MAP);
    if (lit)
    {
        LightOn(0.5f);
        glEnable(GL_NORMALIZE);   /* nmap's normals are not unit: GL's lighting then normalises */
    }
    for (k = 0; k < 6; k++)
    {
        float x0 = (float) (4 + 20 * (k % 3)), y0 = (float) (8 + 32 * (k / 3));
        const float *nn = p ? nmap_n[k] : refl_n[k];

        NQuad(x0, y0, x0 + 16.0f, y0 + 16.0f, nn[0], nn[1], nn[2]);
    }
    WantInt(p ? "normal map draws: no error" : "reflection map draws: no error", (LONG) glGetError(), GL_NO_ERROR);
    Show();
    for (k = 0; k < 6; k++)
    {
        float x0 = (float) (4 + 20 * (k % 3)), y0 = (float) (8 + 32 * (k / 3));
        const float *nn = p ? nmap_n[k] : refl_n[k];

        for (i = 0; i < 3; i++)
            n[i] = nn[i];
        if (p == 0)
            Refl(x0 + 8.0f, y0 + 8.0f, n, r);
        else
            for (i = 0; i < 3; i++)
                r[i] = n[i];
        i = Face(r);
        Unit3(n);
        l = lit ? 0.5f * (n[2] > 0.0f ? n[2] : 0.0f) : 1.0f;
        sprintf(what, "%s %s quad %d: face %s%s", p ? "normal map" : "reflection",
                lit ? "lit" : "unlit", k, face_name[i], lit ? " x .5 N.L" : "");
        Want(what, (LONG) x0 + 8, (LONG) y0 + 8, face_col[i][0] * l, face_col[i][1] * l, face_col[i][2] * l);
    }
    TexGenOff();
    glDisable(T_CUBE_MAP);
    Reset();
}

static void ReflCases(void)
{
    GLuint cube = CubeSolid(face_col, 16);
    static const GLfloat ps[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat pt[4] = { 0.0f, 0.0f, 0.0f, 0.1f };
    static const GLfloat pr[4] = { 0.0f, 0.0f, 0.0f, 0.1f };
    static const GLfloat pr2[4] = { 0.0f, 0.0f, 0.0f, -2.0f };
    static const GLfloat pe[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat pe2[4] = { 0.0f, 0.0f, 0.0f, 0.1f };

    ReflPass(cube, 0, 0);
    ReflPass(cube, 1, 0);
    ReflPass(cube, 0, 1);
    ReflPass(cube, 1, 1);

    /* GL_R's planes: S, T, R object linear (1, .1, .1): +X; then R's plane
     * (0,0,0,-2): -Z. Eye linear (identity modelview): (.1, .1, 1): +Z */
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, cube);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    TexGenAll(GL_OBJECT_LINEAR);
    glTexGenfv(GL_S, GL_OBJECT_PLANE, (GLfloat *) ps);
    glTexGenfv(GL_T, GL_OBJECT_PLANE, (GLfloat *) pt);
    glTexGenfv(T_R, GL_OBJECT_PLANE, (GLfloat *) pr);
    WantInt("glTexGenfv(GL_R, GL_OBJECT_PLANE): no error", (LONG) glGetError(), GL_NO_ERROR);
    NQuad(0.0f, 0.0f, 16.0f, 16.0f, 0.0f, 0.0f, 1.0f);
    glTexGenfv(T_R, GL_OBJECT_PLANE, (GLfloat *) pr2);
    NQuad(20.0f, 0.0f, 36.0f, 16.0f, 0.0f, 0.0f, 1.0f);
    TexGenAll(GL_EYE_LINEAR);
    glTexGenfv(GL_S, GL_EYE_PLANE, (GLfloat *) pe2);
    glTexGenfv(GL_T, GL_EYE_PLANE, (GLfloat *) pe2);
    glTexGenfv(T_R, GL_EYE_PLANE, (GLfloat *) pe);
    NQuad(40.0f, 0.0f, 56.0f, 16.0f, 0.0f, 0.0f, 1.0f);
    Show();
    Want("GL_OBJECT_LINEAR on S, T, R: (1, .1, .1), +X", 8, 8, 1.0f, 0.0f, 0.0f);
    Want("  R's plane (0,0,0,-2): (1, .1, -2), -Z", 28, 8, 1.0f, 1.0f, 0.0f);
    Want("GL_EYE_LINEAR on S, T, R: (.1, .1, 1), +Z", 48, 8, 0.0f, 0.0f, 1.0f);
    TexGenOff();
    glDisable(T_CUBE_MAP);
    glDeleteTextures(1, &cube);
    Reset();
}

/* ---- array and ball: the Motherboard's chrome and ball --------------------------- */

/* Six quads as GLBench's reflection test places them, T2F_N3F_V3F, two
 * triangles each: 6 x 4 vertices, 6 x 6 indices. */
static GLfloat mesh[24 * 8];
static GLushort mesh_ix[36];

static void MakeMesh(void)
{
    int k, c, i;
    static const float cx[4] = { 0.0f, 16.0f, 16.0f, 0.0f };
    static const float cy[4] = { 0.0f, 0.0f, 16.0f, 16.0f };

    for (k = 0; k < 6; k++)
    {
        float x0 = (float) (4 + 20 * (k % 3)), y0 = (float) (8 + 32 * (k / 3));

        for (c = 0; c < 4; c++)
        {
            GLfloat *v = &mesh[(k * 4 + c) * 8];

            v[0] = cx[c] / 16.0f;
            v[1] = cy[c] / 16.0f;
            v[2] = refl_n[k][0];
            v[3] = refl_n[k][1];
            v[4] = refl_n[k][2];
            v[5] = x0 + cx[c];
            v[6] = y0 + cy[c];
            v[7] = 0.0f;
        }
        i = k * 6;
        mesh_ix[i + 0] = (GLushort) (k * 4 + 0);
        mesh_ix[i + 1] = (GLushort) (k * 4 + 1);
        mesh_ix[i + 2] = (GLushort) (k * 4 + 2);
        mesh_ix[i + 3] = (GLushort) (k * 4 + 0);
        mesh_ix[i + 4] = (GLushort) (k * 4 + 2);
        mesh_ix[i + 5] = (GLushort) (k * 4 + 3);
    }
}

static void DrawMesh(void)
{
    glClientActiveTextureARB(T_TEX0);
    glInterleavedArrays(T_T2F_N3F_V3F, 0, mesh);
    glLockArraysEXT(0, 24);
    glDrawElements(GL_TRIANGLES, 18, GL_UNSIGNED_SHORT, mesh_ix);
    glDrawElements(GL_TRIANGLES, 18, GL_UNSIGNED_SHORT, mesh_ix + 18);
    glUnlockArraysEXT();
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

/* the face colour GLBench's reflection test wants for quad k */
static int ReflFace(int k)
{
    float r[3], n[3];
    float x0 = (float) (4 + 20 * (k % 3)), y0 = (float) (8 + 32 * (k / 3));

    n[0] = refl_n[k][0]; n[1] = refl_n[k][1]; n[2] = refl_n[k][2];
    Refl(x0 + 8.0f, y0 + 8.0f, n, r);
    return Face(r);
}

static void ArrayCases(void)
{
    GLuint cube = CubeSolid(face_col, 16);
    int k, f;
    char what[96];

    MakeMesh();
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    FarOrtho();
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, cube);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    TexGenAll(T_REFLECTION_MAP);
    DrawMesh();
    WantInt("chrome mesh draws: no error", (LONG) glGetError(), GL_NO_ERROR);
    Show();
    for (k = 0; k < 6; k++)
    {
        f = ReflFace(k);
        sprintf(what, "chrome: arrays, locked, glDrawElements, quad %d: %s", k, face_name[f]);
        Want(what, 4 + 20 * (k % 3) + 8, 8 + 32 * (k / 3) + 8, face_col[f][0], face_col[f][1], face_col[f][2]);
    }
    TexGenOff();
    glDisable(T_CUBE_MAP);
    glDeleteTextures(1, &cube);
    Reset();
}

static void BallCases(void)
{
    GLuint cube, chk;
    GLfloat k4[4];
    int k, f, pass;
    char what[96];

    MakeMesh();
    for (pass = 0; pass < 2; pass++)
    {
        /* one light .8, or two (.8 and .1, the multi-light shader): N.L the
         * quad's n_z; unit 0 (1, .5, .25) x lit; unit 1 INTERPOLATE: prev
         * x .72 + the reflected face x .28 */
        float d = pass ? 0.9f : 0.8f;

        Reset();
        Begin(0.0f, 0.0f, 0.0f);
        FarOrtho();
        glActiveTextureARB(T_TEX0 + 1);
        cube = CubeSolid(face_col, 16);
        glActiveTextureARB(T_TEX0);
        chk = Solid2D(1.0f, 0.5f, 0.25f);
        LightOn(0.8f);
        if (pass)
        {
            static const GLfloat dir[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
            static const GLfloat d1[4] = { 0.1f, 0.1f, 0.1f, 1.0f };
            static const GLfloat zero[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

            glLightfv(GL_LIGHT1, GL_POSITION, (GLfloat *) dir);
            glLightfv(GL_LIGHT1, GL_DIFFUSE, (GLfloat *) d1);
            glLightfv(GL_LIGHT1, GL_SPECULAR, (GLfloat *) zero);
            glLightfv(GL_LIGHT1, GL_AMBIENT, (GLfloat *) zero);
            glEnable(GL_LIGHT1);
        }
        glActiveTextureARB(T_TEX0);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, chk);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glActiveTextureARB(T_TEX0 + 1);
        glEnable(T_CUBE_MAP);
        glBindTexture(T_CUBE_MAP, cube);
        TexGenAll(T_REFLECTION_MAP);
        k4[0] = k4[1] = k4[2] = 0.0f;
        k4[3] = 0.72f;
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, k4);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, T_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, T_COMBINE_RGB, T_INTERPOLATE);
        glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB, T_PREVIOUS);
        glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB, GL_SRC_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 1, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 1, GL_SRC_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, T_SRC0_RGB + 2, T_CONSTANT);
        glTexEnvi(GL_TEXTURE_ENV, T_OP0_RGB + 2, GL_SRC_ALPHA);
        glActiveTextureARB(T_TEX0);
        DrawMesh();
        WantInt(pass ? "ball, two lights: no error" : "ball, one light: no error", (LONG) glGetError(), GL_NO_ERROR);
        Show();
        for (k = 0; k < 6; k++)
        {
            float l = d * refl_n[k][2];

            f = ReflFace(k);
            sprintf(what, "ball %s, quad %d: prev x .72 + %s x .28", pass ? "2 lights" : "1 light", k, face_name[f]);
            Want(what, 4 + 20 * (k % 3) + 8, 8 + 32 * (k / 3) + 8,
                 l * 1.0f * 0.72f + face_col[f][0] * 0.28f,
                 l * 0.5f * 0.72f + face_col[f][1] * 0.28f,
                 l * 0.25f * 0.72f + face_col[f][2] * 0.28f);
        }
        glActiveTextureARB(T_TEX0 + 1);
        TexGenOff();
        glDisable(T_CUBE_MAP);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glActiveTextureARB(T_TEX0);
        glDisable(GL_LIGHT1);
        glDeleteTextures(1, &cube);
        glDeleteTextures(1, &chk);
        Reset();
    }
}

/* ---- matrix: the texture matrix on a cube map's s,t,r ----------------------------- */

static void MatrixCases(void)
{
    GLuint cube = CubeSolid(face_col, 16);
    static const float d[3] = { 1.0f, 0.1f, 0.1f };

    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glEnable(T_CUBE_MAP);
    glBindTexture(T_CUBE_MAP, cube);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    DirQuad(0.0f, 0.0f, 16.0f, 16.0f, d);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glRotatef(90.0f, 0.0f, 0.0f, 1.0f);    /* (s, t, r) -> (-t, s, r) */
    glMatrixMode(GL_MODELVIEW);
    DirQuad(20.0f, 0.0f, 36.0f, 16.0f, d);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glTranslatef(-2.0f, 0.0f, 0.0f);       /* s - 2 */
    glMatrixMode(GL_MODELVIEW);
    DirQuad(40.0f, 0.0f, 56.0f, 16.0f, d);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    Show();
    Want("texture matrix identity: (1, .1, .1) +X", 8, 8, 1.0f, 0.0f, 0.0f);
    Want("glRotatef(90, z): (-.1, 1, .1) +Y", 28, 8, 0.0f, 1.0f, 0.0f);
    Want("glTranslatef(-2, 0, 0): (-1, .1, .1) -X", 48, 8, 0.0f, 1.0f, 1.0f);
    glDisable(T_CUBE_MAP);
    glDeleteTextures(1, &cube);
    Reset();
}

/* ---- old: the variant path afterwards -------------------------------------------- */

static void OldCases(void)
{
    static const float strip[8][3] =
    {
        { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f },
        { 1.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }
    };
    static const float sphere_n[3][3] =
    {
        { 0.17364818f, 0.0f, 0.98480775f }, { 0.70710678f, 0.0f, 0.70710678f }, { -0.70710678f, 0.0f, 0.70710678f }
    };
    static GLubyte px[8 * 4];
    GLuint t = 0, solid;
    int k, i;
    float r[3], n[3], m, s;
    char what[96];

    /* GLBench's tnl.texgen.sphere: unit 0, GL_SPHERE_MAP on S and T, an 8 x 1
     * strip, GL_REPLACE -- the variant path's CPU texgen */
    for (k = 0; k < 8; k++)
    {
        px[k * 4] = (GLubyte) B8(strip[k][0]);
        px[k * 4 + 1] = (GLubyte) B8(strip[k][1]);
        px[k * 4 + 2] = (GLubyte) B8(strip[k][2]);
        px[k * 4 + 3] = 255;
    }
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 8, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
    FarOrtho();
    for (k = 0; k < 3; k++)
    {
        float x0 = (float) (4 + 20 * k);

        NQuad(x0, 24.0f, x0 + 16.0f, 40.0f, sphere_n[k][0], sphere_n[k][1], sphere_n[k][2]);
    }
    TexGenOff();
    /* a plain 2D draw after it */
    Ortho();
    solid = Solid2D(0.8f, 0.6f, 0.4f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(0.5f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0.5f, 0.5f); glVertex2f(70.0f, 24.0f);
    glVertex2f(86.0f, 24.0f);
    glVertex2f(86.0f, 40.0f);
    glVertex2f(70.0f, 40.0f);
    glEnd();
    Show();
    for (k = 0; k < 3; k++)
    {
        float x0 = (float) (4 + 20 * k);

        n[0] = sphere_n[k][0]; n[1] = sphere_n[k][1]; n[2] = sphere_n[k][2];
        Refl(x0 + 8.0f, 32.0f, n, r);
        m = 2.0f * (float) sqrt((double) (r[0] * r[0] + r[1] * r[1] + (r[2] + 1.0f) * (r[2] + 1.0f)));
        s = r[0] / m + 0.5f;
        i = (int) (s * 8.0f);
        if (i < 0) i = 0;
        if (i > 7) i = 7;
        sprintf(what, "tnl.texgen.sphere quad %d (the variant path): strip %d", k, i);
        Want(what, (LONG) x0 + 8, 32, strip[i][0], strip[i][1], strip[i][2]);
    }
    Want("a plain 2D GL_MODULATE draw after the cube maps", 78, 32, 0.4f, 0.6f, 0.4f);
    glDeleteTextures(1, &t);
    glDeleteTextures(1, &solid);
    Reset();
}

/* ---- glu: gluBuild2DMipmaps once a face ------------------------------------------ */

static void GluCases(void)
{
    static GLubyte px[64 * 64 * 3];
    GLuint t = 0;
    int f, x, y;
    float d[4][3], c[3];
    char what[96];

    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glGenTextures(1, &t);
    glBindTexture(T_CUBE_MAP, t);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    for (f = 0; f < 6; f++)
    {
        for (y = 0; y < 64; y++)
            for (x = 0; x < 64; x++)
            {
                int on = ((x ^ y) & 1);
                GLubyte *p = &px[(y * 64 + x) * 3];

                p[0] = (GLubyte) (on ? B8(face_col[f][0]) : 0);
                p[1] = (GLubyte) (on ? B8(face_col[f][1]) : 0);
                p[2] = (GLubyte) (on ? B8(face_col[f][2]) : 0);
            }
        sprintf(what, "gluBuild2DMipmaps(%s, 64 x 64 GL_RGB): 0", face_name[f]);
        WantInt(what, (LONG) gluBuild2DMipmaps((GLenum) (T_CUBE_POS_X + f), GL_RGB, 64, 64, GL_RGB, GL_UNSIGNED_BYTE, px), 0);
    }
    WantInt("  no GL error", (LONG) glGetError(), GL_NO_ERROR);
    glEnable(T_CUBE_MAP);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    for (f = 0; f < 6; f++)
    {
        float x0 = (float) (f * 21);

        /* level 0: one texel each, (11, 20) coloured and (10, 20) black */
        DirFor(f, 11.5f / 64.0f, 20.5f / 64.0f, c);
        DirQuad(x0, 4.0f, x0 + 8.0f, 12.0f, c);
        DirFor(f, 10.5f / 64.0f, 20.5f / 64.0f, c);
        DirQuad(x0 + 10.0f, 4.0f, x0 + 18.0f, 12.0f, c);
        /* minified 4.6x: level 2, the checker's average */
        DirFor(f, 0.0f, 0.0f, d[0]); DirFor(f, 1.0f, 0.0f, d[1]);
        DirFor(f, 1.0f, 1.0f, d[2]); DirFor(f, 0.0f, 1.0f, d[3]);
        glBegin(GL_QUADS);
        glTexCoord4f(d[0][0], d[0][1], d[0][2], 1.0f); glVertex2f(x0, 20.0f);
        glTexCoord4f(d[1][0], d[1][1], d[1][2], 1.0f); glVertex2f(x0 + 14.0f, 20.0f);
        glTexCoord4f(d[2][0], d[2][1], d[2][2], 1.0f); glVertex2f(x0 + 14.0f, 34.0f);
        glTexCoord4f(d[3][0], d[3][1], d[3][2], 1.0f); glVertex2f(x0, 34.0f);
        glEnd();
    }
    Show();
    for (f = 0; f < 6; f++)
    {
        sprintf(what, "gluBuild2DMipmaps %s level 0: texel (11,20) coloured", face_name[f]);
        Want(what, f * 21 + 4, 8, face_col[f][0], face_col[f][1], face_col[f][2]);
        sprintf(what, "  texel (10,20) black");
        Want(what, f * 21 + 14, 8, 0.0f, 0.0f, 0.0f);
        sprintf(what, "  minified: level 2, half the colour");
        Want(what, f * 21 + 7, 27, face_col[f][0] * 0.5f, face_col[f][1] * 0.5f, face_col[f][2] * 0.5f);
    }
    glDisable(T_CUBE_MAP);
    glDeleteTextures(1, &t);
    Reset();
}

/* ---- incomp: an incomplete cube map over an enabled 2D texture -------------------- */

static void IncompCases(void)
{
    static GLubyte blue[8 * 8 * 3];
    GLuint t5 = 0, solid, solid1;
    float d[3];
    int k;

    /* the cube map's faces (.5, .5, 1) */
    for (k = 0; k < 8 * 8; k++)
    {
        blue[k * 3] = 128;
        blue[k * 3 + 1] = 128;
        blue[k * 3 + 2] = 255;
    }
    Reset();
    Begin(0.0f, 0.0f, 0.0f);
    glActiveTextureARB(T_TEX0 + 1);
    solid1 = Solid2D(0.5f, 1.0f, 1.0f);
    glActiveTextureARB(T_TEX0);
    solid = Solid2D(0.8f, 0.6f, 0.4f);
    glGenTextures(1, &t5);
    glBindTexture(T_CUBE_MAP, t5);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    for (k = 0; k < 5; k++)
        glTexImage2D((GLenum) (T_CUBE_POS_X + k), 0, GL_RGB, 8, 8, 0, GL_RGB, GL_UNSIGNED_BYTE, blue);
    /* unit 0: the 2D texture enabled and bound, the five-face cube map too */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, solid);
    glEnable(T_CUBE_MAP);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(0.2f, 0.4f, 0.6f, 1.0f);
    DirFor(4, 0.5f, 0.5f, d);
    DirQuad(2.0f, 2.0f, 14.0f, 14.0f, d);
    /* and unit 1 a 2D texture of its own, GL_MODULATE */
    glActiveTextureARB(T_TEX0 + 1);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, solid1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glActiveTextureARB(T_TEX0);
    glBegin(GL_QUADS);
    glTexCoord4f(d[0], d[1], d[2], 1.0f);
    glMultiTexCoord2fARB(T_TEX0 + 1, 0.5f, 0.5f);
    glVertex2f(18.0f, 2.0f);
    glVertex2f(30.0f, 2.0f);
    glVertex2f(30.0f, 14.0f);
    glVertex2f(18.0f, 14.0f);
    glEnd();
    glActiveTextureARB(T_TEX0 + 1);
    glDisable(GL_TEXTURE_2D);
    glActiveTextureARB(T_TEX0);
    /* the sixth face: complete, the cube map -- still not the 2D */
    glTexImage2D((GLenum) (T_CUBE_POS_X + 5), 0, GL_RGB, 8, 8, 0, GL_RGB, GL_UNSIGNED_BYTE, blue);
    DirQuad(34.0f, 2.0f, 46.0f, 14.0f, d);
    glDisable(T_CUBE_MAP);
    /* the cube map off: the 2D texture */
    DirQuad(50.0f, 2.0f, 62.0f, 14.0f, d);
    WantInt("incomplete cube map draws: no error", (LONG) glGetError(), GL_NO_ERROR);
    Show();
    Want("cube map incomplete over a 2D texture: unit off, the primary", 8, 8, 0.2f, 0.4f, 0.6f);
    Want("  with unit 1's 2D texture: primary x unit 1", 24, 8, 0.1f, 0.4f, 0.6f);
    Want("  the sixth face given: the cube map x primary", 40, 8, 0.1f, 0.2f, 0.6f);
    Want("  the cube map off: the 2D texture x primary", 56, 8, 0.16f, 0.24f, 0.24f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDeleteTextures(1, &t5);
    glDeleteTextures(1, &solid);
    glDeleteTextures(1, &solid1);
    Reset();
}

/* ---- param: the cube map's parameters read back (31.x header only) --------------- */

#ifdef glGetTexParameteriv
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#define T_WRAP_R              0x8072
#define T_BORDER_COLOR        0x1004
#define T_MAX_ANISO           0x84FE
static void ParamCases(void)
{
    GLuint c = 0, t2 = 0;
    GLint v[4];
    GLfloat fv[4];
    static const GLfloat bc[4] = { 0.25f, 0.5f, 0.75f, 1.0f };

    Reset();
    glGenTextures(1, &c);
    glBindTexture(T_CUBE_MAP, c);
    v[0] = -1;
    glGetTexParameteriv(T_CUBE_MAP, T_WRAP_R, v);
    WantInt("cube map GL_TEXTURE_WRAP_R default: GL_REPEAT", (LONG) v[0], GL_REPEAT);
    glTexParameteri(T_CUBE_MAP, T_WRAP_R, GL_CLAMP_TO_EDGE);
    glGetTexParameteriv(T_CUBE_MAP, T_WRAP_R, v);
    WantInt("  set GL_CLAMP_TO_EDGE, read back", (LONG) v[0], GL_CLAMP_TO_EDGE);
    glTexParameteri(T_CUBE_MAP, T_WRAP_R, GL_CLAMP);
    glGetTexParameteriv(T_CUBE_MAP, T_WRAP_R, v);
    WantInt("  set GL_CLAMP, read back", (LONG) v[0], GL_CLAMP);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glGetTexParameteriv(T_CUBE_MAP, GL_TEXTURE_WRAP_S, v);
    WantInt("cube map GL_TEXTURE_WRAP_S GL_CLAMP_TO_EDGE", (LONG) v[0], GL_CLAMP_TO_EDGE);
    glTexParameteri(T_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glGetTexParameteriv(T_CUBE_MAP, GL_TEXTURE_MIN_FILTER, v);
    WantInt("cube map GL_TEXTURE_MIN_FILTER GL_LINEAR", (LONG) v[0], GL_LINEAR);
    glTexParameterfv(T_CUBE_MAP, T_BORDER_COLOR, (GLfloat *) bc);
    glGetTexParameterfv(T_CUBE_MAP, T_BORDER_COLOR, fv);
    WantInt("cube map border colour g x 1000", (LONG) (fv[1] * 1000.0f + 0.5f), 502);
    glTexParameteri(T_CUBE_MAP, T_MAX_ANISO, 8);
    glGetTexParameteriv(T_CUBE_MAP, T_MAX_ANISO, v);
    WantInt("cube map GL_TEXTURE_MAX_ANISOTROPY_EXT 8", (LONG) v[0], 8);
    WantInt("  no error", (LONG) glGetError(), GL_NO_ERROR);
    glGenTextures(1, &t2);
    glBindTexture(GL_TEXTURE_2D, t2);
    glGetTexParameteriv(GL_TEXTURE_2D, T_WRAP_R, v);
    WantInt("a 2D texture's GL_TEXTURE_WRAP_R: GL_REPEAT", (LONG) v[0], GL_REPEAT);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, v);
    WantInt("  its min filter untouched by the cube map's (GL_NEAREST)", (LONG) v[0], GL_NEAREST);
    WantInt("  no error", (LONG) glGetError(), GL_NO_ERROR);
    glDeleteTextures(1, &c);
    glDeleteTextures(1, &t2);
    Reset();
}
#endif

static void Run(void)
{
    if (Selected("ext"))
        ExtCases();
    if (Selected("cube"))
        CubeCases();
    if (Selected("faces"))
        FacesCases();
    if (Selected("mip"))
        MipCases();
    if (Selected("sub"))
        SubCases();
    if (Selected("unit1"))
        Unit1Cases();
    if (Selected("refl"))
        ReflCases();
    if (Selected("array"))
        ArrayCases();
    if (Selected("ball"))
        BallCases();
    if (Selected("matrix"))
        MatrixCases();
    if (Selected("old"))
        OldCases();
    if (Selected("glu"))
        GluCases();
    if (Selected("incomp"))
        IncompCases();
#ifdef glGetTexParameteriv
    if (Selected("param"))
        ParamCases();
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
                            P96SA_Depth, 32, P96SA_Title, (ULONG) "CubeTest", TAG_DONE)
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
        Printf("CubeTest: no context\n");
        goto out;
    }
    ctx = TRUE;
    Printf("CubeTest: GL_RENDERER %s\n", (LONG) glGetString(GL_RENDERER));
    Ortho();
    Run();
    mglDeleteContext();
    ctx = FALSE;
    Printf("CubeTest: %ld passed, %ld failed\n", passed, failed);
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
