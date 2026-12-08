/*
 * P3DTest -- one case per PiStorm3D defect (memory pistorm3d-defects, the
 * analysis in docs/analysis-v30-2026-11-15.md). Each case PRINTS numbers or
 * pixels that tell the fixed library from the unfixed one.
 *
 *   P3DTest [CASE=name ...] [ROUNDS=n] [VERBOSE]      (no CASE: the safe set)
 *
 * Cases (S = safe on the unfixed V30 library, R = run only on a fixed one):
 *   null      S  glTexImage2D(NULL) 64x64 RGB and RGBA -> black, not RAM at $0
 *   nullbig   R  the same at 2048x2048 (16.5 s RGB, a FREEZE with RGBA on b519)
 *   texleak   S  20 x (gen, 256x256 upload, draw, delete): AvailMem flat
 *   enable    S  glEnable/glDisable GL_NORMALIZE, GL_LINE_SMOOTH: no error
 *   quadline  S  GL_LINE quads through glDrawElements/glDrawArrays: no diagonal
 *   normarray S  lit glDrawArrays with a normal array: per-vertex normals
 *   twoside   S  GL_LIGHT_MODEL_TWO_SIDE: a back face takes the back material
 *   twoside2  S  the same with a black GL_LIGHT1 on: the CPU lighting path (parity P6)
 *   litcpu    S  a lit perspective grid, shader vs CPU lighting: the same picture
 *   litcpu3   S  the same, directional light, two-sided, back faces (the CPU fast path)
 *   litcpu4   S  litcpu3 with GL_COLOR_MATERIAL (ambient and diffuse from the colour)
 *   litcpu2   S  litcpu with a dim second light: the CPU path is the one drawing
 *   vbuf      S  one glBegin block of 3000 vertices at the default buffer size
 *   add       S  GL_ADD on unit 1, and on unit 0 with alpha test; the extension
 *   cache     S  CPU fill, then GL frame: the CPU reads the GL pixels back
 *   cachefast S* the same on a fast-RAM canvas (a context of its own; not in "safe":
 *                one more context costs 3 signals on the unfixed library)
 *   bmfmt     S  bitmap contexts on R8G8B8A8/A8R8G8B8/A8B8G8R8/B8G8R8A8/R5G6B5PC:
 *                right colour or refused
 *   ctxleak   R  ROUNDS x bitmap context made and deleted: memory, signals, tasks
 *   multi     R  a second context while one exists: refused cleanly (or works)
 *   dlist     R  display lists: what a block takes from and leaves in the current
 *                state, nesting, made again, deleted, memory (the shell's lists)
 *   dlistspeed R a 64,516-vertex block from a list vs from its calls
 *   flat      R  GL_FLAT: each triangle in its provoking vertex's colour (strip,
 *                fan, triangles, polygon); quads leave the current colour
 *   dlsem     R  what a list keeps: a quadric's settings, gluPerspective/gluLookAt,
 *                glArrayElement's values, a name made again; 64-deep nesting's
 *                stack (run with Stack 40000)
 *   dlelems   R  a list of glArrayElement with a normal array, lit, called 50 times
 *                (the core's own lists: the replay wrote normals past its batch)
 *   panfix    R  the panning flip (ENV:MGLPanFlip=1): mglLockBack drawing kept,
 *                no-clear frames, a frame read back, the mouse's y (own context)
 *   modes     R  every listed screen mode named; a refused mglCreateContextFromID
 *                gives back 0 x 0 (own contexts)
 *   bm16a     R  an R5G6B5PC target reads destination alpha as 1: glReadPixels in
 *                the frame, GL_DST_ALPHA / GL_ONE_MINUS_DST_ALPHA (own context)
 *   litshear  R  a unit-row, non-orthogonal modelview without GL_NORMALIZE: GL's
 *                unnormalised normal, not the shader's normalised one
 *   litinf    R  CPU lighting, n.h 4 at shininess 128: no NaN black channel
 *   litmulti  R  2, 5 and 8 directional lights, untextured and textured, then the
 *                specular of four (one behind): every light adds, as GL sums them
 *   litatt    R  a point light with k0 k1 k2 and an ambient term: GL's attenuation
 *   litpad    R  lights 1, 4 and 6 (a gap between, the 4-light tier padded)
 *   litspot   R  one spot light: inside and outside the cone, exponents 0 to 128,
 *                half a degree either side of the edge, cutoff 90, textured,
 *                directional spots; GL_INVALID_VALUE for an exponent or cutoff
 *                out of range
 *   litspot2  R  a spot with a point and a directional light (4- and 8-light
 *                spot tiers); lights that are not spots light to the bit as in
 *                the plain multi-light shader
 *   flatarr   R  GL_FLAT in the vertex arrays' strips, fans, polygons, quad strips
 *                and locked triangles: the provoking vertex's colour
 *   cullshell R  an ink outline: a black shell culled GL_FRONT, then the model culled
 *                GL_BACK with a colour array (immediate, arrays, GL_FLAT, lit, lists)
 *   fogcol    R  a byte colour array under GL_SMOOTH and linear fog at three distances:
 *                the channels in order, GL's fog factor
 *   flatcolour R GL_FLAT draws in the current colour: white before any glColor, the
 *                current colour after a scissored glClear (first on the fresh context)
 *   subglu    R  a drawing subtask's gluDisk while the main task compiles a list
 *   mtex      R  unlit multitexture: the vertex colour modulates, GL_GREATER alpha test
 *   orthofog  R  GL_FOG under glOrtho: the eye z, not the constant w (linear and GL_EXP)
 *   mtexlit   R  a lit multitextured draw under GL_GREATER writes depth
 *   flatlit2  R  GL_FLAT under two lights (the CPU lighting): a triangle in its provoking
 *                vertex's lit colour all over, not Gouraud
 *   specgate  R  one directional light, specular only: just behind the surface (N.L < 0)
 *                no highlight (GL 1.1 2.13.1), in front a highlight
 *   flattwo   R  GL_FLAT, two-sided, two lights: a back face takes the back material
 *   flatduo   R  with "holder" in a second P3DTest: a flat draw, the other program's
 *                draws, then a smooth one in the same frame: still smooth
 *   longcall  R  with "lateopen" in a second P3DTest: a two-second list in direct
 *   lateopen  R  mode; the other program's first create waits for it to end
 *   longgeo   R  longcall with a list of drawing blocks (lists that record only
 *               glBegin/glEnd blocks replay glRotatef in no time)
 *
 * A bitmap context on a 128 x 128 bitmap, friend of an 800 x 600 32-bit
 * screen (GLCompat's set-up); pixels read with p96ReadPixel. Each check
 * prints PASS or FAIL; rc 0 when all passed, 5 otherwise, 20 without a
 * context.
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <dos/dostags.h>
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
#include <exec/io.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <dos/var.h>
#include <mgl/modes.h>

#ifndef GL_ADD
#define GL_ADD 0x0104
#endif

#define TEMPLATE "CASE/M,ROUNDS/K/N,VERBOSE/S"
#define S 128

const char ver[] = "$VER: P3DTest 1.0 (18.11.2026)";
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *P96Base;

static struct Screen *scr;
static struct Window *win;
static struct BitMap *bm;
static struct RastPort rp;
static LONG passed, failed;
static LONG tol = 6;
static LONG rounds = 8;
static BOOL verbose;
static STRPTR *wanted;

/* --- helpers ---------------------------------------------------------------------- */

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

static ULONG Ticks(void)
{
    struct DateStamp ds;

    DateStamp(&ds);
    return (ULONG) ds.ds_Days * 4320000UL + (ULONG) ds.ds_Minute * 3000UL + (ULONG) ds.ds_Tick;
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

static void WantBelow(const char *what, LONG got, LONG limit)
{
    BOOL ok;

    ok = (BOOL) (got < limit);
    Count(ok);
    Printf("%s %-52s got %ld, want < %ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what, got, limit);
}

static void Note(const char *what, LONG v)
{
    Printf("NOTE %-52s %ld\n", (LONG) what, v);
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

/* eye space = window space: x right, y down (so object order TL,TR,BR,BL
 * is CLOCKWISE in GL's window coordinates: a back face) */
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

static void TexQuad(void)
{
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(0.0f, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f((GLfloat) S, 0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f((GLfloat) S, (GLfloat) S, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(0.0f, (GLfloat) S, 0.0f);
    glEnd();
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

/* --- null ------------------------------------------------------------------------- */

static void NullOne(GLenum fmt, const char *name)
{
    GLuint t;
    ULONG t0, dt;
    LONG x, y, bad;
    char what[64];
    GLenum err;

    Reset();
    ClearErrors();
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    t0 = Ticks();
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint) fmt, 64, 64, 0, fmt, GL_UNSIGNED_BYTE, NULL);
    dt = Ticks() - t0;
    err = glGetError();
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    Begin();
    TexQuad();
    Show();
    bad = 0;
    for (y = 4; y < S; y += 8)
        for (x = 4; x < S; x += 8)
            if (!PixelIs(&rp, x, y, 0.0f, 0.0f, 0.0f, NULL))
                bad++;
    strcpy(what, "null: 64x64 ");
    strcat(what, name);
    strcat(what, " NULL, pixels not black (of 256)");
    WantInt(what, bad, 0);
    strcpy(what, "null: ");
    strcat(what, name);
    strcat(what, " NULL, GL error");
    WantInt(what, (LONG) err, GL_NO_ERROR);
    Note("null: upload ticks (1/50 s)", (LONG) dt);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    if (fmt == GL_RGB)
    {
        /* GL samples alpha 1 from an RGB texture: under GL_MODULATE with a
         * white colour and the alpha test GREATER 0.5, its black texels
         * cover a white background; alpha 0 would discard them. */
        glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        TexQuad();
        Show();
        glDisable(GL_ALPHA_TEST);
        Want("null: RGB NULL samples alpha 1 (black over white)", 64, 64, 0.0f, 0.0f, 0.0f);
    }
    glDeleteTextures(1, &t);
}

/* R: the sizes that took 16.5 s (RGB) and froze the machine (RGBA) on b519 */
static void NullBigCase(void)
{
    static const GLenum fmts[2] = { GL_RGB, GL_RGBA };
    GLuint t;
    ULONG t0, dt;
    GLenum err;
    int i;

    Reset();
    for (i = 0; i < 2; i++)
    {
        ClearErrors();
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        Nearest();
        t0 = Ticks();
        glTexImage2D(GL_TEXTURE_2D, 0, (GLint) fmts[i], 2048, 2048, 0, fmts[i], GL_UNSIGNED_BYTE, NULL);
        dt = Ticks() - t0;
        err = glGetError();
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
        Begin();
        TexQuad();
        Show();
        WantBelow(i ? "nullbig: 2048x2048 RGBA NULL, ticks (1/50 s)" : "nullbig: 2048x2048 RGB NULL, ticks (1/50 s)",
                  (LONG) dt, 25);
        WantInt("nullbig: GL error", (LONG) err, GL_NO_ERROR);
        Want("nullbig: texture black", 64, 64, 0.0f, 0.0f, 0.0f);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDeleteTextures(1, &t);
    }
    glDisable(GL_TEXTURE_2D);
}

static void NullCase(void)
{
    NullOne(GL_RGB, "RGB");
    NullOne(GL_RGBA, "RGBA");
}

/* --- texleak ---------------------------------------------------------------------- */

static void TexRound(GLubyte *buf)
{
    GLuint t;

    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TexQuad();
    Show();
    glDeleteTextures(1, &t);
    Begin();
    Show();
}

static void TexLeakCase(void)
{
    GLubyte *buf;
    LONG a0, a1, i;

    Reset();
    buf = (GLubyte *) AllocVec(256 * 256 * 4, MEMF_ANY | MEMF_CLEAR);
    if (buf == NULL)
        return;
    for (i = 0; i < 256 * 256 * 4; i++)
        buf[i] = (GLubyte) i;
    TexRound(buf);
    TexRound(buf);
    glFinish();
    a0 = (LONG) AvailMem(MEMF_ANY);
    for (i = 0; i < 20; i++)
        TexRound(buf);
    Begin();
    Show();
    glFinish();
    a1 = (LONG) AvailMem(MEMF_ANY);
    Note("texleak: free before 20 rounds", a0);
    Note("texleak: free after", a1);
    WantBelow("texleak: bytes lost over 20 x 256 KB textures", a0 - a1, 65536);
    FreeVec(buf);
    glDisable(GL_TEXTURE_2D);
}

/* --- enable ----------------------------------------------------------------------- */

static void EnableOne(GLenum cap, const char *name)
{
    char what[64];

    ClearErrors();
    glEnable(cap);
    strcpy(what, "enable: glEnable(");
    strcat(what, name);
    strcat(what, ") error");
    WantInt(what, (LONG) glGetError(), GL_NO_ERROR);
    strcpy(what, "enable: glIsEnabled(");
    strcat(what, name);
    strcat(what, ")");
    WantInt(what, (LONG) glIsEnabled(cap), GL_TRUE);
    glDisable(cap);
    strcpy(what, "enable: glDisable(");
    strcat(what, name);
    strcat(what, ") error");
    WantInt(what, (LONG) glGetError(), GL_NO_ERROR);
}

static void EnableCase(void)
{
    EnableOne(GL_NORMALIZE, "GL_NORMALIZE");
    EnableOne(GL_LINE_SMOOTH, "GL_LINE_SMOOTH");
}

/* --- quadline --------------------------------------------------------------------- */

static GLfloat qv[8 * 3];
static GLushort qi[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };

static void QuadAt(GLfloat *v, GLfloat x, GLfloat y, GLfloat d)
{
    /* counter-clockwise in window space (a front face) */
    v[0] = x;     v[1] = y;     v[2] = 0.0f;
    v[3] = x;     v[4] = y + d; v[5] = 0.0f;
    v[6] = x + d; v[7] = y + d; v[8] = 0.0f;
    v[9] = x + d; v[10] = y;    v[11] = 0.0f;
}

static void QuadLineCase(void)
{
    Reset();
    QuadAt(qv, 8.5f, 8.5f, 48.0f);
    QuadAt(qv + 12, 72.5f, 72.5f, 48.0f);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, qv);
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
    Begin();
    glDrawElements(GL_QUADS, 4, GL_UNSIGNED_SHORT, qi);
    glDrawArrays(GL_QUADS, 4, 4);
    Show();
    Want("quadline: glDrawElements quad, centre (no diagonal)", 32, 32, 0.0f, 0.0f, 0.0f);
    Want("quadline: glDrawElements quad, left edge", 8, 32, 0.0f, 0.0f, 1.0f);
    Want("quadline: glDrawArrays quad, centre (no diagonal)", 96, 96, 0.0f, 0.0f, 0.0f);
    Want("quadline: glDrawArrays quad, top edge", 96, 72, 0.0f, 0.0f, 1.0f);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisableClientState(GL_VERTEX_ARRAY);
}

/* --- lighting set-up -------------------------------------------------------------- */

static void LightFromViewer(void)
{
    static GLfloat pos[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, white);
    glLightfv(GL_LIGHT0, GL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_SPECULAR, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, white);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
}

/* GL_LIGHT1 on, black (GL's own defaults for lights 1-7, set anyway): GL's sum is
 * unchanged, but a second light sends the draw to the CPU lighting path. */
static BOOL s_cpulit = FALSE;
static BOOL s_dimlight = FALSE;
static int s_litmode = 0;   /* 1: directional, no colour material, two-sided, back faces; 2: as 1 with colour material */

static void DarkLight1(void)
{
    static GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    glLightfv(GL_LIGHT1, GL_AMBIENT, black);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, black);
    glLightfv(GL_LIGHT1, GL_SPECULAR, black);
    glEnable(GL_LIGHT1);
}

/* --- normarray -------------------------------------------------------------------- */

static GLfloat nav[12 * 3];
static GLfloat nan[12 * 3];

static void TwoTris(GLfloat *v, GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1)
{
    /* two counter-clockwise triangles (window space) covering the rectangle */
    GLfloat p[6][2];
    int i;

    p[0][0] = x0; p[0][1] = y0;
    p[1][0] = x0; p[1][1] = y1;
    p[2][0] = x1; p[2][1] = y1;
    p[3][0] = x0; p[3][1] = y0;
    p[4][0] = x1; p[4][1] = y1;
    p[5][0] = x1; p[5][1] = y0;
    for (i = 0; i < 6; i++)
    {
        v[i * 3 + 0] = p[i][0];
        v[i * 3 + 1] = p[i][1];
        v[i * 3 + 2] = 0.0f;
    }
}

static void NormArrayCase(void)
{
    int i;

    Reset();
    LightFromViewer();
    TwoTris(nav, 0.0f, 0.0f, 64.0f, 128.0f);
    TwoTris(nav + 18, 64.0f, 0.0f, 128.0f, 128.0f);
    for (i = 0; i < 6; i++)
    {
        nan[i * 3 + 0] = 0.0f; nan[i * 3 + 1] = 0.0f; nan[i * 3 + 2] = 1.0f;          /* facing the light */
        nan[18 + i * 3 + 0] = 1.0f; nan[18 + i * 3 + 1] = 0.0f; nan[18 + i * 3 + 2] = 0.0f; /* at 90 degrees */
    }
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, nav);
    glNormalPointer(GL_FLOAT, 0, nan);
    Begin();
    glDrawArrays(GL_TRIANGLES, 0, 12);
    Show();
    Want("normarray: glDrawArrays, normal to the light", 32, 64, 1.0f, 1.0f, 1.0f);
    Want("normarray: glDrawArrays, normal across the light", 96, 64, 0.0f, 0.0f, 0.0f);
    Begin();
    {
        static GLushort all[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
        glDrawElements(GL_TRIANGLES, 12, GL_UNSIGNED_SHORT, all);   /* both halves in ONE draw */
    }
    Show();
    Want("normarray: glDrawElements, normal to the light", 32, 64, 1.0f, 1.0f, 1.0f);
    Want("normarray: glDrawElements, normal across the light", 96, 64, 0.0f, 0.0f, 0.0f);
    Begin();
    {
        static GLushort all2[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
        glLockArrays(0, 12);
        glDrawElements(GL_TRIANGLES, 12, GL_UNSIGNED_SHORT, all2);
        glUnlockArrays();
    }
    Show();
    Want("normarray: locked glDrawElements, normal to the light", 32, 64, 1.0f, 1.0f, 1.0f);
    Want("normarray: locked glDrawElements, across the light", 96, 64, 0.0f, 0.0f, 0.0f);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);
}

/* dlelems (R): a list block of glArrayElement calls with GL_NORMAL_ARRAY on, lit,
 * called 50 times. With the core's own lists (#25/#26, a static program) the
 * replay gathered one normal per vertex into the batch's own normals, which hold
 * the block's immediate ones only: a heap overrun on every call (core-27). The
 * pixels are the same either way -- the check is that it draws right, and lives. */
static void DlElemsCase(void)
{
    GLuint l;
    GLenum err;
    int i;

    Reset();
    ClearErrors();
    LightFromViewer();
    TwoTris(nav, 0.0f, 0.0f, 64.0f, 128.0f);
    TwoTris(nav + 18, 64.0f, 0.0f, 128.0f, 128.0f);
    for (i = 0; i < 6; i++)
    {
        nan[i * 3 + 0] = 0.0f; nan[i * 3 + 1] = 0.0f; nan[i * 3 + 2] = 1.0f;
        nan[18 + i * 3 + 0] = 1.0f; nan[18 + i * 3 + 1] = 0.0f; nan[18 + i * 3 + 2] = 0.0f;
    }
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, nav);
    glNormalPointer(GL_FLOAT, 0, nan);
    l = glGenLists(1);
    glNewList(l, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    for (i = 0; i < 12; i++)
        glArrayElement(i);
    glEnd();
    glEndList();
    for (i = 0; i < 50; i++)
    {
        Begin();
        glCallList(l);
        Show();
    }
    Want("dlelems: list of glArrayElement, normal to the light", 32, 64, 1.0f, 1.0f, 1.0f);
    Want("dlelems: ... normal across the light", 96, 64, 0.0f, 0.0f, 0.0f);
    glDeleteLists(l, 1);
    err = glGetError();
    WantInt("dlelems: GL error after 50 calls", (LONG) err, GL_NO_ERROR);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);
}

/* --- twoside ---------------------------------------------------------------------- */

static void TwoSideCase(void)
{
    static GLfloat red[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
    static GLfloat green[4] = { 0.0f, 1.0f, 0.0f, 1.0f };

    Reset();
    LightFromViewer();
    if (s_cpulit)
        DarkLight1();
    glLightModelf(GL_LIGHT_MODEL_TWO_SIDE, 1.0f);
    glMaterialfv(GL_FRONT, GL_DIFFUSE, red);
    glMaterialfv(GL_BACK, GL_DIFFUSE, green);
    Begin();
    /* left: a FRONT face (counter-clockwise in window space), normal to the light */
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glVertex3f(64.0f, 128.0f, 0.0f);
    glVertex3f(64.0f, 0.0f, 0.0f);
    glEnd();
    /* right: a BACK face (clockwise); its normal points AWAY from the light, so
     * the flipped normal GL uses for the back faces it */
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.0f, -1.0f);
    glVertex3f(64.0f, 0.0f, 0.0f);
    glVertex3f(128.0f, 0.0f, 0.0f);
    glVertex3f(128.0f, 128.0f, 0.0f);
    glVertex3f(64.0f, 128.0f, 0.0f);
    glEnd();
    Show();
    Want("twoside: front face, front material", 32, 64, 1.0f, 0.0f, 0.0f);
    Want("twoside: back face, back material, flipped normal", 96, 64, 0.0f, 1.0f, 0.0f);

    /* the same two faces from a vertex array, one glDrawElements */
    {
        static GLfloat tv[8 * 3] = {
            0.0f, 0.0f, 0.0f,   0.0f, 128.0f, 0.0f,   64.0f, 128.0f, 0.0f,   64.0f, 0.0f, 0.0f,
            64.0f, 0.0f, 0.0f,  128.0f, 0.0f, 0.0f,   128.0f, 128.0f, 0.0f,  64.0f, 128.0f, 0.0f };
        static GLfloat tn[8 * 3] = {
            0, 0, 1,  0, 0, 1,  0, 0, 1,  0, 0, 1,
            0, 0, -1, 0, 0, -1, 0, 0, -1, 0, 0, -1 };
        static GLushort ti[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };

        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, tv);
        glNormalPointer(GL_FLOAT, 0, tn);
        Begin();
        glDrawElements(GL_QUADS, 8, GL_UNSIGNED_SHORT, ti);
        Show();
        Want("twoside: glDrawElements front face", 32, 64, 1.0f, 0.0f, 0.0f);
        Want("twoside: glDrawElements back face", 96, 64, 0.0f, 1.0f, 0.0f);

        /* culling decides: GL_FRONT leaves the back face only, GL_BACK the front */
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
        Begin();
        glDrawElements(GL_QUADS, 8, GL_UNSIGNED_SHORT, ti);
        Show();
        Want("twoside: cull GL_FRONT, front face gone", 32, 64, 0.0f, 0.0f, 0.0f);
        Want("twoside: cull GL_FRONT, back face drawn", 96, 64, 0.0f, 1.0f, 0.0f);
        glCullFace(GL_BACK);
        Begin();
        glDrawElements(GL_QUADS, 8, GL_UNSIGNED_SHORT, ti);
        Show();
        Want("twoside: cull GL_BACK, front face drawn", 32, 64, 1.0f, 0.0f, 0.0f);
        Want("twoside: cull GL_BACK, back face gone", 96, 64, 0.0f, 0.0f, 0.0f);
        glDisable(GL_CULL_FACE);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
    }
    glLightModelf(GL_LIGHT_MODEL_TWO_SIDE, 0.0f);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);
    glDisable(GL_LIGHT1);
}

/* --- litcpu ----------------------------------------------------------------------- */

/* A lit perspective grid: a positional light, specular, colour material, normals
 * that vary per vertex. Drawn once by the lit shader (one light) and once with a
 * black GL_LIGHT1 enabled as well, which adds nothing to GL's sum but sends the
 * draw to the CPU lighting path. The two pictures must agree. */
#define LC_N 16
#define LC_STEP 4
static ULONG lc_a[(S / LC_STEP) * (S / LC_STEP)];

static void LitGrid(void)
{
    int i, j, k;
    GLfloat x, y;

    for (j = 0; j < LC_N; j++)
    {
        glBegin(GL_TRIANGLE_STRIP);
        for (i = 0; i <= LC_N; i++)
            for (k = 0; k < 2; k++)
            {
                x = -1.0f + 2.0f * (GLfloat) i / LC_N;
                y = -1.0f + 2.0f * (GLfloat) (j + k) / LC_N;
                glColor3f(0.5f + 0.5f * x, 0.5f + 0.5f * y, 0.6f);
                glNormal3f(0.7f * x, 0.7f * y, 1.0f);
                glVertex3f(x, y, 0.0f);
            }
        glEnd();
    }
}

static void LitScene(BOOL cpu)
{
    static GLfloat lpos[4] = { 0.6f, 0.8f, 1.5f, 1.0f };
    static GLfloat la[4] = { 0.1f, 0.1f, 0.1f, 1.0f };
    static GLfloat ld[4] = { 0.9f, 0.9f, 0.8f, 1.0f };
    static GLfloat ls[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static GLfloat ms[4] = { 0.7f, 0.7f, 0.7f, 1.0f };
    static GLfloat gamb[4] = { 0.15f, 0.15f, 0.15f, 1.0f };
    static GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    Reset();
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-0.6, 0.6, -0.6, 0.6, 1.0, 10.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glLightfv(GL_LIGHT0, GL_POSITION, lpos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, la);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, ld);
    glLightfv(GL_LIGHT0, GL_SPECULAR, ls);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, gamb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, ms);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 16.0f);
    if (s_litmode != 1)
    {
        glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
        glEnable(GL_COLOR_MATERIAL);
    }
    if (s_litmode != 0)
    {
        static GLfloat dir[4] = { 0.3f, 0.5f, 1.0f, 0.0f };
        static GLfloat fd[4] = { 0.8f, 0.6f, 0.4f, 1.0f };
        static GLfloat bd[4] = { 0.2f, 0.7f, 0.3f, 1.0f };
        static GLfloat fa[4] = { 0.3f, 0.2f, 0.1f, 1.0f };

        glLightfv(GL_LIGHT0, GL_POSITION, dir);
        glMaterialfv(GL_FRONT, GL_DIFFUSE, fd);
        glMaterialfv(GL_FRONT, GL_AMBIENT, fa);
        glMaterialfv(GL_BACK, GL_DIFFUSE, bd);
        glMaterialfv(GL_BACK, GL_AMBIENT, fa);
        glMaterialf(GL_BACK, GL_SHININESS, 40.0f);
        glLightModelf(GL_LIGHT_MODEL_TWO_SIDE, 1.0f);
    }
    glEnable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    if (cpu)
        DarkLight1();
    if (s_dimlight)
    {
        static GLfloat dim[4] = { 0.0f, 0.0f, 0.3f, 1.0f };
        glLightfv(GL_LIGHT1, GL_DIFFUSE, dim);
    }
    glTranslatef(0.0f, 0.0f, -2.0f);
    Begin();
    if (s_litmode == 0)
        LitGrid();
    else
    {
        /* left half front faces; right half mirrored: clockwise, back faces */
        glPushMatrix();
        glTranslatef(-0.5f, 0.0f, 0.0f);
        glScalef(0.5f, 1.0f, 1.0f);
        LitGrid();
        glPopMatrix();
        glPushMatrix();
        glTranslatef(0.5f, 0.0f, 0.0f);
        glScalef(-0.5f, 1.0f, 1.0f);
        LitGrid();
        glPopMatrix();
    }
    Show();
    glLightModelf(GL_LIGHT_MODEL_TWO_SIDE, 0.0f);
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_NORMALIZE);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);
    glDisable(GL_LIGHT1);
    Ortho();
}

static void LitCpuCase(void)
{
    LONG x, y, n, worst, over, lit;
    ULONG a, b;
    LONG d;
    int c;

    LitScene(FALSE);
    n = 0;
    for (y = LC_STEP / 2; y < S; y += LC_STEP)
        for (x = LC_STEP / 2; x < S; x += LC_STEP)
            lc_a[n++] = ReadRGB(&rp, x, y);
    LitScene(TRUE);
    n = 0;
    worst = 0;
    over = 0;
    lit = 0;
    for (y = LC_STEP / 2; y < S; y += LC_STEP)
        for (x = LC_STEP / 2; x < S; x += LC_STEP)
        {
            a = lc_a[n++];
            b = ReadRGB(&rp, x, y);
            if (a != 0)
                lit++;
            for (c = 0; c < 24; c += 8)
            {
                d = Diff((LONG) ((a >> c) & 0xff), (LONG) ((b >> c) & 0xff));
                if (d > worst)
                    worst = d;
                if (d > 3)
                {
                    over++;
                    break;
                }
            }
        }
    if (s_dimlight)
    {
        /* GL_LIGHT1 dim blue: only the CPU path sees a second light */
        Note("litcpu2: samples differing (dim second light)", over);
        WantBelow("litcpu2: the second light shows (worst > 20)", 20 - worst, 0);
        return;
    }
    Note("litcpu: samples drawn (of 1024)", lit);
    Note("litcpu: worst channel difference shader vs CPU", worst);
    WantBelow("litcpu: samples differing by more than 3", over, 1);
    WantBelow("litcpu: picture empty?", 1024 - lit, 1024);
}

/* --- vbuf ------------------------------------------------------------------------- */

static void VbufCase(void)
{
    int i;
    GLenum err;

    Reset();
    ClearErrors();
    Begin();
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glBegin(GL_TRIANGLES);
    /* 999 triangles across the left half, then the last one on the right */
    for (i = 0; i < 999; i++)
    {
        GLfloat y = (GLfloat) (i % 128);
        glVertex3f(0.0f, y, 0.0f);
        glVertex3f(0.0f, y + 1.0f, 0.0f);
        glVertex3f(60.0f, y + 1.0f, 0.0f);
    }
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glVertex3f(70.0f, 10.0f, 0.0f);
    glVertex3f(70.0f, 120.0f, 0.0f);
    glVertex3f(125.0f, 120.0f, 0.0f);
    glEnd();
    err = glGetError();
    Show();
    WantInt("vbuf: 3000-vertex glBegin block, GL error", (LONG) err, GL_NO_ERROR);
    Want("vbuf: the block's last triangle (vertex 3000)", 80, 110, 0.0f, 1.0f, 0.0f);
    Want("vbuf: the block's first triangles", 4, 64, 1.0f, 0.0f, 0.0f);

    /* a lit block with a glNormal3f per vertex: the normal buffer grows too */
    LightFromViewer();
    ClearErrors();
    Begin();
    glBegin(GL_TRIANGLES);
    for (i = 0; i < 999; i++)
    {
        GLfloat y = (GLfloat) (i % 128);
        glNormal3f(1.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, y, 0.0f);
        glNormal3f(1.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, y + 1.0f, 0.0f);
        glNormal3f(1.0f, 0.0f, 0.0f);
        glVertex3f(60.0f, y + 1.0f, 0.0f);
    }
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(70.0f, 10.0f, 0.0f);
    glVertex3f(70.0f, 120.0f, 0.0f);
    glVertex3f(125.0f, 120.0f, 0.0f);
    glEnd();
    err = glGetError();
    Show();
    WantInt("vbuf: lit 3000-vertex block with normals, GL error", (LONG) err, GL_NO_ERROR);
    Want("vbuf: its last triangle lit by ITS normal", 80, 110, 1.0f, 1.0f, 1.0f);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);

    /* glArrayElement, 3000 of them in one block */
    {
        static GLfloat av[3 * 3];
        av[0] = 70.0f; av[1] = 10.0f;  av[2] = 0.0f;
        av[3] = 70.0f; av[4] = 120.0f; av[5] = 0.0f;
        av[6] = 125.0f; av[7] = 120.0f; av[8] = 0.0f;
        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, av);
        glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
        ClearErrors();
        Begin();
        glBegin(GL_TRIANGLES);
        for (i = 0; i < 1000; i++)
        {
            glArrayElement(0);
            glArrayElement(1);
            glArrayElement(2);
        }
        glEnd();
        err = glGetError();
        Show();
        glDisableClientState(GL_VERTEX_ARRAY);
        WantInt("vbuf: 3000 x glArrayElement in one block, GL error", (LONG) err, GL_NO_ERROR);
        Want("vbuf: the glArrayElement block drawn", 80, 110, 0.0f, 0.0f, 1.0f);
    }
}

/* vbuf2 (run alone, on a fresh context): what the growth must NOT do. An
 * array pointer the program never set still reads NULL after the buffers
 * grew (the placeholders move with the buffer), and glNormal3f between draws,
 * outside any block, grows nothing and keeps the current normal. */
static void Vbuf2Case(void)
{
    GLvoid *p0 = (GLvoid *) 1, *p1 = (GLvoid *) 1;
    GLfloat n[4];
    ULONG a0, a1;
    GLenum err;
    int i;

    Reset();
    glGetPointerv(GL_VERTEX_ARRAY_POINTER, &p0);
    ClearErrors();
    Begin();
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glBegin(GL_TRIANGLES);
    for (i = 0; i < 1000; i++)
    {
        GLfloat y = (GLfloat) (i % 128);
        glVertex3f(0.0f, y, 0.0f);
        glVertex3f(0.0f, y + 1.0f, 0.0f);
        glVertex3f(60.0f, y + 1.0f, 0.0f);
    }
    glEnd();
    Show();
    glGetPointerv(GL_VERTEX_ARRAY_POINTER, &p1);
    if (p0 == NULL)
        WantInt("vbuf2: unset vertex array pointer after a grow is NULL", (LONG) (p1 == NULL), 1);
    else
        Note("vbuf2: vertex array pointer was set before, skipped", (LONG) p0);

    a0 = AvailMem(MEMF_ANY);
    for (i = 0; i < 5000; i++)
        glNormal3f(0.0f, 0.0f, 1.0f);
    glNormal3f(0.0f, 0.6f, 0.8f);
    err = glGetError();
    a1 = AvailMem(MEMF_ANY);
    glGetFloatv(GL_CURRENT_NORMAL, n);
    WantInt("vbuf2: 5001 glNormal3f outside a block, GL error", (LONG) err, GL_NO_ERROR);
    WantBelow("vbuf2: ... memory they took (bytes)", (LONG) (a0 > a1 ? a0 - a1 : 0), 65536);
    WantInt("vbuf2: ... current normal is the last one (y x 10)", (LONG) (n[1] * 10.0f + 0.5f), 6);
}

/* --- add -------------------------------------------------------------------------- */

static void AddCase(void)
{
    GLuint t0, t1;
    const char *ext;

    Reset();
    ext = (const char *) glGetString(GL_EXTENSIONS);
    WantInt("add: GL_EXT_texture_env_add advertised", (ext != NULL && strstr(ext, "GL_EXT_texture_env_add") != NULL) ? 1 : 0, 1);

    /* unit 0: 0.25, unit 1: 0.5 added */
    glActiveTextureARB(GL_TEXTURE0_ARB);
    t0 = GrayTex(64);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    t1 = GrayTex(128);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
    Begin();
    glBegin(GL_QUADS);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 0.0f);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 1.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 1.0f);
    glVertex3f(128.0f, 128.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 0.0f);
    glVertex3f(128.0f, 0.0f, 0.0f);
    glEnd();
    Show();
    Want("add: unit 1 GL_ADD (0.25 + 0.5)", 64, 64, 0.75f, 0.75f, 0.75f);
    /* the same with fog on, its factor 1 (start and end far beyond the quad):
     * the fogged unit-1 ADD shader, same colour */
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 100.0f);
    glFogf(GL_FOG_END, 200.0f);
    glEnable(GL_FOG);
    Begin();
    glBegin(GL_QUADS);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 0.0f);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 1.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 1.0f);
    glVertex3f(128.0f, 128.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 0.0f);
    glVertex3f(128.0f, 0.0f, 0.0f);
    glEnd();
    Show();
    glDisable(GL_FOG);
    Want("add: unit 1 GL_ADD with fog (factor 1)", 64, 64, 0.75f, 0.75f, 0.75f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t1);
    glActiveTextureARB(GL_TEXTURE0_ARB);

    /* unit 0 alone, GL_ADD with the alpha test on: primary 0.25 + texel 0.25 */
    glBindTexture(GL_TEXTURE_2D, t0);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.1f);
    glColor4f(0.25f, 0.25f, 0.25f, 1.0f);
    Begin();
    TexQuad();
    Show();
    Want("add: unit 0 GL_ADD with the alpha test (0.25 + 0.25)", 64, 64, 0.5f, 0.5f, 0.5f);
    /* the same flat-shaded (Zod's hit flash: GL_FLAT, glColor4ub, GL_GREATER 0) */
    glShadeModel(GL_FLAT);
    glAlphaFunc(GL_GREATER, 0.0f);
    Begin();
    TexQuad();
    Show();
    Want("add: unit 0 GL_ADD, alpha test, GL_FLAT (0.25 + 0.25)", 64, 64, 0.5f, 0.5f, 0.5f);
    /* GL_LESS 0.1 discards everything (alpha 1): the discard still works */
    glAlphaFunc(GL_LESS, 0.1f);
    Begin();
    TexQuad();
    Show();
    Want("add: unit 0 GL_ADD, GL_FLAT, GL_LESS 0.1 discards", 64, 64, 0.0f, 0.0f, 0.0f);
    glShadeModel(GL_SMOOTH);
    Begin();
    TexQuad();
    Show();
    Want("add: unit 0 GL_ADD, smooth, GL_LESS 0.1 discards", 64, 64, 0.0f, 0.0f, 0.0f);
    glAlphaFunc(GL_GREATER, 0.1f);
    glDisable(GL_ALPHA_TEST);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t0);
}

/* An RGBA texture, white, alpha 0 in the left half and 255 in the right. */
static GLuint HalfAlphaTex(void)
{
    static GLubyte texels[4 * 4 * 4];
    GLuint t;
    int x, y;

    for (y = 0; y < 4; y++)
        for (x = 0; x < 4; x++)
        {
            GLubyte *p = &texels[(y * 4 + x) * 4];

            p[0] = p[1] = p[2] = 255;
            p[3] = (x < 2) ? 0 : 255;
        }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    return t;
}

/* Both units textured, GL_MODULATE; a quad whose left vertices take cl and
 * right vertices cr (NULL: the current colour). */
static void MtexColQuad(const GLfloat *cl, const GLfloat *cr)
{
    glBegin(GL_QUADS);
    if (cl) glColor4f(cl[0], cl[1], cl[2], cl[3]);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 0.0f);
    glVertex3f(0.0f, 0.0f, 0.0f);
    if (cl) glColor4f(cl[0], cl[1], cl[2], cl[3]);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 1.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    if (cr) glColor4f(cr[0], cr[1], cr[2], cr[3]);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 1.0f);
    glVertex3f(128.0f, 128.0f, 0.0f);
    if (cr) glColor4f(cr[0], cr[1], cr[2], cr[3]);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 0.0f);
    glVertex3f(128.0f, 0.0f, 0.0f);
    glEnd();
}

/* Unlit multitexture takes the vertex colour (GL: unit 0 modulates the
 * primary colour), and the alpha test applies to it (GL_GREATER). */
static void MtexColCase(void)
{
    static const GLfloat red[4]  = { 1.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat blue[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    static const GLfloat half[4] = { 1.0f, 1.0f, 1.0f, 0.5f };
    GLuint t0, t1;

    Reset();
    glShadeModel(GL_SMOOTH);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    t0 = GrayTex(255);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    t1 = GrayTex(255);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    Begin();
    MtexColQuad(NULL, NULL);
    Show();
    Want("mtex: white x white, glColor red: red", 64, 64, 1.0f, 0.0f, 0.0f);

    Begin();
    MtexColQuad(red, blue);
    Show();
    Want("mtex: red left, blue right: the middle purple", 64, 64, 0.5f, 0.0f, 0.5f);

    /* white colours: the colourless shader, 0.5 x 0.5 */
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDeleteTextures(1, &t0);
    t0 = GrayTex(128);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    glDeleteTextures(1, &t1);
    t1 = GrayTex(128);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    Begin();
    MtexColQuad(NULL, NULL);
    Show();
    Want("mtex: 0.5 x 0.5, white: 0.25", 64, 64, 0.25f, 0.25f, 0.25f);
    glColor4f(0.5f, 0.5f, 0.5f, 1.0f);
    Begin();
    MtexColQuad(NULL, NULL);
    Show();
    Want("mtex: 0.5 x 0.5, colour 0.5: 0.125", 64, 64, 0.125f, 0.125f, 0.125f);

    /* the alpha test: unit 0 clear on the left, opaque on the right */
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDeleteTextures(1, &t0);
    t0 = HalfAlphaTex();
    glActiveTextureARB(GL_TEXTURE1_ARB);
    glDeleteTextures(1, &t1);
    t1 = GrayTex(255);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    Begin();
    MtexColQuad(NULL, NULL);
    Show();
    Want("mtex: GL_GREATER 0.5, clear texels discarded", 16, 64, 0.0f, 0.0f, 0.0f);
    Want("mtex: GL_GREATER 0.5, opaque texels drawn", 112, 64, 1.0f, 1.0f, 1.0f);
    /* DevilutionX's blended pass: vertex alpha 0.5, GL_GREATER 0.25, blended */
    glAlphaFunc(GL_GREATER, 0.25f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    Begin();
    MtexColQuad(half, half);
    Show();
    Want("mtex: alpha 1 x 0.5 > 0.25, blended over black: 0.5", 112, 64, 0.5f, 0.5f, 0.5f);
    Want("mtex: alpha 0 x 0.5, discarded", 16, 64, 0.0f, 0.0f, 0.0f);
    glAlphaFunc(GL_GREATER, 0.75f);
    Begin();
    MtexColQuad(half, half);
    Show();
    Want("mtex: alpha 0.5 not > 0.75: discarded", 112, 64, 0.0f, 0.0f, 0.0f);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.1f);
    WantInt("mtex: GL error", (LONG) glGetError(), 0);

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t1);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t0);
}

/* Diagnostic: white textures on both units, a constant or per-vertex colour,
 * the pixel at four x positions printed (NOTE lines). */
static void MtexDbgCase(void)
{
    static const GLfloat cols[4][4] = {
        { 0.2f, 0.4f, 0.6f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f },
        { 0.0f, 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } };
    static const LONG xs[4] = { 16, 48, 80, 112 };
    GLuint t0, t1;
    LONG got[3];
    int c, k;

    Reset();
    glShadeModel(GL_SMOOTH);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    t0 = GrayTex(255);
    glEnable(GL_TEXTURE_2D);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    t1 = GrayTex(255);
    glEnable(GL_TEXTURE_2D);
    for (c = 0; c < 4; c++)
    {
        glColor4f(cols[c][0], cols[c][1], cols[c][2], cols[c][3]);
        Begin();
        MtexColQuad(NULL, NULL);
        Show();
        for (k = 0; k < 4; k++)
        {
            PixelIs(&rp, xs[k], 64, 0.0f, 0.0f, 0.0f, got);
            Printf("NOTE mtexdbg colour %ld x=%3ld: %3ld %3ld %3ld\n", (LONG) c, xs[k], got[0], got[1], got[2]);
        }
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t1);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t0);
}

/* GL_FOG under glOrtho: the fog distance is the eye z, not the (constant) w.
 * glOrtho(0,128,128,0, 0,20): red quads at eye z -5 and -15 over a blue fog
 * colour; linear 0..20 gives f = 0.75 and 0.25, GL_EXP density 0.1 gives
 * e^-0.5 = 0.607 and e^-1.5 = 0.223. */
static void OrthoFogQuad(GLfloat x0, GLfloat x1, GLfloat z)
{
    glBegin(GL_QUADS);
    glVertex3f(x0, 32.0f, z);
    glVertex3f(x1, 32.0f, z);
    glVertex3f(x1, 96.0f, z);
    glVertex3f(x0, 96.0f, z);
    glEnd();
}

static void OrthoFogCase(void)
{
    static const GLfloat blue[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

    Reset();
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, 128.0, 128.0, 0.0, 0.0, 20.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glFogfv(GL_FOG_COLOR, (GLfloat *) blue);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 0.0f);
    glFogf(GL_FOG_END, 20.0f);
    glEnable(GL_FOG);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    Begin();
    OrthoFogQuad(8.0f, 56.0f, -5.0f);
    OrthoFogQuad(72.0f, 120.0f, -15.0f);
    Show();
    Want("orthofog: linear, eye z -5: f 0.75", 32, 64, 0.75f, 0.0f, 0.25f);
    Want("orthofog: linear, eye z -15: f 0.25", 96, 64, 0.25f, 0.0f, 0.75f);
    glFogi(GL_FOG_MODE, GL_EXP);
    glFogf(GL_FOG_DENSITY, 0.1f);
    Begin();
    OrthoFogQuad(8.0f, 56.0f, -5.0f);
    OrthoFogQuad(72.0f, 120.0f, -15.0f);
    Show();
    Want("orthofog: GL_EXP 0.1, eye z -5: f 0.607", 32, 64, 0.607f, 0.0f, 0.393f);
    Want("orthofog: GL_EXP 0.1, eye z -15: f 0.223", 96, 64, 0.223f, 0.0f, 0.777f);
    /* a mirrored range: glOrtho(.., -20, 0) puts the visible eye z in [0, 20];
     * GL's fog distance is |z|, so z +5 fogs like z -5 */
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, 128.0, 128.0, 0.0, -20.0, 0.0);
    glMatrixMode(GL_MODELVIEW);
    Begin();
    OrthoFogQuad(8.0f, 56.0f, 5.0f);
    Show();
    Want("orthofog: linear, eye z +5 (|z|): f 0.75", 32, 64, 0.75f, 0.0f, 0.25f);
    /* the perspective loaded into GL_MODELVIEW under an identity projection
     * (some programs keep their whole transform there): the eye distance is
     * still the clip w, 5 here -- linear 0..10 gives f 0.5 */
    glFogf(GL_FOG_END, 10.0f);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glFrustum(-1.0, 1.0, -1.0, 1.0, 1.0, 100.0);
    Begin();
    glBegin(GL_QUADS);
    glVertex3f(-2.0f, -2.0f, -5.0f);
    glVertex3f(2.0f, -2.0f, -5.0f);
    glVertex3f(2.0f, 2.0f, -5.0f);
    glVertex3f(-2.0f, 2.0f, -5.0f);
    glEnd();
    Show();
    Want("orthofog: perspective in the modelview, w 5: f 0.5", 64, 64, 0.5f, 0.0f, 0.5f);
    glLoadIdentity();
    glDisable(GL_FOG);
    WantInt("orthofog: GL error", (LONG) glGetError(), 0);
    Reset();
}

/* A LIT multitextured draw under the alpha test (GL_GREATER) writes depth: a
 * red quad drawn behind it afterwards stays hidden. */
static void MtexLitCase(void)
{
    GLuint t0, t1;
    LONG got[3];

    Reset();
    glActiveTextureARB(GL_TEXTURE0_ARB);
    t0 = GrayTex(255);
    glEnable(GL_TEXTURE_2D);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    t1 = GrayTex(255);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    Begin();
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 0.0f);
    glVertex3f(0.0f, 0.0f, -2.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 1.0f);
    glVertex3f(0.0f, 128.0f, -2.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 1.0f);
    glVertex3f(128.0f, 128.0f, -2.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 0.0f);
    glVertex3f(128.0f, 0.0f, -2.0f);
    glEnd();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDisable(GL_TEXTURE_2D);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glBegin(GL_QUADS);
    glVertex3f(32.0f, 32.0f, -10.0f);
    glVertex3f(96.0f, 32.0f, -10.0f);
    glVertex3f(96.0f, 96.0f, -10.0f);
    glVertex3f(32.0f, 96.0f, -10.0f);
    glEnd();
    Show();
    PixelIs(&rp, 64, 64, 0.0f, 0.0f, 0.0f, got);
    Printf("NOTE mtexlit: the pixel                                     %3ld %3ld %3ld\n", got[0], got[1], got[2]);
    WantInt("mtexlit: the far red quad stays hidden (green > 100)", (got[1] > 100) ? 1 : 0, 1);
    WantInt("mtexlit: GL error", (LONG) glGetError(), 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHT0);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    glDeleteTextures(1, &t1);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDeleteTextures(1, &t0);
    glAlphaFunc(GL_GREATER, 0.1f);
}

static GLuint AlphaTex(GLubyte a)
{
    static GLubyte texels[4 * 4];
    GLuint t;
    int i;

    for (i = 0; i < 16; i++)
        texels[i] = a;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, 4, 4, 0, GL_ALPHA, GL_UNSIGNED_BYTE, texels);
    return t;
}

/* --- flatlit2 --------------------------------------------------------------------- */

static void LitDefaults(void);

/* GL_FLAT, lit, under two lights -- the second dim blue, which sends the draw
 * to the CPU lighting: a triangle whose vertex normals differ is drawn all
 * over in its provoking (last) vertex's lit colour, n.L 0.6 -- the CPU path
 * forced GL_SMOOTH and drew it Gouraud (n.L 1 near the first vertex). The
 * same with one light (the shader's flat-lit path) first. */
static void FlatLit2Case(void)
{
    static const GLfloat front[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat dim[4] = { 0.0f, 0.0f, 0.3f, 1.0f };
    int pass;
    float b;

    for (pass = 0; pass < 2; pass++)
    {
        Reset();
        LightFromViewer();
        if (pass)
        {
            glLightfv(GL_LIGHT1, GL_POSITION, front);
            glLightfv(GL_LIGHT1, GL_AMBIENT, black);
            glLightfv(GL_LIGHT1, GL_DIFFUSE, dim);
            glLightfv(GL_LIGHT1, GL_SPECULAR, black);
            glEnable(GL_LIGHT1);
        }
        glShadeModel(GL_FLAT);
        Begin();
        glBegin(GL_TRIANGLES);
        glNormal3f(0.0f, 0.0f, 1.0f);
        glVertex3f(8.0f, 8.0f, 0.0f);
        glNormal3f(0.8f, 0.0f, 0.6f);
        glVertex3f(8.0f, 120.0f, 0.0f);
        glNormal3f(-0.8f, 0.0f, 0.6f);
        glVertex3f(120.0f, 120.0f, 0.0f);
        glEnd();
        Show();
        b = pass ? 0.78f : 0.6f;
        Want(pass ? "flatlit2: two lights, near the first vertex" : "flatlit2: one light, near the first vertex",
             14, 24, 0.6f, 0.6f, b);
        Want(pass ? "flatlit2: two lights, near the second vertex" : "flatlit2: one light, near the second vertex",
             14, 112, 0.6f, 0.6f, b);
        Want(pass ? "flatlit2: two lights, near the third vertex" : "flatlit2: one light, near the third vertex",
             100, 114, 0.6f, 0.6f, b);
        glShadeModel(GL_SMOOTH);
        LitDefaults();
    }

    /* the same triangle from vertex and normal arrays, no colour array (a
     * gathered draw: its vertices carry the CPU-lit colours, not the current
     * colour), drawn with glDrawArrays and as locked triangles */
    {
        static const GLfloat v[9] = { 8.0f, 8.0f, 0.0f, 8.0f, 120.0f, 0.0f, 120.0f, 120.0f, 0.0f };
        static const GLfloat nv[9] = { 0.0f, 0.0f, 1.0f, 0.8f, 0.0f, 0.6f, -0.8f, 0.0f, 0.6f };
        static const GLubyte idx[3] = { 0, 1, 2 };
        int how;

        for (how = 0; how < 2; how++)
        {
            Reset();
            LightFromViewer();
            glLightfv(GL_LIGHT1, GL_POSITION, front);
            glLightfv(GL_LIGHT1, GL_AMBIENT, black);
            glLightfv(GL_LIGHT1, GL_DIFFUSE, dim);
            glLightfv(GL_LIGHT1, GL_SPECULAR, black);
            glEnable(GL_LIGHT1);
            glShadeModel(GL_FLAT);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            glVertexPointer(3, GL_FLOAT, 0, v);
            glNormalPointer(GL_FLOAT, 0, nv);
            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_NORMAL_ARRAY);
            Begin();
            if (how == 0)
                glDrawArrays(GL_TRIANGLES, 0, 3);
            else
            {
                glLockArrays(0, 3);
                glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_BYTE, idx);
                glUnlockArrays();
            }
            Show();
            glDisableClientState(GL_NORMAL_ARRAY);
            glDisableClientState(GL_VERTEX_ARRAY);
            Want(how ? "flatlit2: two lights, locked, near the first vertex" : "flatlit2: two lights, glDrawArrays, near the first vertex",
                 14, 24, 0.6f, 0.6f, 0.78f);
            Want(how ? "flatlit2: two lights, locked, near the third vertex" : "flatlit2: two lights, glDrawArrays, near the third vertex",
                 100, 114, 0.6f, 0.6f, 0.78f);
            glShadeModel(GL_SMOOTH);
            LitDefaults();
        }
    }
    WantInt("flatlit2: GL error", (LONG) glGetError(), 0);
}

/* --- specgate --------------------------------------------------------------------- */

/* A quad facing the viewer (normal 0,0,1), lit by one directional light with
 * only a specular part (white, shininess 1; diffuse and ambient black). Light
 * at (0, 0.8, -0.6): N.L = -0.6, N.H = 0.447 -- GL gives no highlight, black.
 * Light at (0, 0.6, 0.8): N.L = 0.8, N.H = 0.949 -- a highlight of 0.949. */
static void SpecGateOne(const GLfloat *pos, const char *what, float want)
{
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    Reset();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, black);
    glLightfv(GL_LIGHT0, GL_SPECULAR, white);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, white);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 1.0f);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    Begin();
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(16.0f, 16.0f, 0.0f);
    glVertex3f(112.0f, 16.0f, 0.0f);
    glVertex3f(112.0f, 112.0f, 0.0f);
    glVertex3f(16.0f, 112.0f, 0.0f);
    glEnd();
    Show();
    tol = 10;
    Want(what, 64, 64, want, want, want);
    tol = 6;
    LitDefaults();
}

static void SpecGateCase(void)
{
    static const GLfloat behind[4] = { 0.0f, 0.8f, -0.6f, 0.0f };
    static const GLfloat front[4] = { 0.0f, 0.6f, 0.8f, 0.0f };

    SpecGateOne(behind, "specgate: light behind the surface, no highlight", 0.0f);
    SpecGateOne(front, "specgate: light in front, highlight N.H 0.949", 0.949f);
    WantInt("specgate: GL error", (LONG) glGetError(), 0);
}

/* --- flattwo ---------------------------------------------------------------------- */

/* GL_FLAT, two-sided, two lights (the CPU lighting): a quad facing away (drawn
 * clockwise, its normals pointing away from the viewer) takes the BACK
 * material, lit by the negated normal -- not the front colour a flat run
 * carries (black here: the front side faces away from both lights). */
static void FlatTwoCase(void)
{
    static const GLfloat front[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat dim[4] = { 0.0f, 0.0f, 0.3f, 1.0f };
    static const GLfloat red[4] = { 0.8f, 0.0f, 0.0f, 1.0f };
    static const GLfloat backd[4] = { 0.0f, 0.8f, 0.5f, 1.0f };
    int how;

    for (how = 0; how < 2; how++)
    {
        Reset();
        LightFromViewer();
        glLightfv(GL_LIGHT1, GL_POSITION, front);
        glLightfv(GL_LIGHT1, GL_AMBIENT, black);
        glLightfv(GL_LIGHT1, GL_DIFFUSE, dim);
        glLightfv(GL_LIGHT1, GL_SPECULAR, black);
        glEnable(GL_LIGHT1);
        glMaterialfv(GL_FRONT, GL_DIFFUSE, red);
        glMaterialfv(GL_BACK, GL_DIFFUSE, backd);
        glLightModelf(GL_LIGHT_MODEL_TWO_SIDE, 1.0f);
        glShadeModel(GL_FLAT);
        Begin();
        /* TL, TR, BR, BL in window space (y down): clockwise, a back face */
        glBegin(how ? GL_TRIANGLE_FAN : GL_QUADS);
        glNormal3f(0.0f, 0.0f, -1.0f);
        glVertex3f(16.0f, 16.0f, 0.0f);
        glVertex3f(112.0f, 16.0f, 0.0f);
        glVertex3f(112.0f, 112.0f, 0.0f);
        glVertex3f(16.0f, 112.0f, 0.0f);
        glEnd();
        Show();
        /* back diffuse (0, 0.8, 0.5) x light 0 white + (0, 0, 0.3) x light 1 */
        Want(how ? "flattwo: back face, a fan: the back material" : "flattwo: back face, a quad: the back material",
             64, 64, 0.0f, 0.8f, 0.65f);
        glLightModelf(GL_LIGHT_MODEL_TWO_SIDE, 0.0f);
        glShadeModel(GL_SMOOTH);
        LitDefaults();
    }
    WantInt("flattwo: GL error", (LONG) glGetError(), 0);
}

static void MtexQuad(void)
{
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 0.0f);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 1.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 1.0f);
    glVertex3f(128.0f, 128.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 0.0f);
    glVertex3f(128.0f, 0.0f, 0.0f);
    glEnd();
}

/* texswap: 16-bit texels honour GL_UNPACK_SWAP_BYTES; a negative sub-image
 * size is GL_INVALID_VALUE for them as for bytes. */
static void TexSwapCase(void)
{
    static GLubyte le[4 * 4 * 2];
    GLuint t;
    GLenum err;
    int i;

    Reset();
    for (i = 0; i < 16; i++)
    {
        le[i * 2 + 0] = 0x00;   /* 0x8000 little-endian: 0.5 */
        le[i * 2 + 1] = 0x80;
    }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_TRUE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, 4, 4, 0, GL_LUMINANCE, GL_UNSIGNED_SHORT, le);
    glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_FALSE);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    Begin();
    TexQuad();
    Show();
    Want("texswap: LE 16-bit luminance with SWAP_BYTES = 0.5", 64, 64, 0.5f, 0.5f, 0.5f);
    ClearErrors();
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, -1, 4, GL_LUMINANCE, GL_UNSIGNED_SHORT, le);
    err = glGetError();
    WantInt("texswap: 16-bit sub-image width -1: GL_INVALID_VALUE", (LONG) err, GL_INVALID_VALUE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t);
}

/* add2: the GL_ADD shapes that must NOT take the ADD shaders -- a lit
 * multitextured draw keeps its lighting, and an alpha-only texture (texels
 * stored white) gives GL's C = Cf under GL_ADD, on either unit. */
static void Add2Case(void)
{
    GLuint t0, t1;
    ULONG px;

    Reset();
    /* lit, unit 0 0.5 MODULATE, unit 1 0.5 GL_ADD: the ADD shader would draw
     * 0.5 + 0.5 = white and drop the light; lit it stays at most 0.25 */
    glActiveTextureARB(GL_TEXTURE0_ARB);
    t0 = GrayTex(128);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    t1 = GrayTex(128);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
    LightFromViewer();
    Begin();
    MtexQuad();
    Show();
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);
    px = ReadRGB(&rp, 64, 64);
    WantBelow("add2: lit, unit 1 GL_ADD keeps the light (red)", (LONG) ((px >> 16) & 0xff), 100);
    glDeleteTextures(1, &t1);

    /* unit 1 alpha-only under GL_ADD: C = C0 = 0.5 (white texels would give 1) */
    t1 = AlphaTex(255);
    Begin();
    MtexQuad();
    Show();
    Want("add2: unit 1 GL_ADD, GL_ALPHA texture: C = C0", 64, 64, 0.5f, 0.5f, 0.5f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t1);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDeleteTextures(1, &t0);

    /* unit 0 alpha-only under GL_ADD: C = Cf = 0.25 */
    t0 = AlphaTex(255);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
    glColor4f(0.25f, 0.25f, 0.25f, 1.0f);
    Begin();
    TexQuad();
    Show();
    Want("add2: unit 0 GL_ADD, GL_ALPHA texture: C = Cf", 64, 64, 0.25f, 0.25f, 0.25f);
    /* ... and under the alpha test (the GL_ADD + alpha-test shaders' path) */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.1f);
    Begin();
    TexQuad();
    Show();
    glDisable(GL_ALPHA_TEST);
    Want("add2: unit 0 GL_ADD + alpha test, GL_ALPHA tex: C = Cf", 64, 64, 0.25f, 0.25f, 0.25f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t0);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

/* --- lscape: Landscape's terrain path, one feature at a time ---------------------- */

#define LSN 32
#define LSV (LSN + 1)
static GLfloat ls_v[LSV * LSV * 7];
static GLushort ls_i[LSN * LSN * 6];

static GLuint RgbaTex(GLubyte r, GLubyte g, GLubyte b)
{
    static GLubyte texels[4 * 4 * 4];
    GLuint t;
    int i;

    for (i = 0; i < 16; i++)
    {
        texels[i * 4 + 0] = r;
        texels[i * 4 + 1] = g;
        texels[i * 4 + 2] = b;
        texels[i * 4 + 3] = 255;
    }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    return t;
}

static void LsDraw(int units, int lock, int landscape_seq, const char *what)
{
    if (landscape_seq)
    {
        /* Landscape's order: depth-only clear, a background quad with the
         * depth test off, then the terrain with GL_LEQUAL */
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_DEPTH_TEST);
        glActiveTextureARB(GL_TEXTURE1_ARB);
        glDisable(GL_TEXTURE_2D);
        glActiveTextureARB(GL_TEXTURE0_ARB);
        glDisable(GL_TEXTURE_2D);
        glDisableClientState(GL_VERTEX_ARRAY);
        glBegin(GL_QUADS);
        glColor4f(0.1f, 0.1f, 0.4f, 1.0f);
        glVertex3f(0.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, 128.0f, 0.0f);
        glVertex3f(128.0f, 128.0f, 0.0f);
        glVertex3f(128.0f, 0.0f, 0.0f);
        glEnd();
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnable(GL_TEXTURE_2D);
        if (units == 2)
        {
            glActiveTextureARB(GL_TEXTURE1_ARB);
            glEnable(GL_TEXTURE_2D);
            glActiveTextureARB(GL_TEXTURE0_ARB);
        }
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
    }
    else
        Begin();
    if (lock)
        glLockArrays(0, LSV * LSV);
    glDrawElements(GL_TRIANGLES, LSN * LSN * 6, GL_UNSIGNED_SHORT, ls_i);
    if (lock)
        glUnlockArrays();
    Show();
    Want(what, 64, 64, 1.0f, 0.0f, 0.0f);
    glDisable(GL_DEPTH_TEST);
}

/* Pixels with red above half in a box: wireframe pictures are compared by count. */
static LONG CountRed(LONG x0, LONG y0, LONG x1, LONG y1)
{
    LONG x, y, n = 0;

    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            if (((ReadRGB(&rp, x, y) >> 16) & 0xff) > 128)
                n++;
    return n;
}

/* got within pct percent of want (and want not empty) */
static void WantClose(const char *what, LONG got, LONG want, LONG pct)
{
    BOOL ok;

    ok = (BOOL) (want > 0 && Diff(got, want) * 100 <= want * pct);
    Count(ok);
    Printf("%s %-52s got %ld, want %ld (+-%ld %%)\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what, got, want, pct);
}

/* glPolygonMode GL_LINE over locked draws (d_DrawWireframeLocked): the
 * picture must equal the same draw unlocked. A lock wider than one gather
 * splits into runs whose first vertex is not 0; a narrow lock may start
 * anywhere. */
static void LsWire(const GLushort *idx, int count, int lockfirst, int locksize, LONG y0, LONG y1, const char *what)
{
    LONG unlocked, locked;
    char name[64];

    Begin();
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, idx);
    Show();
    unlocked = CountRed(0, y0, S, y1);
    Begin();
    glLockArrays(lockfirst, locksize);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, idx);
    glUnlockArrays();
    Show();
    locked = CountRed(0, y0, S, y1);
    strcpy(name, "lscape: wire, ");
    strcat(name, what);
    WantClose(name, locked, unlocked, 0);
}

static void LscapeCase(void)
{
    GLuint t0, t1;
    int i, j;
    GLushort *ip;

    Reset();
    for (j = 0; j < LSV; j++)
        for (i = 0; i < LSV; i++)
        {
            GLfloat *p = &ls_v[(j * LSV + i) * 7];

            p[0] = (GLfloat) i * 4.0f;
            p[1] = (GLfloat) j * 4.0f;
            p[2] = -1.0f;
            p[3] = (GLfloat) i / 8.0f;
            p[4] = (GLfloat) j / 8.0f;
            p[5] = (GLfloat) i / (GLfloat) LSN;
            p[6] = (GLfloat) j / (GLfloat) LSN;
        }
    ip = ls_i;
    for (j = 0; j < LSN; j++)
        for (i = 0; i < LSN; i++)
        {
            GLushort a = (GLushort) (j * LSV + i);
            GLushort b = (GLushort) (a + 1);
            GLushort c = (GLushort) (a + LSV);
            GLushort d = (GLushort) (c + 1);

            *ip++ = a; *ip++ = c; *ip++ = b;
            *ip++ = b; *ip++ = c; *ip++ = d;
        }

    glActiveTextureARB(GL_TEXTURE0_ARB);
    t0 = RgbaTex(255, 0, 0);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    t1 = RgbaTex(255, 255, 255);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glActiveTextureARB(GL_TEXTURE0_ARB);

    glVertexPointer(3, GL_FLOAT, 28, ls_v);
    glEnableClientState(GL_VERTEX_ARRAY);
    glClientActiveTextureARB(GL_TEXTURE0_ARB);
    glTexCoordPointer(2, GL_FLOAT, 28, ls_v + 3);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTextureARB(GL_TEXTURE1_ARB);
    glTexCoordPointer(2, GL_FLOAT, 28, ls_v + 5);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTextureARB(GL_TEXTURE0_ARB);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glActiveTextureARB(GL_TEXTURE0_ARB);
    glBindTexture(GL_TEXTURE_2D, t0);
    glEnable(GL_TEXTURE_2D);
    LsDraw(1, 0, 0, "lscape: 1 unit, unlocked");
    LsDraw(1, 1, 0, "lscape: 1 unit, locked 1089");
    glActiveTextureARB(GL_TEXTURE1_ARB);
    glBindTexture(GL_TEXTURE_2D, t1);
    glEnable(GL_TEXTURE_2D);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    LsDraw(2, 0, 0, "lscape: 2 units, unlocked");
    LsDraw(2, 1, 0, "lscape: 2 units, locked 1089");
    LsDraw(2, 1, 1, "lscape: 2 units, locked, Landscape's sequence");
    LsDraw(1, 1, 1, "lscape: 1 unit, locked, Landscape's sequence");

    /* wireframe, one unit (unit 1 is off after the call above) */
    glDisable(GL_DEPTH_TEST);
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    LsWire(ls_i, LSN * LSN * 6, 0, LSV * LSV, 100, S, "wide lock, rows of run 2");
    LsWire(ls_i, LSN * LSN * 6, 0, LSV * LSV, 0, 60, "wide lock, rows of run 1");
    /* rows 2..20 of cells use vertices of rows 2..21: a narrow lock from row 2 */
    LsWire(ls_i + 2 * LSN * 6, 19 * LSN * 6, 2 * LSV, 20 * LSV, 8, 84, "narrow lock from 66");
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    glActiveTextureARB(GL_TEXTURE1_ARB);
    glDisable(GL_TEXTURE_2D);
    glClientActiveTextureARB(GL_TEXTURE1_ARB);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTextureARB(GL_TEXTURE0_ARB);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDisable(GL_TEXTURE_2D);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDeleteTextures(1, &t0);
    glDeleteTextures(1, &t1);
}

/* --- cache ------------------------------------------------------------------------ */

static void CacheCase(void)
{
    LONG x, y, bad, i;

    Reset();
    for (i = 0; i < 3; i++)
    {
        /* the CPU paints the canvas grey (cached lines), then GL clears it blue */
        SetAPen(&rp, 0);
        p96RectFill(&rp, 0, 0, S - 1, S - 1, 0x808080);
        for (y = 0; y < S; y += 4)
            for (x = 0; x < S; x += 16)
                (void) ReadRGB(&rp, x, y);        /* and reads it, so the lines are in the cache */
        glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        Show();
        bad = 0;
        for (y = 2; y < S; y += 4)
            for (x = 2; x < S; x += 4)
                if (!PixelIs(&rp, x, y, 0.0f, 0.0f, 1.0f, NULL))
                    bad++;
        WantInt("cache: CPU-painted canvas, GL clear: pixels not blue", bad, 0);
    }
}

/* --- solo cases: contexts of their own -------------------------------------------- */

static LONG SubmitTasks(void)
{
    struct Node *n;
    LONG count;

    count = 0;
    Forbid();
    for (n = SysBase->TaskWait.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ)
        if (n->ln_Name != NULL && strcmp(n->ln_Name, "MiniGL submit") == 0)
            count++;
    for (n = SysBase->TaskReady.lh_Head; n->ln_Succ != NULL; n = n->ln_Succ)
        if (n->ln_Name != NULL && strcmp(n->ln_Name, "MiniGL submit") == 0)
            count++;
    Permit();
    return count;
}

static LONG SigsUsed(void)
{
    ULONG m;
    LONG n;

    m = FindTask(NULL)->tc_SigAlloc;
    for (n = 0; m != 0; m >>= 1)
        n += (LONG) (m & 1);
    return n;
}

static void CtxLeakCase(void)
{
    struct BitMap *b2;
    LONG a0, a1, s0, s1, k0, k1, i;
    GLuint t;

    a0 = (LONG) AvailMem(MEMF_ANY);
    s0 = SigsUsed();
    k0 = SubmitTasks();
    for (i = 0; i < rounds; i++)
    {
        b2 = AllocBitMap(S, S, 32, BMF_MINPLANES, scr->RastPort.BitMap);
        if (b2 == NULL)
            break;
        if (!mglCreateContextFromBitMap(b2))
        {
            Printf("ctxleak: round %ld: no context\n", i);
            FreeBitMap(b2);
            break;
        }
        Reset();
        t = GrayTex(200);
        glEnable(GL_TEXTURE_2D);
        Begin();
        TexQuad();
        mglSwitchDisplay();
        glDeleteTextures(1, &t);
        mglDeleteContext();
        FreeBitMap(b2);
    }
    a1 = (LONG) AvailMem(MEMF_ANY);
    s1 = SigsUsed();
    k1 = SubmitTasks();
    Note("ctxleak: rounds", i);
    WantInt("ctxleak: rounds completed", i, rounds);
    WantBelow("ctxleak: bytes lost over all rounds", a0 - a1, 4096);
    WantInt("ctxleak: signals of this task gained", s1 - s0, 0);
    WantInt("ctxleak: 'MiniGL submit' tasks left", k1 - k0, 0);
}

/* the canvas in fast RAM (P96 BMF_USERPRIVATE): CPU-cacheable on Emu68 */
static void CacheFastCase(void)
{
    struct BitMap *b2;
    struct RastPort r2;
    LONG x, y, bad, i;

    b2 = p96AllocBitMap(S, S, 32, BMF_USERPRIVATE | BMF_CLEAR, NULL, RGBFB_B8G8R8A8);
    if (b2 == NULL)
    {
        Printf("SKIP cachefast: no fast-RAM bitmap\n");
        return;
    }
    InitRastPort(&r2);
    r2.BitMap = b2;
    if (!mglCreateContextFromBitMap(b2))
    {
        Printf("SKIP cachefast: no context on a fast-RAM bitmap\n");
        p96FreeBitMap(b2);
        return;
    }
    Reset();
    for (i = 0; i < 3; i++)
    {
        p96RectFill(&r2, 0, 0, S - 1, S - 1, 0x808080);
        for (y = 0; y < S; y += 4)
            for (x = 0; x < S; x += 16)
                (void) ReadRGB(&r2, x, y);
        glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        mglSwitchDisplay();
        bad = 0;
        for (y = 2; y < S; y += 4)
            for (x = 2; x < S; x += 4)
                if (!PixelIs(&r2, x, y, 0.0f, 0.0f, 1.0f, NULL))
                    bad++;
        WantInt("cachefast: fast-RAM canvas, GL clear: pixels not blue", bad, 0);
    }
    mglDeleteContext();
    p96FreeBitMap(b2);
}

/* the CPU writes and reads the canvas memory ITSELF (inside a CGX lock), as a
 * host that composites a GL frame does -- no P96 call that might flush */
static LONG DirectNotBlue(struct BitMap *b, ULONG fill)
{
    struct RenderInfo ri;
    ULONG base, bprow;
    LONG lock;
    LONG x, y, bad;
    volatile ULONG *row;

    bad = 0;
    lock = p96LockBitMap(b, (UBYTE *) &ri, sizeof(ri));
    if (lock == 0)
        return -1;
    base = (ULONG) ri.Memory;
    bprow = (ULONG) (UWORD) ri.BytesPerRow;
    for (y = 0; y < S; y++)
    {
        row = (volatile ULONG *) (base + (ULONG) y * bprow);
        for (x = 0; x < S; x++)
        {
            if (fill != 0)
                row[x] = fill;
            else if ((row[x] & 0xffffff00UL) != 0xff000000UL)   /* B,G,R,A: blue first */
                bad++;
        }
    }
    p96UnlockBitMap(b, lock);
    return bad;
}

static void CacheDirectCase(void)
{
    struct BitMap *b2;
    LONG i, bad;

    b2 = p96AllocBitMap(S, S, 32, BMF_USERPRIVATE | BMF_CLEAR, NULL, RGBFB_B8G8R8A8);
    if (b2 == NULL || !mglCreateContextFromBitMap(b2))
    {
        Printf("SKIP cachedirect: no fast-RAM bitmap or context\n");
        if (b2 != NULL)
            p96FreeBitMap(b2);
        return;
    }
    Reset();
    for (i = 0; i < 3; i++)
    {
        (void) DirectNotBlue(b2, 0x808080ffUL);   /* grey, written by the CPU */
        (void) DirectNotBlue(b2, 0);              /* and read: the lines are cached now */
        glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        mglSwitchDisplay();
        bad = DirectNotBlue(b2, 0);
        WantInt("cachedirect: CPU reads of the GL frame not blue", bad, 0);
    }
    mglDeleteContext();
    p96FreeBitMap(b2);
}

/* window contexts: an adopted window, grown; and a GimmeZeroZero one */
static BOOL WinPixel(struct Window *w, LONG x, LONG y, float r, float g, float b)
{
    return PixelIs(w->RPort, x, y, r, g, b, NULL);
}

static void WindowCase(void)
{
    struct Window *w;
    LONG ix, iy;
    BOOL ok;

    w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG) scr, WA_Left, 300, WA_Top, 60,
                       WA_InnerWidth, S, WA_InnerHeight, S, WA_Title, (ULONG) "P3D window",
                       WA_DragBar, TRUE, WA_SizeGadget, TRUE, WA_MaxWidth, 600, WA_MaxHeight, 500,
                       TAG_DONE);
    if (w == NULL)
        return;
    if (!mglCreateContextFromWindow(w))
    {
        Printf("SKIP window: no context\n");
        CloseWindow(w);
        return;
    }
    Reset();
    glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    mglSwitchDisplay();
    ix = w->BorderLeft;
    iy = w->BorderTop;
    ok = WinPixel(w, ix + 64, iy + 64, 1.0f, 0.0f, 0.0f);
    Count(ok);
    Printf("%s window: frame inside the window\n", (LONG) (ok ? "PASS" : "FAIL"));

    /* grown by 64 x 64; the context stays 128 x 128 */
    ChangeWindowBox(w, w->LeftEdge, w->TopEdge, w->Width + 64, w->Height + 64);
    Delay(25);
    SetAPen(w->RPort, 0);
    RectFill(w->RPort, ix, iy, w->Width - w->BorderRight - 1, w->Height - w->BorderBottom - 1);
    {
        ULONG bg = ReadRGB(w->RPort, ix + 160, iy + 160);

        glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        mglSwitchDisplay();
        ok = WinPixel(w, ix + 64, iy + 64, 0.0f, 1.0f, 0.0f);
        Count(ok);
        Printf("%s window grown: the frame drawn\n", (LONG) (ok ? "PASS" : "FAIL"));
        ok = (BOOL) (ReadRGB(w->RPort, ix + 160, iy + 160) == bg);
        Count(ok);
        Printf("%s window grown: beyond the frame untouched (no read past the bitmap)\n",
               (LONG) (ok ? "PASS" : "FAIL"));
    }
    mglDeleteContext();
    CloseWindow(w);

    /* GimmeZeroZero: its RastPort is the inner area */
    w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG) scr, WA_Left, 300, WA_Top, 60,
                       WA_InnerWidth, S, WA_InnerHeight, S, WA_Title, (ULONG) "P3D GZZ",
                       WA_DragBar, TRUE, WA_GimmeZeroZero, TRUE, TAG_DONE);
    if (w == NULL)
        return;
    if (!mglCreateContextFromWindow(w))
    {
        Printf("SKIP window gzz: no context\n");
        CloseWindow(w);
        return;
    }
    Reset();
    glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    mglSwitchDisplay();
    ok = WinPixel(w, 1, 1, 0.0f, 0.0f, 1.0f);
    Count(ok);
    Printf("%s window gzz: the frame's top-left corner at the inner (1,1)\n", (LONG) (ok ? "PASS" : "FAIL"));
    ok = WinPixel(w, S - 2, S - 2, 0.0f, 0.0f, 1.0f);
    Count(ok);
    Printf("%s window gzz: the frame's bottom-right corner at the inner (126,126)\n", (LONG) (ok ? "PASS" : "FAIL"));
    mglDeleteContext();
    CloseWindow(w);
}

/* keep: 0 = a refusal is fine, else orange; 1 = must give a context (the
 * alpha-first layouts: drawn in the old B,G,R,A order, colours noted only) */
static void BmFmtOne(RGBFTYPE fmt, ULONG depth, const char *name, BOOL keep)
{
    struct BitMap *b2;
    struct RastPort r2;
    char what[72];
    LONG got[3];
    BOOL ok;

    b2 = p96AllocBitMap(S, S, depth, BMF_CLEAR, NULL, fmt);
    strcpy(what, "bmfmt: ");
    strcat(what, name);
    if (b2 == NULL)
    {
        Printf("SKIP %-52s (no such bitmap)\n", (LONG) what);
        return;
    }
    InitRastPort(&r2);
    r2.BitMap = b2;
    if (!mglCreateContextFromBitMap(b2))
    {
        strcat(what, keep ? ": refused" : ": refused (fine)");
        Count(!keep);
        Printf("%s %s\n", (LONG) (keep ? "FAIL" : "PASS"), (LONG) what);
        p96FreeBitMap(b2);
        return;
    }
    Reset();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glColor4f(1.0f, 0.5f, 0.0f, 1.0f);
    glBegin(GL_QUADS);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glVertex3f(128.0f, 128.0f, 0.0f);
    glVertex3f(128.0f, 0.0f, 0.0f);
    glEnd();
    mglSwitchDisplay();
    if (depth == 16)
        tol = 12;
    ok = PixelIs(&r2, 64, 64, 1.0f, 0.5f, 0.0f, got);
    tol = 6;
    if (keep)
    {
        strcat(what, ": context made, colours as before");
        Count(TRUE);
        Printf("PASS %-52s got %3ld %3ld %3ld\n", (LONG) what, got[0], got[1], got[2]);
        mglDeleteContext();
        p96FreeBitMap(b2);
        return;
    }
    strcat(what, ": orange");
    Count(ok);
    Printf("%s %-52s got %3ld %3ld %3ld  want 255 128 0\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what,
           got[0], got[1], got[2]);
    {
        GLubyte px[4] = { 0, 0, 0, 0 };

        glReadPixels(64, 64, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        ok = (BOOL) (Diff(px[0], 255) <= 12 && Diff(px[1], 128) <= 12 && Diff(px[2], 0) <= 12);
        strcpy(what, "bmfmt: ");
        strcat(what, name);
        strcat(what, ": glReadPixels orange");
        Count(ok);
        Printf("%s %-52s got %3ld %3ld %3ld  want 255 128 0\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what,
               (LONG) px[0], (LONG) px[1], (LONG) px[2]);
    }
    mglDeleteContext();
    p96FreeBitMap(b2);
}

static void BmFmtCase(void)
{
    BmFmtOne(RGBFB_B8G8R8A8, 32, "B8G8R8A8", FALSE);
    BmFmtOne(RGBFB_R8G8B8A8, 32, "R8G8B8A8", FALSE);
    BmFmtOne(RGBFB_A8R8G8B8, 32, "A8R8G8B8", TRUE);
    BmFmtOne(RGBFB_A8B8G8R8, 32, "A8B8G8R8", TRUE);
    BmFmtOne(RGBFB_R5G6B5PC, 16, "R5G6B5PC", FALSE);
    BmFmtOne(RGBFB_B5G6R5PC, 16, "B5G6R5PC", FALSE);
    BmFmtOne(RGBFB_R5G6B5, 16, "R5G6B5 (big-endian)", FALSE);
}

static void MultiCase(void)
{
    struct BitMap *b2;
    GLcontext second;

    b2 = AllocBitMap(S, S, 32, BMF_MINPLANES, scr->RastPort.BitMap);
    if (b2 == NULL)
        return;
    second = (GLcontext) MiniGLDispatch->MGLCreateContextFromBitMap(b2);
    Note("multi: second context while one exists (0 = refused)", (LONG) (second != NULL));
    Count(TRUE);
    Printf("PASS multi: the library survived a second create\n");
    if (second != NULL)
        MiniGLDispatch->MGLDeleteContext(second);
    FreeBitMap(b2);
}

/* --- two programs (run on a FIXED shell only) ------------------------------------ */

/* R: keeps the main context and draws ~12 s of frames, checking each one */
static void HolderCase(void)
{
    LONG i, bad;

    bad = 0;
    for (i = 0; i < 120; i++)
    {
        float c = (i & 1) ? 1.0f : 0.0f;

        if ((*MiniGLDispatch->currentContext) == NULL)
        {
            Printf("holder: frame %ld: the current context is GONE\n", i);
            bad++;
            break;
        }
        glClearColor(c, 0.0f, 1.0f - c, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glBegin(GL_TRIANGLES);
        glVertex3f(96.0f, 96.0f, 0.0f);
        glVertex3f(96.0f, 128.0f, 0.0f);
        glVertex3f(128.0f, 96.0f, 0.0f);
        glEnd();
        Show();
        if (!PixelIs(&rp, 64, 64, c, 0.0f, 1.0f - c, NULL) || !PixelIs(&rp, 100, 100, 1.0f, 1.0f, 1.0f, NULL))
            bad++;
        Delay(5);
    }
    Note("holder: frames drawn", i);
    WantInt("holder: frames wrong while another program meddled", bad, 0);
}

/* R: a second program WITH its own context, drawing while the holder draws
 * (several contexts): green/yellow frames on its own bitmap, ~8 s */
static void DuoCase(void)
{
    struct BitMap *b2;
    struct RastPort r2;
    LONG i, bad;

    b2 = AllocBitMap(S, S, 32, BMF_MINPLANES, scr->RastPort.BitMap);
    if (b2 == NULL)
        return;
    InitRastPort(&r2);
    r2.BitMap = b2;
    if (!mglCreateContextFromBitMap(b2))
    {
        WantInt("duo: a context of its own", 0, 1);
        FreeBitMap(b2);
        return;
    }
    WantInt("duo: a context of its own", 1, 1);
    Reset();
    bad = 0;
    for (i = 0; i < 80; i++)
    {
        float c = (i & 1) ? 1.0f : 0.0f;

        glClearColor(c, 1.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
        glBegin(GL_TRIANGLES);
        glVertex3f(0.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, 32.0f, 0.0f);
        glVertex3f(32.0f, 0.0f, 0.0f);
        glEnd();
        mglSwitchDisplay();
        if (!PixelIs(&r2, 64, 64, c, 1.0f, 0.0f, NULL) || !PixelIs(&r2, 4, 4, 0.0f, 0.0f, 1.0f, NULL))
            bad++;
        Delay(5);
    }
    Note("duo: frames drawn", i);
    WantInt("duo: its own frames wrong while the holder drew", bad, 0);
    mglDeleteContext();
    FreeBitMap(b2);
}

/* R: a second program WITH its own context (run with "holder"): each frame a
 * GL_FLAT triangle, a pause in which the holder's draws switch the library to
 * its context, then a smooth red-to-blue quad in the SAME frame. The flat
 * shade flags this context left set must not survive the switch back: the
 * quad's middle is purple, not its provoking vertex's blue. ~10 s */
static void FlatDuoCase(void)
{
    struct BitMap *b2;
    struct RastPort r2;
    LONG i, bad;

    b2 = AllocBitMap(S, S, 32, BMF_MINPLANES, scr->RastPort.BitMap);
    if (b2 == NULL)
        return;
    InitRastPort(&r2);
    r2.BitMap = b2;
    if (!mglCreateContextFromBitMap(b2))
    {
        WantInt("flatduo: a context of its own", 0, 1);
        FreeBitMap(b2);
        return;
    }
    WantInt("flatduo: a context of its own", 1, 1);
    Reset();
    bad = 0;
    for (i = 0; i < 80; i++)
    {
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glShadeModel(GL_FLAT);
        glBegin(GL_TRIANGLES);
        glColor3f(1.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, 0.0f, 0.0f);
        glColor3f(0.0f, 1.0f, 0.0f);
        glVertex3f(0.0f, 32.0f, 0.0f);
        glColor3f(0.0f, 1.0f, 1.0f);
        glVertex3f(32.0f, 0.0f, 0.0f);
        glEnd();
        Delay(3);   /* the holder draws: two switches */
        glShadeModel(GL_SMOOTH);
        glBegin(GL_QUADS);
        glColor3f(1.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, 64.0f, 0.0f);
        glColor3f(0.0f, 0.0f, 1.0f);
        glVertex3f(128.0f, 64.0f, 0.0f);
        glColor3f(0.0f, 0.0f, 1.0f);
        glVertex3f(128.0f, 128.0f, 0.0f);
        glColor3f(1.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, 128.0f, 0.0f);
        glEnd();
        mglSwitchDisplay();
        if (!PixelIs(&r2, 8, 8, 0.0f, 1.0f, 1.0f, NULL) || !PixelIs(&r2, 64, 96, 0.5f, 0.0f, 0.5f, NULL))
        {
            if (bad == 0)
            {
                LONG got[3];

                PixelIs(&r2, 64, 96, 0.5f, 0.0f, 0.5f, got);
                Printf("flatduo: frame %ld: the quad's middle %ld %ld %ld\n", i, got[0], got[1], got[2]);
            }
            bad++;
        }
        Delay(2);
    }
    Note("flatduo: frames drawn", i);
    WantInt("flatduo: frames whose smooth quad came out flat", bad, 0);
    mglDeleteContext();
    FreeBitMap(b2);
}

/* R: another program: may not make a context, may not delete the holder's,
 * and its open/close must not clear the holder's pointer */
static void IntruderCase(void)
{
    struct BitMap *b2;
    GLcontext mine;
    GLcontext before;

    b2 = AllocBitMap(S, S, 32, BMF_MINPLANES, scr->RastPort.BitMap);
    if (b2 == NULL)
        return;
    before = (*MiniGLDispatch->currentContext);
    mine = (GLcontext) mglCreateContextFromBitMap(b2);
    Note("intruder: the holder's context seen (1 = yes)", (LONG) (before != NULL));
    WantInt("intruder: a second context refused", (LONG) (mine == NULL), 1);
    if (mine != NULL)
        mglDeleteContext();
    else
    {
        mglDeleteContext();                       /* would delete the holder's */
        WantInt("intruder: the holder's pointer back after a refused delete",
                (LONG) ((*MiniGLDispatch->currentContext) == before), 1);
    }
    FreeBitMap(b2);
}

/* R: the panning flip (fullscreen, 2 buffers, ENV MGLPanFlip=1): the program
 * reads both halves of its own screen after each present */
static void PanCase(void)
{
    struct Window *w;
    struct RastPort *srp;
    LONG i;
    static const float col[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 } };

    mglChooseNumberOfBuffers(2);
    if (!mglCreateContext(0, 0, 640, 480))
    {
        WantInt("pan: a fullscreen context", 0, 1);
        return;
    }
    w = (struct Window *) mglGetWindowHandle();
    Printf("pan: window %lx screen %ld x %ld\n", (ULONG) w, w ? (LONG) w->WScreen->Width : 0L,
           w ? (LONG) w->WScreen->Height : 0L);
    if (w == NULL)
    {
        mglDeleteContext();
        return;
    }
    srp = &w->WScreen->RastPort;
    for (i = 0; i < 6; i++)
    {
        glClearColor(col[i & 3][0], col[i & 3][1], col[i & 3][2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        mglSwitchDisplay();
        Printf("pan: frame %ld (r %ld g %ld b %ld): top %06lx bottom %06lx, RyOffset %ld\n", i,
               (LONG) (col[i & 3][0] * 255), (LONG) (col[i & 3][1] * 255), (LONG) (col[i & 3][2] * 255),
               ReadRGB(srp, 100, 100), ReadRGB(srp, 100, 580),
               (LONG) w->WScreen->ViewPort.RasInfo->RyOffset);
    }
    mglDeleteContext();
}

/* --- panfix: the panning flip's review fixes (2026-12-03) --------------------------- */

/* panfix (R; with ENV:MGLPanFlip=1 on a card without a blank interrupt): a
 * fullscreen 640 x 480 context asking for two buffers. A frame that does not
 * clear keeps what the CPU drew into it through mglLockBack; it continues the
 * frame last shown; a frame read back before its swap is shown; the mouse
 * reaches the program in GL's coordinates (y up from the frame's bottom, not
 * the double-height screen's). Pixels are read from the half on display
 * (RasInfo->RyOffset). */
static LONG s_pm_x, s_pm_y, s_pm_seen, s_pm_idle;
static struct Screen *s_pm_scr;
static struct MsgPort *s_pm_port;
static struct IOStdReq *s_pm_io;

static void PanMouse(GLint x, GLint y, GLbitfield buttons)
{
    (void) buttons;
    s_pm_x = (LONG) x;
    s_pm_y = (LONG) y;
    s_pm_seen++;
}

/* The pointer to (x, y) on the GL screen, through input.device */
static void PanPointerTo(WORD x, WORD y)
{
    struct InputEvent ie;
    struct IEPointerPixel pp;

    memset(&ie, 0, sizeof(ie));
    pp.iepp_Screen = s_pm_scr;
    pp.iepp_Position.X = x;
    pp.iepp_Position.Y = y;
    ie.ie_Class = IECLASS_NEWPOINTERPOS;
    ie.ie_SubClass = IESUBCLASS_PIXEL;
    ie.ie_EventAddress = (APTR) &pp;
    s_pm_io->io_Command = IND_WRITEEVENT;
    s_pm_io->io_Data = (APTR) &ie;
    s_pm_io->io_Length = sizeof(ie);
    DoIO((struct IORequest *) s_pm_io);
}

static void PanIdle(void)
{
    s_pm_idle++;
    if (s_pm_idle == 3)
        PanPointerTo(40, 60);
    if (s_pm_idle == 6)
    {
        s_pm_seen = 0;
        PanPointerTo(50, 100);
    }
    glClearColor(0.0f, 0.0f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    mglSwitchDisplay();
    Delay(2);
    if ((s_pm_idle > 6 && s_pm_seen > 0 && s_pm_x == 50) || s_pm_idle > 60)
        mglExit();
}

static ULONG PanShown(struct Screen *sc, LONG x, LONG y)
{
    return ReadRGB(&sc->RastPort, x, y + (LONG) sc->ViewPort.RasInfo->RyOffset);
}

static void WantShown(struct Screen *sc, const char *what, LONG x, LONG y, ULONG rgb)
{
    ULONG got = PanShown(sc, x, y);
    BOOL ok;

    ok = (BOOL) (Diff((LONG) ((got >> 16) & 0xff), (LONG) ((rgb >> 16) & 0xff)) <= tol
                 && Diff((LONG) ((got >> 8) & 0xff), (LONG) ((rgb >> 8) & 0xff)) <= tol
                 && Diff((LONG) (got & 0xff), (LONG) (rgb & 0xff)) <= tol);
    Count(ok);
    Printf("%s %-52s got %06lx, want %06lx\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what, got, rgb);
}

static void PanOrtho(void)
{
    glViewport(0, 0, 640, 480);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, 640.0, 480.0, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static void PanQuad(GLfloat x, GLfloat y, GLfloat r, GLfloat g, GLfloat b)
{
    glColor4f(r, g, b, 1.0f);
    glBegin(GL_QUADS);
    glVertex3f(x, y, 0.0f);
    glVertex3f(x + 40.0f, y, 0.0f);
    glVertex3f(x + 40.0f, y + 40.0f, 0.0f);
    glVertex3f(x, y + 40.0f, 0.0f);
    glEnd();
}

static void PanFixCase(void)
{
    struct Window *w;
    struct Screen *sc;
    MGLLockInfo li;
    GLubyte px[4 * 4 * 4];
    UBYTE *row;
    LONG x, y, ry0, ry1, ry2;

    mglChooseNumberOfBuffers(2);
    if (!mglCreateContext(0, 0, 640, 480))
    {
        WantInt("panfix: a fullscreen context", 0, 1);
        return;
    }
    w = (struct Window *) mglGetWindowHandle();
    if (w == NULL)
    {
        WantInt("panfix: its window", 0, 1);
        mglDeleteContext();
        return;
    }
    sc = w->WScreen;
    Printf("panfix: screen %ld x %ld (the panning flip: 640 x 960)\n", (LONG) sc->Width, (LONG) sc->Height);
    WantInt("panfix: the panning flip's double-height screen", (LONG) sc->Height, 960);
    Reset();
    PanOrtho();

    /* 1: CPU drawing (mglLockBack) in a frame that does not clear is kept */
    glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    mglSwitchDisplay();
    ry0 = (LONG) sc->ViewPort.RasInfo->RyOffset;
    if (mglLockBack(&li))
    {
        for (y = 100; y < 116; y++)
        {
            row = (UBYTE *) li.base_address + y * li.pitch;
            for (x = 100; x < 116; x++)
                ((ULONG *) row)[x] = 0xFFFFFFFFUL;
        }
        mglUnlockDisplay();
        PanQuad(300.0f, 100.0f, 0.0f, 0.0f, 1.0f);
        mglSwitchDisplay();
        ry1 = (LONG) sc->ViewPort.RasInfo->RyOffset;
        WantInt("panfix: the swap after mglLockBack panned", (LONG) (ry1 != ry0), 1);
        WantShown(sc, "panfix: CPU drawing kept under GL drawing (white)", 108, 108, 0xffffff);
        WantShown(sc, "panfix: the GL quad drawn after it (blue)", 320, 120, 0x0000ff);
        WantShown(sc, "panfix: the frame before continued (red)", 50, 50, 0xff0000);
    }
    else
        WantInt("panfix: mglLockBack", 0, 1);

    /* 2: a frame that does not clear continues the frame last shown */
    glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    PanQuad(400.0f, 300.0f, 1.0f, 1.0f, 1.0f);
    mglSwitchDisplay();
    PanQuad(500.0f, 300.0f, 1.0f, 0.0f, 1.0f);
    mglSwitchDisplay();
    WantShown(sc, "panfix: no clear: the last frame's quad (white)", 420, 320, 0xffffff);
    WantShown(sc, "panfix: ... and this frame's (magenta)", 520, 320, 0xff00ff);
    WantShown(sc, "panfix: ... on the last frame's clear (green)", 50, 50, 0x00ff00);

    /* 3: a frame read back before its swap is shown */
    glClearColor(0.0f, 1.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    PanQuad(200.0f, 200.0f, 1.0f, 1.0f, 0.0f);
    glReadPixels(220, 480 - 220, 2, 2, GL_RGBA, GL_UNSIGNED_BYTE, px);
    WantInt("panfix: glReadPixels before the swap: this frame (yellow)",
            (LONG) (px[0] > 240 && px[1] > 240 && px[2] < 16), 1);
    ry1 = (LONG) sc->ViewPort.RasInfo->RyOffset;
    mglSwitchDisplay();
    ry2 = (LONG) sc->ViewPort.RasInfo->RyOffset;
    WantInt("panfix: the swap after a readback panned", (LONG) (ry2 != ry1), 1);
    WantShown(sc, "panfix: the frame read back is shown (cyan)", 50, 50, 0x00ffff);
    WantShown(sc, "panfix: ... with its quad (yellow)", 220, 220, 0xffff00);

    /* 4: the mouse in GL coordinates: (50, 100) from the top is y 379 */
    s_pm_scr = sc;
    s_pm_port = CreateMsgPort();
    s_pm_io = s_pm_port ? (struct IOStdReq *) CreateIORequest(s_pm_port, sizeof(struct IOStdReq)) : NULL;
    if (s_pm_io != NULL && OpenDevice((STRPTR) "input.device", 0, (struct IORequest *) s_pm_io, 0) == 0)
    {
        s_pm_seen = 0;
        s_pm_idle = 0;
        s_pm_x = s_pm_y = -1;
        mglMouseFunc(PanMouse);
        mglIdleFunc(PanIdle);
        mglMainLoop();
        mglMouseFunc(NULL);
        mglIdleFunc(NULL);
        Printf("panfix: mouse events %ld, last (%ld, %ld), %ld idle calls\n", s_pm_seen, s_pm_x, s_pm_y, s_pm_idle);
        WantInt("panfix: mouse x (pointer at x 50)", s_pm_x, 50);
        WantInt("panfix: mouse y (pointer 100 rows from the top)", s_pm_y, 480 - 1 - 100);
        CloseDevice((struct IORequest *) s_pm_io);
    }
    else
        WantInt("panfix: input.device", 0, 1);
    if (s_pm_io != NULL)
        DeleteIORequest((struct IORequest *) s_pm_io);
    if (s_pm_port != NULL)
        DeleteMsgPort(s_pm_port);
    s_pm_io = NULL;
    s_pm_port = NULL;
    mglDeleteContext();
}

/* R: a fullscreen context (single-buffered, the default: its render runs on
 * after mglSwitchDisplay) drawing 150 frames, ~10 s. Run beside "holder":
 * with two contexts the other program's present must not overlap this one's
 * render. Reports the frames and the GL error at the end. */
static void FullCase(void)
{
    LONG i;
    GLenum err;

    if (!mglCreateContext(0, 0, 640, 480))
    {
        WantInt("full: a fullscreen context", 0, 1);
        return;
    }
    Reset();
    glViewport(0, 0, 640, 480);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, 640.0, 480.0, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    for (i = 0; i < 150; i++)
    {
        float c = (float)(i % 3) * 0.5f;

        glClearColor(c, 0.2f, 1.0f - c, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glBegin(GL_TRIANGLES);
        glVertex3f(100.0f + (GLfloat)(i * 2), 100.0f, 0.0f);
        glVertex3f(100.0f + (GLfloat)(i * 2), 380.0f, 0.0f);
        glVertex3f(400.0f + (GLfloat)(i * 2), 240.0f, 0.0f);
        glEnd();
        mglSwitchDisplay();
        Delay(3);
    }
    err = glGetError();
    Note("full: frames drawn", i);
    WantInt("full: GL error after the frames", (LONG)err, GL_NO_ERROR);
    mglDeleteContext();
}

/* R: mglMainLoop in a window context of its own, its idle callback drawing
 * 150 frames and then calling mglExit. Run beside "holder": the loop must not
 * hold the library for its whole run (the holder would stall), and its own
 * flushes must not overlap the holder's calls. */
static LONG s_loop_frames;

static void LoopIdle(void)
{
    float c = (float)(s_loop_frames % 2);

    glClearColor(c, 0.5f, 1.0f - c, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    mglSwitchDisplay();
    Delay(3);
    if (++s_loop_frames >= 150)
        mglExit();
}

static void LoopCase(void)
{
    GLenum err;

    mglChooseWindowMode(GL_TRUE);
    if (!mglCreateContext(20, 20, 160, 120))
    {
        WantInt("loop: a window context", 0, 1);
        return;
    }
    s_loop_frames = 0;
    mglIdleFunc(LoopIdle);
    mglMainLoop();
    err = glGetError();
    Note("loop: frames drawn by the idle callback", s_loop_frames);
    WantInt("loop: frames", s_loop_frames, 150);
    WantInt("loop: GL error after the loop", (LONG)err, GL_NO_ERROR);
    mglDeleteContext();
}

/* swapset / swapcheck (run one after the other, the library held between
 * them): swapset turns GL_UNPACK_SWAP_BYTES on and leaves; swapcheck, a
 * program that never touches it, uploads a big-endian 16-bit luminance
 * 0x8000 and must read 0.5. A library that keeps the setting for the library
 * instead of the context hands swapcheck 0x0080 (black). */
static void SwapSetCase(void)
{
    glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_TRUE);
    WantInt("swapset: GL_UNPACK_SWAP_BYTES set, GL error", (LONG)glGetError(), GL_NO_ERROR);
}

static void SwapCheckCase(void)
{
    static GLubyte be[4 * 4 * 2];
    GLuint t;
    int i;

    Reset();
    for (i = 0; i < 16; i++)
    {
        be[i * 2 + 0] = 0x80;   /* 0x8000 big-endian: 0.5 */
        be[i * 2 + 1] = 0x00;
    }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, 4, 4, 0, GL_LUMINANCE, GL_UNSIGNED_SHORT, be);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    Begin();
    TexQuad();
    Show();
    Want("swapcheck: BE 16-bit luminance, swap never set = 0.5", 64, 64, 0.5f, 0.5f, 0.5f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t);
}

/* xdelete / xdeletew: a fullscreen (or window) context, drawn in this task,
 * is deleted from ANOTHER process -- the submit task belongs to this task, so
 * the delete must not wait for it. Then a new context of the same kind is
 * made, drawn and deleted normally, to show the library still works. A delete
 * that hangs is reported after ten seconds (the other process stays stuck). */
static struct Task *s_xd_main;
static GLcontext s_xd_ctx;
static volatile LONG s_xd_done;

static void XDeleteEntry(void)
{
    MiniGLDispatch->MGLDeleteContext(s_xd_ctx);
    Forbid();               /* the flag and the signal before this process ends */
    s_xd_done = 1;
    Signal(s_xd_main, SIGBREAKF_CTRL_F);
}

static BOOL XMake(BOOL window)
{
    if (window)
        mglChooseWindowMode(GL_TRUE);
    return (BOOL)(mglCreateContext(window ? 40 : 0, window ? 40 : 0, window ? 320 : 640,
                                   window ? 240 : 480) != NULL);
}

static void XFrames(int n)
{
    int i;

    Reset();
    glViewport(0, 0, 320, 240);
    for (i = 0; i < n; i++)
    {
        glClearColor((float)(i & 1), 0.3f, 0.6f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        mglSwitchDisplay();
        Delay(2);
    }
}

static void XDeleteCase(BOOL window)
{
    const char *kind = window ? "xdeletew" : "xdelete";
    char what[72];
    int i;

    if (!XMake(window))
    {
        strcpy(what, kind);
        strcat(what, ": a context");
        WantInt(what, 0, 1);
        return;
    }
    XFrames(10);
    s_xd_main = FindTask(NULL);
    s_xd_ctx = *MiniGLDispatch->currentContext;
    s_xd_done = 0;
    SetSignal(0, SIGBREAKF_CTRL_F);
    if (CreateNewProcTags(NP_Entry, (ULONG)XDeleteEntry, NP_Name, (ULONG)"P3DTest xdelete",
                          NP_StackSize, 16384, TAG_DONE) == NULL)
    {
        Printf("%s: no process\n", (LONG)kind);
        return;
    }
    for (i = 0; i < 500 && !s_xd_done; i++)
        Delay(1);
    strcpy(what, kind);
    strcat(what, ": delete from another process returned");
    WantInt(what, (LONG)s_xd_done, 1);
    if (!s_xd_done)
        return;             /* hung: leave the rest alone */
    SetSignal(0, SIGBREAKF_CTRL_F);
    *MiniGLDispatch->currentContext = (GLcontext)0;   /* the inline would have */

    if (!XMake(window))
    {
        strcpy(what, kind);
        strcat(what, ": a new context after it");
        WantInt(what, 0, 1);
        return;
    }
    XFrames(10);
    strcpy(what, kind);
    strcat(what, ": the new context draws, GL error");
    WantInt(what, (LONG)glGetError(), GL_NO_ERROR);
    mglDeleteContext();
    strcpy(what, kind);
    strcat(what, ": and is deleted normally");
    Count(TRUE);
    Printf("PASS %s\n", (LONG)what);
}

/* --- main ------------------------------------------------------------------------- */

/* --- dlist: the shell's display lists, plain blocks as backend batches ------------ */

/* dlist (R: lists that keep colours need the shell's lists): what a list's
 * glBegin/glEnd block takes from the state current at glCallList, what it
 * leaves current, nesting, a list made again and deleted, and memory. */
static void DQuad(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1)
{
    glVertex3f(x0, y0, 0.0f);
    glVertex3f(x1, y0, 0.0f);
    glVertex3f(x1, y1, 0.0f);
    glVertex3f(x0, y1, 0.0f);
}

/* n x n one-pixel quads from (0,0): one glBegin block of 4 n^2 vertices */
static void DGrid(int n)
{
    int i, j;

    glBegin(GL_QUADS);
    for (j = 0; j < n; j++)
        for (i = 0; i < n; i++)
            DQuad((GLfloat) i, (GLfloat) j, (GLfloat) (i + 1), (GLfloat) (j + 1));
    glEnd();
}

static void DListCase(void)
{
    static GLubyte rg[4 * 4 * 4];
    GLuint base, t;
    GLenum err;
    ULONG mem0, mem1;
    int i;

    Reset();
    ClearErrors();
    base = glGenLists(8);
    WantInt("dlist: glGenLists(8) gave names", (LONG) (base != 0), 1);
    if (base == 0)
        return;

    /* 1: a block that sets no colour takes the one current at glCallList */
    glNewList(base, GL_COMPILE);
    glBegin(GL_QUADS);
    DQuad(0.0f, 0.0f, 40.0f, 40.0f);
    glEnd();
    glEndList();
    Begin();
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glCallList(base);
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glTranslatef(44.0f, 0.0f, 0.0f);
    glCallList(base);
    glLoadIdentity();
    Show();
    Want("dlist: no colour in the block: the current (red)", 20, 20, 1.0f, 0.0f, 0.0f);
    Want("dlist: called again under green: green", 64, 20, 0.0f, 1.0f, 0.0f);

    /* 2: one set before the first vertex is the block's own, and current after */
    glColor4f(1.0f, 1.0f, 0.0f, 1.0f);
    glNewList(base + 1, GL_COMPILE);
    glBegin(GL_QUADS);
    glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
    DQuad(0.0f, 44.0f, 40.0f, 84.0f);
    glEnd();
    glEndList();
    Begin();
    glBegin(GL_QUADS);
    DQuad(88.0f, 0.0f, 128.0f, 40.0f);      /* GL_COMPILE changed nothing: yellow */
    glEnd();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glCallList(base + 1);
    glBegin(GL_QUADS);
    DQuad(44.0f, 44.0f, 84.0f, 84.0f);      /* the list left its blue current */
    glEnd();
    Show();
    Want("dlist: GL_COMPILE leaves the current colour (yellow)", 108, 20, 1.0f, 1.0f, 0.0f);
    Want("dlist: a colour set before the first vertex: its own", 20, 64, 0.0f, 0.0f, 1.0f);
    Want("dlist: and current after the list (blue)", 64, 64, 0.0f, 0.0f, 1.0f);

    /* 3: one set after the first vertex: the vertices before take the current
     * (smooth: each triangle's three vertices share one colour -- flat
     * triangles take the current colour at the draw, the block's last) */
    glNewList(base + 2, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    glVertex3f(0.0f, 88.0f, 0.0f);
    glVertex3f(40.0f, 88.0f, 0.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glVertex3f(40.0f, 88.0f, 0.0f);
    glVertex3f(40.0f, 128.0f, 0.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glEnd();
    glEndList();
    Begin();
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glCallList(base + 2);
    Show();
    Want("dlist: vertices before the block's colour: the current", 8, 96, 0.0f, 1.0f, 0.0f);
    Want("dlist: the ones after it: the block's own (red)", 34, 122, 1.0f, 0.0f, 0.0f);

    /* 3b: flat-shaded triangles with the block's own colour (drawn with the
     * colour current at the draw: the block's, not the caller's) */
    glShadeModel(GL_FLAT);
    glNewList(base + 2, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    glColor4f(1.0f, 0.0f, 1.0f, 1.0f);
    glVertex3f(0.0f, 88.0f, 0.0f);
    glVertex3f(40.0f, 88.0f, 0.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glEnd();
    glEndList();
    Begin();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glCallList(base + 2);
    Show();
    glShadeModel(GL_SMOOTH);
    Want("dlist: flat triangle, the block's colour (magenta)", 8, 96, 1.0f, 0.0f, 1.0f);

    /* 4: the texture coordinate: the current one when the block sets none */
    for (i = 0; i < 16; i++)
    {
        rg[i * 4 + 0] = (i % 4 < 2) ? 255 : 0;
        rg[i * 4 + 1] = (i % 4 < 2) ? 0 : 255;
        rg[i * 4 + 2] = 0;
        rg[i * 4 + 3] = 255;
    }
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, rg);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glNewList(base + 3, GL_COMPILE);
    glBegin(GL_QUADS);
    DQuad(88.0f, 44.0f, 128.0f, 84.0f);
    glEnd();
    glEndList();
    Begin();
    glEnable(GL_TEXTURE_2D);
    glTexCoord2f(0.25f, 0.5f);
    glCallList(base + 3);
    glTexCoord2f(0.75f, 0.5f);
    glTranslatef(0.0f, 44.0f, 0.0f);
    glCallList(base + 3);
    glLoadIdentity();
    glDisable(GL_TEXTURE_2D);
    Show();
    Want("dlist: no texture coordinate in the block: the current (red)", 108, 64, 1.0f, 0.0f, 0.0f);
    Want("dlist: called again at the green texel: green", 108, 108, 0.0f, 1.0f, 0.0f);

    /* 4b: a block's own coordinates survive a call under texgen (texgen
     * writes the generated ones where the vertices are) */
    {
        static GLfloat sp[4] = { 0.0f, 0.0f, 0.0f, 0.25f };
        static GLfloat tp[4] = { 0.0f, 0.0f, 0.0f, 0.5f };

        glNewList(base + 3, GL_COMPILE);
        glBegin(GL_QUADS);
        glTexCoord2f(0.75f, 0.5f);
        DQuad(88.0f, 44.0f, 128.0f, 84.0f);
        glEnd();
        glEndList();
        glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
        glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
        glTexGenfv(GL_S, GL_OBJECT_PLANE, sp);
        glTexGenfv(GL_T, GL_OBJECT_PLANE, tp);
        Begin();
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_TEXTURE_GEN_S);
        glEnable(GL_TEXTURE_GEN_T);
        glCallList(base + 3);
        glDisable(GL_TEXTURE_GEN_S);
        glDisable(GL_TEXTURE_GEN_T);
        glTranslatef(0.0f, 44.0f, 0.0f);
        glCallList(base + 3);
        glLoadIdentity();
        glDisable(GL_TEXTURE_2D);
        Show();
        Want("dlist: under texgen: the generated coordinate (red)", 108, 64, 1.0f, 0.0f, 0.0f);
        Want("dlist: then without: the block's own again (green)", 108, 108, 0.0f, 1.0f, 0.0f);

        /* 4c: a block with no coordinate, called with the same current one
         * before and after a call under texgen: the current one both times */
        glNewList(base + 7, GL_COMPILE);
        glBegin(GL_QUADS);
        DQuad(88.0f, 0.0f, 128.0f, 40.0f);
        glEnd();
        glEndList();
        Begin();
        glEnable(GL_TEXTURE_2D);
        glTexCoord2f(0.75f, 0.5f);
        glCallList(base + 7);
        glEnable(GL_TEXTURE_GEN_S);
        glEnable(GL_TEXTURE_GEN_T);
        glTranslatef(0.0f, 44.0f, 0.0f);
        glCallList(base + 7);
        glDisable(GL_TEXTURE_GEN_S);
        glDisable(GL_TEXTURE_GEN_T);
        glTranslatef(0.0f, 44.0f, 0.0f);
        glCallList(base + 7);
        glLoadIdentity();
        glDisable(GL_TEXTURE_2D);
        Show();
        Want("dlist: no coordinate, current green texel", 108, 20, 0.0f, 1.0f, 0.0f);
        Want("dlist: the same under texgen: generated (red)", 108, 64, 1.0f, 0.0f, 0.0f);
        Want("dlist: the same after it: the current again (green)", 108, 108, 0.0f, 1.0f, 0.0f);
    }
    glDeleteTextures(1, &t);

    /* 5: the normal, lit: the current one when the block sets none; its own
     * when it sets one, and that one current after */
    LightFromViewer();
    glNewList(base + 4, GL_COMPILE);
    glBegin(GL_QUADS);
    DQuad(44.0f, 88.0f, 84.0f, 128.0f);
    glEnd();
    glEndList();
    Begin();
    glNormal3f(0.0f, 0.0f, 1.0f);
    glCallList(base + 4);
    Show();
    Want("dlist: no normal in the block, lit: the current (to the light)", 64, 108, 1.0f, 1.0f, 1.0f);
    Begin();
    glNormal3f(1.0f, 0.0f, 0.0f);
    glCallList(base + 4);
    Show();
    Want("dlist: called again, normal across the light: dark", 64, 108, 0.0f, 0.0f, 0.0f);
    glNewList(base + 4, GL_COMPILE);
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.0f, 1.0f);
    DQuad(44.0f, 88.0f, 84.0f, 128.0f);
    glEnd();
    glEndList();
    Begin();
    glNormal3f(1.0f, 0.0f, 0.0f);
    glCallList(base + 4);
    glBegin(GL_QUADS);
    DQuad(0.0f, 0.0f, 40.0f, 40.0f);        /* the list left its normal current */
    glEnd();
    Show();
    Want("dlist: a normal set in the block, lit: its own", 64, 108, 1.0f, 1.0f, 1.0f);
    Want("dlist: and current after the list", 20, 20, 1.0f, 1.0f, 1.0f);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);

    /* 6: a list calling a list, the callee made again, then deleted */
    glNewList(base + 5, GL_COMPILE);
    glCallList(base);
    glEndList();
    Begin();
    glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
    glCallList(base + 5);
    Show();
    Want("dlist: a list calling a list: drawn", 20, 20, 0.0f, 0.0f, 1.0f);
    glNewList(base, GL_COMPILE);
    glBegin(GL_QUADS);
    DQuad(88.0f, 88.0f, 128.0f, 128.0f);
    glEnd();
    glEndList();
    Begin();
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glCallList(base + 5);
    Show();
    Want("dlist: the callee made again: the new one", 108, 108, 1.0f, 0.0f, 0.0f);
    Want("dlist: ... and not the old", 20, 20, 0.0f, 0.0f, 0.0f);
    glDeleteLists(base, 1);
    Begin();
    glCallList(base + 5);
    Show();
    Want("dlist: the callee deleted: nothing", 108, 108, 0.0f, 0.0f, 0.0f);
    err = glGetError();
    WantInt("dlist: GL error after all of it", (LONG) err, GL_NO_ERROR);

    /* 7: memory, 40 rounds of a 4,096-vertex list made and deleted (a lost
     * batch is 4,096 x 92 bytes: 40 of them would be 15 MB). A frame ends each
     * round: a list's GPU copy is parked while the frame may still read it and
     * then kept in the driver's block pool for the next copy of that size
     * (dl_FreeGpu, v3d_mem_pool_alloc), so 40 lists inside ONE frame would hold
     * 40 pooled copies -- not lost, but not reused either. */
    glNewList(base + 6, GL_COMPILE);
    DGrid(32);
    glEndList();
    glCallList(base + 6);                   /* the vertex buffer grows here, once */
    glDeleteLists(base + 6, 1);
    Show();
    Show();
    mem0 = AvailMem(MEMF_ANY);
    for (i = 0; i < 40; i++)
    {
        glNewList(base + 6, GL_COMPILE);
        DGrid(32);
        glEndList();
        glCallList(base + 6);
        glDeleteLists(base + 6, 1);
        Show();
    }
    Show();
    mem1 = AvailMem(MEMF_ANY);
    Note("dlist: bytes lost over 40 lists made and deleted", (LONG) (mem0 - mem1));
    WantBelow("dlist: memory flat over 40 rounds (bytes lost)", (LONG) (mem0 - mem1), 400000);
    glDeleteLists(base, 8);
}

/* dlistspeed (R): one 64,516-vertex glBegin(GL_QUADS) block (GLExcess scene
 * 3's list), 50 frames drawn from a list and 50 from its calls; the colour
 * changes every frame (as scene 3's does) */
static void DListSpeedCase(void)
{
    GLuint l;
    ULONG t0, tl, ti;
    int f;

    Reset();
    ClearErrors();
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    l = glGenLists(1);
    glNewList(l, GL_COMPILE);
    DGrid(127);
    glEndList();
    t0 = Ticks();
    for (f = 0; f < 50; f++)
    {
        Begin();
        glColor4f(0.0f, 1.0f, (f & 1) ? 0.0f : 0.004f, 1.0f);
        glCallList(l);
        Show();
    }
    tl = Ticks() - t0;
    Want("dlistspeed: the list's grid drawn", 64, 64, 0.0f, 1.0f, 0.0f);
    t0 = Ticks();
    for (f = 0; f < 50; f++)
    {
        Begin();
        glColor4f(0.0f, 1.0f, (f & 1) ? 0.0f : 0.004f, 1.0f);
        DGrid(127);
        Show();
    }
    ti = Ticks() - t0;
    glDeleteLists(l, 1);
    Note("dlistspeed: 50 frames from the list (ticks)", (LONG) tl);
    Note("dlistspeed: 50 frames from the calls (ticks)", (LONG) ti);
    WantBelow("dlistspeed: the list within 115 % of the calls' time", (LONG) (tl * 100), (LONG) (ti * 115 + 1));
    WantInt("dlistspeed: GL error", (LONG) glGetError(), GL_NO_ERROR);
}

/* flat (R): GL_FLAT gives each triangle its PROVOKING vertex's colour -- the
 * last of three for triangles, strips and fans, the first for a polygon --
 * and multi-colour flat quads leave the current colour for the next draw. */
static void FlatOne(GLenum mode, const GLfloat (*v)[2], const GLfloat (*c)[3], int n)
{
    int i;

    glBegin(mode);
    for (i = 0; i < n; i++)
    {
        glColor4f(c[i][0], c[i][1], c[i][2], 1.0f);
        glVertex3f(v[i][0], v[i][1], 0.0f);
    }
    glEnd();
}

/* --- dlsem: what a list keeps (the shell-05 review, 2026-12-03) ------------------- */

/* dlsem (R: the shell's lists): GL 1.1 compiles GLU as the calls it makes and
 * glArrayElement with the arrays read at glNewList, and a name made again keeps
 * its old list until glEndList; a list calling itself 64 deep must not need the
 * caller's stack per level. Each check tells the fixed shell from 51295dd. */
static LONG DeepStackUse(GLuint list) __attribute__((noinline));

/* The stack below this frame painted, the list called, the deepest word it
 * changed found: the bytes glCallList used (task switches included). -1 when
 * the stack is too small to measure a 7 KB use safely. */
static LONG DeepStackUse(GLuint list)
{
    struct Task *me = FindTask(NULL);
    volatile ULONG mark = 0;
    ULONG *lo, *hi, *p;

    lo = (ULONG *) (((ULONG) me->tc_SPLower + 64 + 3) & ~3UL);
    hi = (ULONG *) (((ULONG) &mark - 256) & ~3UL);
    if ((ULONG) hi < (ULONG) lo + 24000)
        return -1;
    for (p = lo; p < hi; p++)
        *p = 0xDEADBEEFUL;
    glCallList(list);
    for (p = lo; p < hi && *p == 0xDEADBEEFUL; p++)
        ;
    return (LONG) ((ULONG) &mark - (ULONG) p) + (LONG) (mark & 0);
}

static BOOL SameMatrix(const GLfloat *a, const GLfloat *b)
{
    int i;
    GLfloat d;

    for (i = 0; i < 16; i++)
    {
        d = a[i] - b[i];
        if (d > 0.0001f || d < -0.0001f)
            return FALSE;
    }
    return TRUE;
}

static void DlSemCase(void)
{
    static GLfloat av[4 * 3], ac[4 * 4];
    GLfloat id[16], m0[16], m1[16], ref[16];
    GLUquadricObj *q;
    GLuint base;
    GLenum err;
    LONG used;
    int i;

    Reset();
    ClearErrors();
    base = glGenLists(8);
    WantInt("dlsem: glGenLists(8) gave names", (LONG) (base != 0), 1);
    if (base == 0)
        return;

    /* 1: a quadric's settings are the list's as they were at glNewList */
    q = gluNewQuadric();
    if (q != NULL)
    {
        glNewList(base, GL_COMPILE);
        glTranslatef(20.0f, 20.0f, 0.0f);
        gluDisk(q, 0.0, 16.0, 16, 1);
        glEndList();
        gluQuadricDrawStyle(q, GLU_POINT);      /* after glEndList: not the list's */
        Begin();
        glColor4f(1.0f, 1.0f, 0.0f, 1.0f);
        glCallList(base);
        glLoadIdentity();
        Show();
        Want("dlsem: quadric made GLU_POINT after glEndList: filled", 27, 20, 1.0f, 1.0f, 0.0f);
        gluDeleteQuadric(q);
        Begin();
        glColor4f(0.0f, 1.0f, 1.0f, 1.0f);
        glCallList(base);
        glLoadIdentity();
        Show();
        Want("dlsem: and after gluDeleteQuadric: still filled", 27, 20, 0.0f, 1.0f, 1.0f);
    }

    /* 2: gluPerspective and gluLookAt are recorded, not run at glNewList */
    for (i = 0; i < 16; i++)
        id[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glNewList(base + 1, GL_COMPILE);
    gluPerspective(60.0, 1.0, 1.0, 100.0);
    glEndList();
    glGetFloatv(GL_PROJECTION_MATRIX, m0);
    gluPerspective(60.0, 1.0, 1.0, 100.0);
    glGetFloatv(GL_PROJECTION_MATRIX, ref);
    glLoadIdentity();
    glCallList(base + 1);
    glGetFloatv(GL_PROJECTION_MATRIX, m1);
    WantInt("dlsem: gluPerspective under GL_COMPILE: matrix unchanged", (LONG) SameMatrix(m0, id), 1);
    WantInt("dlsem: glCallList: gluPerspective's matrix", (LONG) SameMatrix(m1, ref), 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glNewList(base + 2, GL_COMPILE);
    gluLookAt(1.0, 2.0, 3.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);
    glEndList();
    glGetFloatv(GL_MODELVIEW_MATRIX, m0);
    gluLookAt(1.0, 2.0, 3.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);
    glGetFloatv(GL_MODELVIEW_MATRIX, ref);
    glLoadIdentity();
    glCallList(base + 2);
    glGetFloatv(GL_MODELVIEW_MATRIX, m1);
    WantInt("dlsem: gluLookAt under GL_COMPILE: matrix unchanged", (LONG) SameMatrix(m0, id), 1);
    WantInt("dlsem: glCallList: gluLookAt's matrix", (LONG) SameMatrix(m1, ref), 1);
    Reset();

    /* 3: glArrayElement keeps what the arrays held at glNewList */
    for (i = 0; i < 4; i++)
    {
        av[3 * i]     = (i == 0 || i == 3) ? 44.0f : 84.0f;
        av[3 * i + 1] = (i < 2) ? 0.0f : 40.0f;
        av[3 * i + 2] = 0.0f;
        ac[4 * i] = 0.0f; ac[4 * i + 1] = 1.0f; ac[4 * i + 2] = 0.0f; ac[4 * i + 3] = 1.0f;
    }
    glVertexPointer(3, GL_FLOAT, 0, av);
    glColorPointer(4, GL_FLOAT, 0, ac);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glNewList(base + 3, GL_COMPILE);
    glBegin(GL_QUADS);
    for (i = 0; i < 4; i++)
        glArrayElement(i);
    glEnd();
    glEndList();
    for (i = 0; i < 4; i++)
    {
        av[3 * i] += 44.0f;                     /* the arrays changed after glEndList */
        ac[4 * i] = 1.0f; ac[4 * i + 1] = 0.0f;
    }
    Begin();
    glCallList(base + 3);
    Show();
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    Want("dlsem: glArrayElement: where the arrays said then (green)", 64, 20, 0.0f, 1.0f, 0.0f);
    Want("dlsem: ... and not where they say now", 108, 20, 0.0f, 0.0f, 0.0f);

    /* 4: a name made again keeps its old list until glEndList */
    glNewList(base + 4, GL_COMPILE);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glBegin(GL_QUADS);
    DQuad(0.0f, 44.0f, 40.0f, 84.0f);
    glEnd();
    glEndList();
    Begin();
    glNewList(base + 4, GL_COMPILE_AND_EXECUTE);
    glCallList(base + 4);                       /* the old list, now */
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glBegin(GL_QUADS);
    DQuad(44.0f, 44.0f, 84.0f, 84.0f);
    glEnd();
    glEndList();
    Show();
    Want("dlsem: its own name inside glNewList: the old list (red)", 20, 64, 1.0f, 0.0f, 0.0f);
    Want("dlsem: ... and the new calls ran (green)", 64, 64, 0.0f, 1.0f, 0.0f);
    Begin();
    glCallList(base + 4);                       /* the new one: it calls itself, 64 deep */
    Show();
    Want("dlsem: the new list: its calls (green)", 64, 64, 0.0f, 1.0f, 0.0f);
    Want("dlsem: ... and not the old one's", 20, 64, 0.0f, 0.0f, 0.0f);

    /* 5: a list calling itself 64 deep: the caller's stack */
    glNewList(base + 5, GL_COMPILE);
    glCallList(base + 5);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEndList();
    used = DeepStackUse(base + 5);
    if (used < 0)
        Note("dlsem: stack under 24 KB, the 64-deep case left out (Stack 40000)", used);
    else
        WantBelow("dlsem: a list calling itself 64 deep: stack bytes", used, 2048);

    glDeleteLists(base, 8);
    err = glGetError();
    WantInt("dlsem: GL error after all of it", (LONG) err, GL_NO_ERROR);
}

static void FlatCase(void)
{
    /* corners: 0 top left, 1 top right, 2 bottom right, 3 bottom left of a 60 square */
    static const GLfloat sq[4][2] = { { 0, 0 }, { 60, 0 }, { 60, 60 }, { 0, 60 } };
    static const GLfloat rgby[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 } };
    GLfloat v[6][2], c[6][3];
    int i;

    Reset();
    glShadeModel(GL_FLAT);

    /* two independent triangles: blue (vertex 2), then yellow (vertex 5) */
    v[0][0] = 0;  v[0][1] = 0;  v[1][0] = 60; v[1][1] = 0;  v[2][0] = 0;  v[2][1] = 60;
    v[3][0] = 60; v[3][1] = 0;  v[4][0] = 60; v[4][1] = 60; v[5][0] = 0;  v[5][1] = 60;
    for (i = 0; i < 6; i++)
    {
        c[i][0] = (i == 5) ? 1.0f : 0.0f;
        c[i][1] = (i == 5) ? 1.0f : 0.0f;
        c[i][2] = (i == 2) ? 1.0f : 0.0f;
        if (i == 0 || i == 1 || i == 3 || i == 4)
            c[i][0] = 1.0f;          /* the others red: never a provoking vertex */
    }
    Begin();
    FlatOne(GL_TRIANGLES, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 6);
    Show();
    Want("flat: GL_TRIANGLES first, its third vertex (blue)", 12, 12, 0.0f, 0.0f, 1.0f);
    Want("flat: GL_TRIANGLES second, its third vertex (yellow)", 48, 48, 1.0f, 1.0f, 0.0f);

    /* a strip 0 3 1 2 (TL BL TR BR): triangle 1 = blue (vertex 2), 2 = yellow (vertex 3) */
    {
        static const int order[4] = { 0, 3, 1, 2 };
        for (i = 0; i < 4; i++)
        {
            v[i][0] = sq[order[i]][0] + 64.0f;
            v[i][1] = sq[order[i]][1];
            c[i][0] = rgby[i][0]; c[i][1] = rgby[i][1]; c[i][2] = rgby[i][2];
        }
        Begin();
        FlatOne(GL_TRIANGLE_STRIP, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
        Show();
        Want("flat: strip, triangle 1 (blue)", 64 + 12, 12, 0.0f, 0.0f, 1.0f);
        Want("flat: strip, triangle 2 (yellow)", 64 + 48, 48, 1.0f, 1.0f, 0.0f);
    }

    /* a fan 0 1 2 3: triangle 1 = blue (vertex 2), 2 = yellow (vertex 3) */
    for (i = 0; i < 4; i++)
    {
        v[i][0] = sq[i][0];
        v[i][1] = sq[i][1] + 64.0f;
        c[i][0] = rgby[i][0]; c[i][1] = rgby[i][1]; c[i][2] = rgby[i][2];
    }
    Begin();
    FlatOne(GL_TRIANGLE_FAN, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
    Show();
    Want("flat: fan, triangle 1 (blue)", 48, 64 + 12, 0.0f, 0.0f, 1.0f);
    Want("flat: fan, triangle 2 (yellow)", 12, 64 + 48, 1.0f, 1.0f, 0.0f);

    /* a polygon: its first vertex's colour throughout (red) */
    for (i = 0; i < 4; i++)
    {
        v[i][0] = sq[i][0] + 64.0f;
        v[i][1] = sq[i][1] + 64.0f;
    }
    Begin();
    FlatOne(GL_POLYGON, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
    Show();
    Want("flat: polygon, its first vertex (red), a", 64 + 12, 64 + 12, 1.0f, 0.0f, 0.0f);
    Want("flat: polygon, its first vertex (red), b", 64 + 48, 64 + 48, 1.0f, 0.0f, 0.0f);

    /* flat quads red, green, red (the current colour red after them), then a
     * flat point without a colour of its own: red */
    Begin();
    glBegin(GL_QUADS);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    DQuad(0.0f, 0.0f, 20.0f, 20.0f);
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    DQuad(24.0f, 0.0f, 44.0f, 20.0f);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    DQuad(48.0f, 0.0f, 68.0f, 20.0f);
    glEnd();
    glBegin(GL_TRIANGLES);
    glVertex3f(80.0f, 0.0f, 0.0f);
    glVertex3f(120.0f, 0.0f, 0.0f);
    glVertex3f(80.0f, 40.0f, 0.0f);
    glEnd();
    glPointSize(10.0f);
    glBegin(GL_POINTS);
    glVertex3f(100.0f, 100.0f, 0.0f);   /* a flat point reads the draw's one colour */
    glEnd();
    glPointSize(1.0f);
    Show();
    Want("flat: quads, the middle one green", 34, 10, 0.0f, 1.0f, 0.0f);
    Want("flat: a triangle after them in the current colour (red)", 88, 8, 1.0f, 0.0f, 0.0f);
    Want("flat: a point after them in the current colour (red)", 100, 100, 1.0f, 0.0f, 0.0f);

    /* a quad from the vertex arrays (drawn as two triangles inside): one
     * colour, its fourth vertex's (yellow) -- in both halves */
    {
        static GLfloat qv[4 * 2] = { 0, 0, 60, 0, 60, 60, 0, 60 };
        static GLfloat qc[4 * 4] = { 1, 0, 0, 1,  0, 1, 0, 1,  0, 0, 1, 1,  1, 1, 0, 1 };
        /* out-of-range colours, clamped: (1.5, -0.5, 0) is red */
        static GLfloat tv[3 * 2] = { 70, 0, 120, 0, 70, 50 };
        static GLfloat tc[3 * 4] = { 1.5f, -0.5f, 0, 1,  1.5f, -0.5f, 0, 1,  1.5f, -0.5f, 0, 1 };

        Begin();
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, 0, qv);
        glColorPointer(4, GL_FLOAT, 0, qc);
        glDrawArrays(GL_QUADS, 0, 4);
        glVertexPointer(2, GL_FLOAT, 0, tv);
        glColorPointer(4, GL_FLOAT, 0, tc);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        Show();
        Want("flat: array quad, the half by vertex 1 (yellow)", 48, 12, 1.0f, 1.0f, 0.0f);
        Want("flat: array quad, the half by vertex 3 (yellow)", 12, 48, 1.0f, 1.0f, 0.0f);
        Want("flat: array colour (1.5, -0.5, 0) clamped: red", 80, 10, 1.0f, 0.0f, 0.0f);
    }

    /* drawing order: red, green, red over the same place, no depth test --
     * the last (red) on top */
    Begin();
    glBegin(GL_TRIANGLES);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glVertex3f(0.0f, 70.0f, 0.0f); glVertex3f(50.0f, 70.0f, 0.0f); glVertex3f(0.0f, 120.0f, 0.0f);
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glVertex3f(0.0f, 70.0f, 0.0f); glVertex3f(50.0f, 70.0f, 0.0f); glVertex3f(0.0f, 120.0f, 0.0f);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glVertex3f(0.0f, 70.0f, 0.0f); glVertex3f(50.0f, 70.0f, 0.0f); glVertex3f(0.0f, 120.0f, 0.0f);
    glEnd();
    Show();
    Want("flat: red, green, red in one block: the last on top (red)", 10, 80, 1.0f, 0.0f, 0.0f);

    glShadeModel(GL_SMOOTH);
    WantInt("flat: GL error", (LONG) glGetError(), GL_NO_ERROR);
}

/* --- the audit's findings 12-19 (2026-12-03 night) ---------------------------------- */

/* modes (R; a context of its own): every mode the list offers has a name (the
 * "WxH" fallback was empty in the shared library), and a refused
 * mglCreateContextFromID gives back 0 x 0 for MGL_SM_BESTMODE too. */
static LONG s_nmodes, s_noname;

/* one quad, a block of its own */
static void AQuad(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1)
{
    glBegin(GL_QUADS);
    DQuad(x0, y0, x1, y1);
    glEnd();
}

static GLboolean ModeCount(MGLScreenMode *m)
{
    s_nmodes++;
    if (m->mode_name[0] == 0)
        s_noname++;
    if (verbose)
        Printf("  mode $%08lx %ld x %ld \"%s\"\n", (ULONG) m->id, (LONG) m->width, (LONG) m->height,
               (LONG) m->mode_name);
    return GL_FALSE;
}

static void ModesCase(void)
{
    GLint w, h;
    void *c;

    s_nmodes = 0;
    s_noname = 0;
    mglGetSupportedScreenModes(ModeCount);
    Note("modes: modes listed", s_nmodes);
    WantInt("modes: the list offers modes", (LONG) (s_nmodes > 0), 1);
    WantInt("modes: modes without a name", s_noname, 0);

    w = 8000;
    h = 8000;
    c = mglCreateContextFromID((GLint) MGL_SM_BESTMODE, &w, &h);
    if (c != NULL)
        mglDeleteContext();
    WantInt("modes: MGL_SM_BESTMODE 8000 x 8000 refused", (LONG) (c == NULL), 1);
    Printf("modes: the size it gave back %ld x %ld\n", (LONG) w, (LONG) h);
    WantInt("modes: ... and gave back 0 x 0", (LONG) (w == 0 && h == 0), 1);

    w = 640;
    h = 480;
    c = mglCreateContextFromID((GLint) 0x7EAD0001L, &w, &h);
    if (c != NULL)
        mglDeleteContext();
    WantInt("modes: an unknown mode id refused", (LONG) (c == NULL), 1);
    WantInt("modes: ... with 0 x 0", (LONG) (w == 0 && h == 0), 1);
}

/* bm16a (R; a context of its own on an R5G6B5PC bitmap): the target has no
 * alpha, so GL reads destination alpha as 1 -- in glReadPixels from the
 * 32-bit scratch, and in the GL_DST_ALPHA blend factors. */
static void Bm16AlphaCase(void)
{
    struct BitMap *b2;
    struct RastPort r2;
    GLubyte px[4];
    LONG got[3];
    BOOL ok;
    GLint ab;

    b2 = p96AllocBitMap(S, S, 16, BMF_CLEAR, NULL, RGBFB_R5G6B5PC);
    if (b2 == NULL)
    {
        Printf("SKIP bm16a: no R5G6B5PC bitmap\n");
        return;
    }
    InitRastPort(&r2);
    r2.BitMap = b2;
    if (!mglCreateContextFromBitMap(b2))
    {
        WantInt("bm16a: a context on the R5G6B5PC bitmap", 0, 1);
        p96FreeBitMap(b2);
        return;
    }
    Reset();
    ab = -1;
    glGetIntegerv(GL_ALPHA_BITS, &ab);
    WantInt("bm16a: GL_ALPHA_BITS", (LONG) ab, 0);

    /* 1: glReadPixels in the frame: the scratch holds the fragment's alpha */
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glColor4f(0.6f, 0.6f, 0.6f, 0.25f);
    AQuad(0.0f, 0.0f, (GLfloat) S, (GLfloat) S);
    px[0] = px[1] = px[2] = px[3] = 0;
    glReadPixels(64, 64, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    Printf("bm16a: glReadPixels in the frame: %ld %ld %ld %ld\n", (LONG) px[0], (LONG) px[1], (LONG) px[2],
           (LONG) px[3]);
    WantInt("bm16a: glReadPixels alpha (no alpha bits: 255)", (LONG) px[3], 255);
    mglSwitchDisplay();

    /* 2: GL_DST_ALPHA as the source factor, on a clear of alpha 0: 1, grey */
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_DST_ALPHA, GL_ZERO);
    glColor4f(0.6f, 0.6f, 0.6f, 1.0f);
    AQuad(0.0f, 0.0f, (GLfloat) S, (GLfloat) S);
    glDisable(GL_BLEND);
    mglSwitchDisplay();
    tol = 12;
    ok = PixelIs(&r2, 64, 64, 0.6f, 0.6f, 0.6f, got);
    Count(ok);
    Printf("%s %-52s got %3ld %3ld %3ld  want 153 153 153\n", (LONG) (ok ? "PASS" : "FAIL"),
           (LONG) "bm16a: GL_DST_ALPHA reads 1 (grey, not black)", got[0], got[1], got[2]);

    /* 3: GL_ONE_MINUS_DST_ALPHA as the destination factor: 0, the blue
     * clear does not show through */
    glClearColor(0.0f, 0.0f, 1.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_DST_ALPHA);
    glColor4f(0.6f, 0.6f, 0.0f, 1.0f);
    AQuad(0.0f, 0.0f, (GLfloat) S, (GLfloat) S);
    glDisable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ZERO);
    mglSwitchDisplay();
    ok = PixelIs(&r2, 64, 64, 0.6f, 0.6f, 0.0f, got);
    tol = 6;
    Count(ok);
    Printf("%s %-52s got %3ld %3ld %3ld  want 153 153   0\n", (LONG) (ok ? "PASS" : "FAIL"),
           (LONG) "bm16a: GL_ONE_MINUS_DST_ALPHA reads 0 (no blue)", got[0], got[1], got[2]);
    mglDeleteContext();
    p96FreeBitMap(b2);
}

/* Lighting back to GL's defaults (the lit cases below change them) */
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

/* litshear (R): one directional light (the shader's kind), GL_NORMALIZE off,
 * a modelview whose rows have unit length but are not at right angles
 * (0.8 0.6 / 0.6 0.8): GL lights the normal as the inverse transpose makes it,
 * (0,1,0) -> (-2.14, 2.86, 0), n.L 2.86, x 0.2 = 0.57; the shader normalises
 * it, 0.8 x 0.2 = 0.16. */
static void LitShearCase(void)
{
    static const GLfloat m[16] = { 0.8f, 0.6f, 0.0f, 0.0f,  0.6f, 0.8f, 0.0f, 0.0f,
                                   0.0f, 0.0f, 1.0f, 0.0f,  0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat pos[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat dif[4] = { 0.2f, 0.2f, 0.2f, 1.0f };

    Reset();
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, white);
    glLightfv(GL_LIGHT0, GL_SPECULAR, black);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
    glDisable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    Begin();
    glMultMatrixf(m);
    glNormal3f(0.0f, 1.0f, 0.0f);
    AQuad(0.0f, 0.0f, 80.0f, 80.0f);         /* (40,40) lands at (56,56) */
    glLoadIdentity();
    Show();
    Want("litshear: unit rows, not orthogonal: GL's n.L 2.86 x 0.2", 56, 56, 0.571f, 0.571f, 0.571f);
    LitDefaults();
    Reset();
}

/* litinf (R): two lights (the CPU path), GL_NORMALIZE off, a normal of length
 * 4 facing the light and the viewer: n.h = 4, shininess 128, so (n.h)^s
 * overflows a float. Specular red only: red clamps to 1, green is the diffuse
 * 4 x 0.1 = 0.4 -- an infinite power times the zero green specular (and the
 * second, black light's) was NaN, and the channel came out black. */
static void LitInfCase(void)
{
    static const GLfloat pos[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat dif[4] = { 0.0f, 0.1f, 0.0f, 1.0f };
    static const GLfloat spec[4] = { 1.0f, 0.0f, 0.0f, 1.0f };

    Reset();
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, white);
    glLightfv(GL_LIGHT0, GL_SPECULAR, white);
    glLightfv(GL_LIGHT1, GL_POSITION, pos);
    glLightfv(GL_LIGHT1, GL_AMBIENT, black);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, black);
    glLightfv(GL_LIGHT1, GL_SPECULAR, black);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 128.0f);
    glDisable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHT1);
    Begin();
    glNormal3f(0.0f, 0.0f, 4.0f);
    AQuad(20.0f, 20.0f, 108.0f, 108.0f);
    Show();
    Want("litinf: n.h 4, shininess 128: red specular, green 0.4", 64, 64, 1.0f, 0.4f, 0.0f);
    LitDefaults();
    Reset();
}

/* libm's, declared here: <math.h> would clash with the variable `nan`. */
extern double sqrt(double);
extern double pow(double, double);

/* The multi-light cases. Eight directional lights, a quad facing the viewer
 * (normal +z, GL_NORMALIZE off: a unit normal), material diffuse white,
 * everything else black, so a sample is GL's sum over the enabled lights of
 * max(N.L, 0) x the light's diffuse. Light 3 shines from behind: N.L < 0. */
static const GLfloat s_lm_dir[8][3] = {
    { 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f },
    { 1.0f, 1.0f, 1.0f }, { -1.0f, 0.0f, 1.0f }, { 0.0f, -1.0f, 2.0f }, { 3.0f, 0.0f, 4.0f } };
static const GLfloat s_lm_dif[8][3] = {
    { 0.2f, 0.0f, 0.0f }, { 0.0f, 0.3f, 0.0f }, { 0.0f, 0.0f, 0.4f }, { 1.0f, 1.0f, 1.0f },
    { 0.3f, 0.3f, 0.3f }, { 0.1f, 0.0f, 0.1f }, { 0.0f, 0.1f, 0.0f }, { 0.05f, 0.05f, 0.05f } };

/* Lights in `mask` on with their direction and diffuse, the rest off. */
static void LmLights(ULONG mask)
{
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    GLfloat v[4];
    int i;

    for (i = 0; i < 8; i++)
    {
        v[0] = s_lm_dir[i][0]; v[1] = s_lm_dir[i][1]; v[2] = s_lm_dir[i][2]; v[3] = 0.0f;
        glLightfv(GL_LIGHT0 + i, GL_POSITION, v);
        v[0] = s_lm_dif[i][0]; v[1] = s_lm_dif[i][1]; v[2] = s_lm_dif[i][2]; v[3] = 1.0f;
        glLightfv(GL_LIGHT0 + i, GL_DIFFUSE, v);
        glLightfv(GL_LIGHT0 + i, GL_AMBIENT, black);
        glLightfv(GL_LIGHT0 + i, GL_SPECULAR, black);
        if (mask & (1UL << i))
            glEnable(GL_LIGHT0 + i);
        else
            glDisable(GL_LIGHT0 + i);
    }
}

/* GL's diffuse sum for the lights in `mask`, normal +z. */
static void LmWant(const char *what, ULONG mask, LONG x, LONG y)
{
    float c[3], len, nl;
    int i, k;

    c[0] = c[1] = c[2] = 0.0f;
    for (i = 0; i < 8; i++)
    {
        if (!(mask & (1UL << i)))
            continue;
        len = (float) sqrt(s_lm_dir[i][0] * s_lm_dir[i][0] + s_lm_dir[i][1] * s_lm_dir[i][1]
                           + s_lm_dir[i][2] * s_lm_dir[i][2]);
        nl = s_lm_dir[i][2] / len;
        if (nl > 0.0f)
            for (k = 0; k < 3; k++)
                c[k] += nl * s_lm_dif[i][k];
    }
    for (k = 0; k < 3; k++)
        if (c[k] > 1.0f)
            c[k] = 1.0f;
    Want(what, x, y, c[0], c[1], c[2]);
}

/* Material white diffuse, the rest black; no global ambient. */
static void LmMaterial(void)
{
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, white);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 0.0f);
}

/* Lights 2-7 back to GL's defaults (black, (0,0,1,0)) and off; LitDefaults
 * does 0 and 1. */
static void LmDefaults(void)
{
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat zpos[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    int i;

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    for (i = 2; i < 8; i++)
    {
        glLightfv(GL_LIGHT0 + i, GL_POSITION, zpos);
        glLightfv(GL_LIGHT0 + i, GL_AMBIENT, black);
        glLightfv(GL_LIGHT0 + i, GL_DIFFUSE, black);
        glLightfv(GL_LIGHT0 + i, GL_SPECULAR, black);
        glLightf(GL_LIGHT0 + i, GL_CONSTANT_ATTENUATION, 1.0f);
        glLightf(GL_LIGHT0 + i, GL_LINEAR_ATTENUATION, 0.0f);
        glLightf(GL_LIGHT0 + i, GL_QUADRATIC_ATTENUATION, 0.0f);
        glDisable(GL_LIGHT0 + i);
    }
    glLightf(GL_LIGHT0, GL_CONSTANT_ATTENUATION, 1.0f);
    glLightf(GL_LIGHT0, GL_LINEAR_ATTENUATION, 0.0f);
    glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, 0.0f);
    glLightf(GL_LIGHT1, GL_CONSTANT_ATTENUATION, 1.0f);
    glLightf(GL_LIGHT1, GL_LINEAR_ATTENUATION, 0.0f);
    glLightf(GL_LIGHT1, GL_QUADRATIC_ATTENUATION, 0.0f);
    LitDefaults();
}

/* litmulti (R): every enabled light adds. Row 1: lights 0-1 (the 2-light
 * shader), 0-4 (five, the 8-light shader padded), 0-7, and 0-4 again textured
 * white under GL_MODULATE (the textured 8-light shader). Row 2: specular only,
 * lights 0, 1, 3 and 4 (the 4-light shader), shininess 4; light 3 is behind
 * the quad, so its white specular is gated off. A library that lights only
 * the first light shows light 0 alone in every quad. */
static void LitMultiCase(void)
{
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat spec[4][3] = { { 0.25f, 0.0f, 0.0f }, { 0.0f, 0.5f, 0.0f },
                                        { 1.0f, 1.0f, 1.0f },  { 0.0f, 0.0f, 0.6f } };
    static const int specl[4] = { 0, 1, 3, 4 };
    GLfloat v[4], want[3], len, h[3], nl, nh, p;
    GLuint t;
    int i, k;

    Reset();
    LmMaterial();
    glDisable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    Begin();
    glNormal3f(0.0f, 0.0f, 1.0f);
    LmLights(0x03UL);
    AQuad(4.0f, 4.0f, 28.0f, 28.0f);
    LmLights(0x1fUL);
    AQuad(36.0f, 4.0f, 60.0f, 28.0f);
    LmLights(0xffUL);
    AQuad(68.0f, 4.0f, 92.0f, 28.0f);
    t = GrayTex(255);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glTexCoord2f(0.5f, 0.5f);
    LmLights(0x1fUL);
    AQuad(100.0f, 4.0f, 124.0f, 28.0f);
    glDisable(GL_TEXTURE_2D);

    /* row 2: specular of lights 0, 1, 3, 4 alone */
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, white);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 4.0f);
    LmLights(0x1bUL);
    for (i = 0; i < 4; i++)
    {
        v[0] = spec[i][0]; v[1] = spec[i][1]; v[2] = spec[i][2]; v[3] = 1.0f;
        glLightfv(GL_LIGHT0 + specl[i], GL_SPECULAR, v);
        glLightfv(GL_LIGHT0 + specl[i], GL_DIFFUSE, black);
    }
    AQuad(4.0f, 36.0f, 28.0f, 60.0f);
    Show();

    LmWant("litmulti: lights 0-1 (2-light shader)", 0x03UL, 16, 16);
    LmWant("litmulti: lights 0-4 (8-light shader, 3 padded)", 0x1fUL, 48, 16);
    LmWant("litmulti: lights 0-7, light 3 behind", 0xffUL, 80, 16);
    LmWant("litmulti: lights 0-4 textured white", 0x1fUL, 112, 16);

    /* GL: H = normalize(Lhat + (0,0,1)), spec = max(N.H,0)^s where N.L > 0 */
    want[0] = want[1] = want[2] = 0.0f;
    for (i = 0; i < 4; i++)
    {
        k = specl[i];
        len = (float) sqrt(s_lm_dir[k][0] * s_lm_dir[k][0] + s_lm_dir[k][1] * s_lm_dir[k][1]
                           + s_lm_dir[k][2] * s_lm_dir[k][2]);
        nl = s_lm_dir[k][2] / len;
        if (nl <= 0.0f)
            continue;
        h[0] = s_lm_dir[k][0] / len; h[1] = s_lm_dir[k][1] / len; h[2] = nl + 1.0f;
        nh = h[2] / (float) sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
        p = (float) pow(nh, 4.0);
        want[0] += p * spec[i][0]; want[1] += p * spec[i][1]; want[2] += p * spec[i][2];
    }
    Want("litmulti: specular of 4 lights, the one behind gated", 16, 48, want[0], want[1], want[2]);

    glDeleteTextures(1, &t);
    LmDefaults();
    Reset();
}

/* litatt (R): one point light 10 units in front of a small quad's centre
 * (eye space = window space here), k0 0.5, k1 0.05, k2 0.002, ambient 0.1,
 * diffuse (0.8, 0.6, 0.4). The four corners are the same distance from the
 * light, so the centre shows exactly their colour: att x (ambient + N.L x
 * diffuse), att = 1 / (k0 + k1 d + k2 d^2). A library without attenuation
 * gives the unattenuated colour, 0.1 + 0.87 x diffuse. */
static void LitAttCase(void)
{
    static const GLfloat pos[4] = { 64.0f, 64.0f, 10.0f, 1.0f };
    static const GLfloat amb[4] = { 0.1f, 0.1f, 0.1f, 1.0f };
    static const GLfloat dif[4] = { 0.8f, 0.6f, 0.4f, 1.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float d2, d, nl, att;

    Reset();
    LmMaterial();
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, white);
    LmLights(0x00UL);
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, amb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);
    glLightf(GL_LIGHT0, GL_CONSTANT_ATTENUATION, 0.5f);
    glLightf(GL_LIGHT0, GL_LINEAR_ATTENUATION, 0.05f);
    glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, 0.002f);
    glDisable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    Begin();
    glNormal3f(0.0f, 0.0f, 1.0f);
    AQuad(60.0f, 60.0f, 68.0f, 68.0f);
    Show();
    d2 = 4.0f * 4.0f + 4.0f * 4.0f + 10.0f * 10.0f;
    d = (float) sqrt(d2);
    nl = 10.0f / d;
    att = 1.0f / (0.5f + 0.05f * d + 0.002f * d2);
    Want("litatt: point light, k0 0.5 k1 0.05 k2 0.002", 64, 64,
         att * (0.1f + nl * 0.8f), att * (0.1f + nl * 0.6f), att * (0.1f + nl * 0.4f));
    LmDefaults();
    Reset();
}

/* litpad (R): lights 1, 4 and 6 -- three, so the 4-light shader with one
 * padded slot, and not contiguous, so the tail is compacted by light number. */
static void LitPadCase(void)
{
    Reset();
    LmMaterial();
    glDisable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    Begin();
    glNormal3f(0.0f, 0.0f, 1.0f);
    LmLights(0x52UL);
    AQuad(20.0f, 20.0f, 108.0f, 108.0f);
    Show();
    LmWant("litpad: lights 1, 4, 6 (4-light shader, 1 padded)", 0x52UL, 64, 64);
    LmDefaults();
    Reset();
}

/* The spot cases. Light i as a spot at pos (eye space = window space here,
 * the modelview the identity), axis (ax, ay, az), black but for its diffuse,
 * no attenuation, and on. */
static void LsSpot(int i, const GLfloat pos[4], GLfloat ax, GLfloat ay, GLfloat az,
                   GLfloat cutoff, GLfloat expo, const GLfloat dif[4])
{
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    GLfloat v[4];

    glLightfv(GL_LIGHT0 + i, GL_POSITION, pos);
    v[0] = ax; v[1] = ay; v[2] = az; v[3] = 0.0f;
    glLightfv(GL_LIGHT0 + i, GL_SPOT_DIRECTION, v);
    glLightf(GL_LIGHT0 + i, GL_SPOT_CUTOFF, cutoff);
    glLightf(GL_LIGHT0 + i, GL_SPOT_EXPONENT, expo);
    glLightfv(GL_LIGHT0 + i, GL_AMBIENT, black);
    glLightfv(GL_LIGHT0 + i, GL_DIFFUSE, dif);
    glLightfv(GL_LIGHT0 + i, GL_SPECULAR, black);
    glLightf(GL_LIGHT0 + i, GL_CONSTANT_ATTENUATION, 1.0f);
    glLightf(GL_LIGHT0 + i, GL_LINEAR_ATTENUATION, 0.0f);
    glLightf(GL_LIGHT0 + i, GL_QUADRATIC_ATTENUATION, 0.0f);
    glEnable(GL_LIGHT0 + i);
}

/* GL's defaults for every light's spot (axis (0,0,-1), exponent 0, cutoff
 * 180), then LmDefaults for the rest. */
static void LsDefaults(void)
{
    static const GLfloat down[4] = { 0.0f, 0.0f, -1.0f, 0.0f };
    int i;

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    for (i = 0; i < 8; i++)
    {
        glLightfv(GL_LIGHT0 + i, GL_SPOT_DIRECTION, down);
        glLightf(GL_LIGHT0 + i, GL_SPOT_EXPONENT, 0.0f);
        glLightf(GL_LIGHT0 + i, GL_SPOT_CUTOFF, 180.0f);
    }
    LmDefaults();
}

/* A spot light h above the centre (cx, cy) of a quad 2a wide, axis straight
 * down: the four corners see the same cosine s = h / sqrt(2a^2 + h^2), which
 * is also their N.L (normal +z), so the quad is one colour, GL's dif x N.L x
 * (s^exponent inside the cone, 0 outside). Returns s. */
static float LsQuad(float cx, float cy, float a, float h, GLfloat cutoff, GLfloat expo,
                    const GLfloat dif[4])
{
    GLfloat pos[4];

    pos[0] = cx; pos[1] = cy; pos[2] = h; pos[3] = 1.0f;
    LsSpot(0, pos, 0.0f, 0.0f, -1.0f, cutoff, expo, dif);
    AQuad(cx - a, cy - a, cx + a, cy + a);
    return h / (float) sqrt(2.0f * a * a + h * h);
}

/* litspot (R): one spot light (the multi-light spot shader, 2-light tier, one
 * slot padded), diffuse (1, 0.8, 0.6) on a white material, everything else
 * black. Quads with the light above their centre (LsQuad): inside the cone at
 * exponent 0 and 128, inside and outside at exponent 4, half a degree inside
 * and outside the cone's edge, cutoff 90 low over the quad, textured (the
 * textured spot shader), an axis of length 3; then directional spots (GL
 * gives them the spot factor too: the light's direction against the axis):
 * on the axis, 45 degrees off it (outside a 30 degree cone), 20 degrees off
 * (inside, exponent 10). Then GL 1.1's range checks: exponent outside
 * [0,128], cutoff outside [0,90] and not 180, are GL_INVALID_VALUE and change
 * nothing. A library without the spot term lights every quad as a point light
 * (no black quads, no exponent). */
static void LitSpotCase(void)
{
    static const GLfloat dif[4] = { 1.0f, 0.8f, 0.6f, 1.0f };
    static const GLfloat dpos[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    float s[8], e, c20;
    GLfloat v[4];
    GLuint t;

    Reset();
    LmMaterial();
    LmLights(0x00UL);
    glDisable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    Begin();
    glNormal3f(0.0f, 0.0f, 1.0f);
    /* row 1 */
    s[0] = LsQuad(16.0f, 16.0f, 1.0f, 10.0f, 30.0f, 0.0f, dif);      /* on the axis, exponent 0 */
    s[1] = LsQuad(48.0f, 16.0f, 1.0f, 10.0f, 30.0f, 128.0f, dif);    /* exponent 128 */
    s[2] = LsQuad(80.0f, 16.0f, 4.0f, 8.0f, 40.0f, 4.0f, dif);       /* 35.26 degrees off, cone 40 */
    s[3] = LsQuad(112.0f, 16.0f, 4.0f, 8.0f, 30.0f, 4.0f, dif);      /* the same, cone 30: outside */
    /* row 2 */
    s[4] = LsQuad(16.0f, 48.0f, 4.0f, 8.0f, 35.76f, 2.0f, dif);      /* 0.5 degree inside the edge */
    s[5] = LsQuad(48.0f, 48.0f, 4.0f, 8.0f, 34.76f, 2.0f, dif);      /* 0.5 degree outside */
    s[6] = LsQuad(80.0f, 48.0f, 4.0f, 2.0f, 90.0f, 1.0f, dif);       /* cutoff 90, 70.5 degrees off */
    t = GrayTex(255);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glTexCoord2f(0.5f, 0.5f);
    s[7] = LsQuad(112.0f, 48.0f, 4.0f, 8.0f, 40.0f, 4.0f, dif);      /* textured */
    glDisable(GL_TEXTURE_2D);
    /* row 3 */
    LsSpot(0, dpos, 0.0f, 0.0f, -1.0f, 30.0f, 4.0f, dif);            /* directional, on the axis */
    AQuad(8.0f, 72.0f, 24.0f, 88.0f);
    LsSpot(0, dpos, 0.70710678f, 0.0f, -0.70710678f, 30.0f, 0.0f, dif);   /* 45 degrees off */
    AQuad(40.0f, 72.0f, 56.0f, 88.0f);
    c20 = 0.93969262f;
    LsSpot(0, dpos, 0.34202014f, 0.0f, -c20, 30.0f, 10.0f, dif);     /* 20 degrees off */
    AQuad(72.0f, 72.0f, 88.0f, 88.0f);
    v[0] = 112.0f; v[1] = 80.0f; v[2] = 8.0f; v[3] = 1.0f;
    LsSpot(0, v, 0.0f, 0.0f, -3.0f, 40.0f, 4.0f, dif);               /* axis of length 3 */
    AQuad(108.0f, 76.0f, 116.0f, 84.0f);
    Show();

    e = s[0];
    Want("litspot: on the axis, exponent 0", 16, 16, e, 0.8f * e, 0.6f * e);
    e = (float) pow(s[1], 129.0);
    Want("litspot: on the axis, exponent 128", 48, 16, e, 0.8f * e, 0.6f * e);
    e = (float) pow(s[2], 5.0);
    Want("litspot: 35.3 deg off, cone 40, exponent 4", 80, 16, e, 0.8f * e, 0.6f * e);
    Want("litspot: 35.3 deg off, cone 30: dark", 112, 16, 0.0f, 0.0f, 0.0f);
    e = (float) pow(s[4], 3.0);
    Want("litspot: half a degree inside the edge", 16, 48, e, 0.8f * e, 0.6f * e);
    Want("litspot: half a degree outside the edge: dark", 48, 48, 0.0f, 0.0f, 0.0f);
    e = s[6] * s[6];
    Want("litspot: cutoff 90, 70.5 deg off, exponent 1", 80, 48, e, 0.8f * e, 0.6f * e);
    e = (float) pow(s[7], 5.0);
    Want("litspot: textured, cone 40, exponent 4", 112, 48, e, 0.8f * e, 0.6f * e);
    Want("litspot: directional, on the axis", 16, 80, 1.0f, 0.8f, 0.6f);
    Want("litspot: directional, 45 deg off a 30 cone: dark", 48, 80, 0.0f, 0.0f, 0.0f);
    e = (float) pow(c20, 10.0);
    Want("litspot: directional, 20 deg off, exponent 10", 80, 80, e, 0.8f * e, 0.6f * e);
    e = (float) pow(8.0 / sqrt(96.0), 5.0);
    Want("litspot: axis of length 3 (normalised)", 112, 80, e, 0.8f * e, 0.6f * e);

    /* GL 1.1's ranges; light 0 holds exponent 4, cutoff 40 now */
    ClearErrors();
    glLightf(GL_LIGHT0, GL_SPOT_EXPONENT, -1.0f);
    WantInt("litspot: exponent -1 is GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    glLightf(GL_LIGHT0, GL_SPOT_EXPONENT, 129.0f);
    WantInt("litspot: exponent 129 is GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 91.0f);
    WantInt("litspot: cutoff 91 is GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, -1.0f);
    WantInt("litspot: cutoff -1 is GL_INVALID_VALUE", (LONG) glGetError(), GL_INVALID_VALUE);
    v[0] = v[1] = -1.0f;
    glGetLightfv(GL_LIGHT0, GL_SPOT_EXPONENT, &v[0]);
    glGetLightfv(GL_LIGHT0, GL_SPOT_CUTOFF, &v[1]);
    WantInt("litspot: the refused exponent left 4", (LONG) v[0], 4);
    WantInt("litspot: the refused cutoffs left 40", (LONG) v[1], 40);
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 180.0f);
    WantInt("litspot: cutoff 180 accepted", (LONG) glGetError(), GL_NO_ERROR);

    glDeleteTextures(1, &t);
    LsDefaults();
    Reset();
}

/* litspot2 (R): a spot among other lights. Light 0 directional (0,0,1),
 * diffuse red 0.2; light 1 a point light 10 above the quad's centre with
 * k0 0.5, k1 0.05, k2 0.002, diffuse green 0.6; light 2 a spot 8 above it,
 * cone 40, exponent 4, diffuse blue 0.8 -- one channel each, white material.
 * Row 1: the three (the 4-light spot shader, one slot padded); the spot
 * turned 70 degrees away (blue dark, red and green as before); the spot made
 * a plain light (cutoff 180: the plain 4-light shader, blue unattenuated by
 * a spot); the three and two black lights (the 8-light spot shader). Row 2:
 * lights 0 and 1 alone (the plain 2-light shader) and the same with the spot
 * turned away (the 4-light spot shader): the same pixel to the bit -- a light
 * that is not a spot, and a padding slot, light exactly as in the plain
 * shaders. */
static void LitSpot2Case(void)
{
    static const GLfloat red[4] = { 0.2f, 0.0f, 0.0f, 1.0f };
    static const GLfloat green[4] = { 0.0f, 0.6f, 0.0f, 1.0f };
    static const GLfloat blue[4] = { 0.0f, 0.0f, 0.8f, 1.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static const GLfloat dpos[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static const float cx[4] = { 16.0f, 48.0f, 80.0f, 112.0f };
    float d1, nl1, att1, s2, g, b;
    GLfloat v[4];
    ULONG p0, p1;
    BOOL ok;
    int q;

    Reset();
    LmMaterial();
    LmLights(0x00UL);
    glDisable(GL_NORMALIZE);
    glEnable(GL_LIGHTING);
    Begin();
    glNormal3f(0.0f, 0.0f, 1.0f);
    for (q = 0; q < 6; q++)
    {
        float x = (q < 4) ? cx[q] : cx[q - 4];
        float y = (q < 4) ? 16.0f : 48.0f;

        LsSpot(0, dpos, 0.0f, 0.0f, -1.0f, 180.0f, 0.0f, red);
        v[0] = x; v[1] = y; v[2] = 10.0f; v[3] = 1.0f;
        LsSpot(1, v, 0.0f, 0.0f, -1.0f, 180.0f, 0.0f, green);
        glLightf(GL_LIGHT1, GL_CONSTANT_ATTENUATION, 0.5f);
        glLightf(GL_LIGHT1, GL_LINEAR_ATTENUATION, 0.05f);
        glLightf(GL_LIGHT1, GL_QUADRATIC_ATTENUATION, 0.002f);
        v[2] = 8.0f;
        if (q == 1 || q == 5)
            LsSpot(2, v, 0.93969262f, 0.0f, -0.34202014f, 40.0f, 4.0f, blue);   /* 70 deg away */
        else
            LsSpot(2, v, 0.0f, 0.0f, -1.0f, (q == 2) ? 180.0f : 40.0f, 4.0f, blue);
        if (q == 4)
            glDisable(GL_LIGHT2);
        if (q == 3)
        {
            v[2] = 5.0f;
            LsSpot(3, v, 0.0f, 0.0f, -1.0f, 20.0f, 2.0f, black);
            LsSpot(4, v, 0.0f, 0.0f, -1.0f, 180.0f, 0.0f, black);
        }
        else
        {
            glDisable(GL_LIGHT3);
            glDisable(GL_LIGHT4);
        }
        AQuad(x - 4.0f, y - 4.0f, x + 4.0f, y + 4.0f);
    }
    Show();

    d1 = (float) sqrt(132.0);
    nl1 = 10.0f / d1;
    att1 = 1.0f / (0.5f + 0.05f * d1 + 0.002f * 132.0f);
    g = 0.6f * nl1 * att1;
    s2 = 8.0f / (float) sqrt(96.0);
    b = 0.8f * (float) pow(s2, 5.0);
    Want("litspot2: directional + point + spot", 16, 16, 0.2f, g, b);
    Want("litspot2: the spot turned away", 48, 16, 0.2f, g, 0.0f);
    Want("litspot2: the spot as a plain light (cutoff 180)", 80, 16, 0.2f, g, 0.8f * s2);
    Want("litspot2: and two black lights (8-light tier)", 112, 16, 0.2f, g, b);
    Want("litspot2: lights 0 and 1 (plain 2-light shader)", 16, 48, 0.2f, g, 0.0f);
    Want("litspot2: and the spot turned away (spot shader)", 48, 48, 0.2f, g, 0.0f);
    p0 = ReadRGB(&rp, 16, 48);
    p1 = ReadRGB(&rp, 48, 48);
    ok = (BOOL) (p0 == p1);
    Count(ok);
    Printf("%s %-52s got %06lx, want %06lx\n", (LONG) (ok ? "PASS" : "FAIL"),
           (LONG) "litspot2: lights 0, 1 lit to the bit as in the plain one", p1, p0);

    LsDefaults();
    Reset();
}

/* flatarr (R): GL_FLAT for the vertex arrays' strips, fans, polygons and quad
 * strips (glDrawArrays, glDrawElements) and for locked GL_TRIANGLES: each
 * triangle in its provoking vertex's colour. They all came out in the current
 * colour (white). */
static GLfloat s_fa_v[18][2];
static GLfloat s_fa_c[18][3];

static void FlatArrSet(void)
{
    /* corners: 0 top left, 1 top right, 2 bottom right, 3 bottom left of a 60 square */
    static const GLfloat sq[4][2] = { { 0, 0 }, { 60, 0 }, { 60, 60 }, { 0, 60 } };
    static const GLfloat rgby[6][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 }, { 0, 1, 1 }, { 1, 0, 1 } };
    static const int strip[4] = { 0, 3, 1, 2 };      /* TL BL TR BR */
    int i;

    for (i = 0; i < 4; i++)
    {
        /* 0-3: a strip at (0,0); 4-7: a polygon at (64,0); 8-11: a fan at (0,64) */
        s_fa_v[i][0] = sq[strip[i]][0];
        s_fa_v[i][1] = sq[strip[i]][1];
        s_fa_v[4 + i][0] = sq[i][0] + 64.0f;
        s_fa_v[4 + i][1] = sq[i][1];
        s_fa_v[8 + i][0] = sq[i][0];
        s_fa_v[8 + i][1] = sq[i][1] + 64.0f;
    }
    for (i = 0; i < 6; i++)
    {
        /* 12-17: a quad strip at (64,64), two quads: TL BL, TM BM, TR BR */
        s_fa_v[12 + i][0] = 64.0f + (GLfloat) (30 * (i / 2));
        s_fa_v[12 + i][1] = 64.0f + ((i & 1) ? 60.0f : 0.0f);
    }
    for (i = 0; i < 18; i++)
    {
        int k = (i < 12) ? (i & 3) : (i - 12);

        s_fa_c[i][0] = rgby[k][0];
        s_fa_c[i][1] = rgby[k][1];
        s_fa_c[i][2] = rgby[k][2];
    }
    glVertexPointer(2, GL_FLOAT, 0, s_fa_v);
    glColorPointer(3, GL_FLOAT, 0, s_fa_c);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
}

static void FlatArrWant(const char *how, BOOL locked)
{
    char what[72];

    strcpy(what, how); strcat(what, " strip, triangle 1 (blue)");
    Want(what, 12, 12, 0.0f, 0.0f, 1.0f);
    strcpy(what, how); strcat(what, " strip, triangle 2 (yellow)");
    Want(what, 48, 48, 1.0f, 1.0f, 0.0f);
    strcpy(what, how); strcat(what, " polygon, its first vertex (red), a");
    Want(what, 64 + 12, 12, 1.0f, 0.0f, 0.0f);
    strcpy(what, how); strcat(what, " polygon, its first vertex (red), b");
    Want(what, 64 + 48, 48, 1.0f, 0.0f, 0.0f);
    strcpy(what, how); strcat(what, " fan, triangle 1 (blue)");
    Want(what, 48, 64 + 12, 0.0f, 0.0f, 1.0f);
    strcpy(what, how); strcat(what, " fan, triangle 2 (yellow)");
    Want(what, 12, 64 + 48, 1.0f, 1.0f, 0.0f);
    if (locked)
    {
        strcpy(what, how); strcat(what, " locked triangles, 1st (blue)");
        Want(what, 64 + 6, 64 + 20, 0.0f, 0.0f, 1.0f);
        strcpy(what, how); strcat(what, " locked triangles, 2nd (yellow)");
        Want(what, 64 + 24, 64 + 50, 1.0f, 1.0f, 0.0f);
        return;
    }
    strcpy(what, how); strcat(what, " quad strip, quad 1 (yellow), a");
    Want(what, 64 + 6, 64 + 20, 1.0f, 1.0f, 0.0f);
    strcpy(what, how); strcat(what, " quad strip, quad 1 (yellow), b");
    Want(what, 64 + 24, 64 + 50, 1.0f, 1.0f, 0.0f);
    strcpy(what, how); strcat(what, " quad strip, quad 2 (magenta), a");
    Want(what, 64 + 36, 64 + 20, 1.0f, 0.0f, 1.0f);
    strcpy(what, how); strcat(what, " quad strip, quad 2 (magenta), b");
    Want(what, 64 + 54, 64 + 50, 1.0f, 0.0f, 1.0f);
}

static void FlatArrCase(void)
{
    static const GLubyte istrip[4] = { 0, 1, 2, 3 };
    static const GLubyte ipoly[4] = { 4, 5, 6, 7 };
    static const GLubyte ifan[4] = { 8, 9, 10, 11 };
    static const GLubyte itri[6] = { 12, 13, 14, 14, 13, 15 };

    Reset();
    glShadeModel(GL_FLAT);
    FlatArrSet();

    Begin();
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDrawArrays(GL_POLYGON, 4, 4);
    glDrawArrays(GL_TRIANGLE_FAN, 8, 4);
    glDrawArrays(GL_QUAD_STRIP, 12, 6);
    Show();
    FlatArrWant("flatarr: glDrawArrays", FALSE);

    Begin();
    glDrawElements(GL_TRIANGLE_STRIP, 4, GL_UNSIGNED_BYTE, istrip);
    glDrawElements(GL_POLYGON, 4, GL_UNSIGNED_BYTE, ipoly);
    glDrawElements(GL_TRIANGLE_FAN, 4, GL_UNSIGNED_BYTE, ifan);
    glLockArrays(0, 18);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_BYTE, itri);
    glUnlockArrays();
    Show();
    FlatArrWant("flatarr: glDrawElements", TRUE);

    /* textured (GL_MODULATE, white): the colour is a later varying there */
    {
        GLuint t = GrayTex(255);

        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        Begin();
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glLockArrays(0, 18);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_BYTE, itri);
        glUnlockArrays();
        Show();
        glDisable(GL_TEXTURE_2D);
        glDeleteTextures(1, &t);
        Want("flatarr: textured strip, triangle 1 (blue)", 12, 12, 0.0f, 0.0f, 1.0f);
        Want("flatarr: textured strip, triangle 2 (yellow)", 48, 48, 1.0f, 1.0f, 0.0f);
        Want("flatarr: textured locked triangles, 1st (blue)", 64 + 6, 64 + 20, 0.0f, 0.0f, 1.0f);
        Want("flatarr: textured locked triangles, 2nd (yellow)", 64 + 24, 64 + 50, 1.0f, 1.0f, 0.0f);
    }

    /* the current colour is what a flat draw without colours of its own takes */
    glDisableClientState(GL_COLOR_ARRAY);
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    Begin();
    glDrawArrays(GL_POLYGON, 4, 4);
    Show();
    Want("flatarr: then no colour array: the current colour (green)", 64 + 30, 30, 0.0f, 1.0f, 0.0f);

    glShadeModel(GL_SMOOTH);
    Reset();
}

/* --- cullshell -------------------------------------------------------------------- */

/* An ink outline as Archipel draws it (PiStorm3D defect candidate 21,
 * CarrierCommand 2026-12-04): a black shell, the cube scaled 1.25, with
 * glCullFace(GL_FRONT), so only its far side is drawn; then the cube itself
 * with glCullFace(GL_BACK) and a colour array (front face red, the others
 * green). Perspective, depth test GL_LEQUAL. Right: the red front face in the
 * middle, a black ring around it (the shell's inner sides), the clear colour
 * outside. GL_FRONT ignored or taken as GL_BACK: the shell's near face covers
 * the cube, a black square. Drawn ten ways: immediate, arrays, locked arrays,
 * elements, GL_FLAT, lit (shader and CPU path), GLCel's fixed path (lit,
 * GL_FLAT, fog, locked), and from display lists. */
#define CS_IMM  0
#define CS_ARR  1
#define CS_LOCK 2
#define CS_ELEM 3

static GLfloat cs_v[36 * 3];
static GLfloat cs_sv[36 * 3];       /* the shell inflated on the CPU, as Archipel's */
static GLfloat cs_n[36 * 3];
static BOOL s_csarchipel;           /* Archipel's own way: cs_sv, no normals */
static GLubyte cs_c[36 * 4];
static GLushort cs_i[36];

static void CsBuild(void)
{
    /* each face counter-clockwise seen from outside */
    static const GLfloat q[6][4][3] = {
        { { -1, -1,  1 }, {  1, -1,  1 }, {  1,  1,  1 }, { -1,  1,  1 } },
        { {  1, -1, -1 }, { -1, -1, -1 }, { -1,  1, -1 }, {  1,  1, -1 } },
        { {  1, -1,  1 }, {  1, -1, -1 }, {  1,  1, -1 }, {  1,  1,  1 } },
        { { -1, -1, -1 }, { -1, -1,  1 }, { -1,  1,  1 }, { -1,  1, -1 } },
        { { -1,  1,  1 }, {  1,  1,  1 }, {  1,  1, -1 }, { -1,  1, -1 } },
        { { -1, -1, -1 }, {  1, -1, -1 }, {  1, -1,  1 }, { -1, -1,  1 } } };
    static const GLfloat nrm[6][3] = {
        { 0, 0, 1 }, { 0, 0, -1 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } };
    static const int tri[6] = { 0, 1, 2, 0, 2, 3 };
    int f, k, j, n;

    n = 0;
    for (f = 0; f < 6; f++)
        for (k = 0; k < 6; k++)
        {
            for (j = 0; j < 3; j++)
            {
                cs_v[n * 3 + j] = q[f][tri[k]][j];
                cs_sv[n * 3 + j] = 1.25f * q[f][tri[k]][j];
                cs_n[n * 3 + j] = nrm[f][j];
            }
            cs_c[n * 4 + 0] = (GLubyte) (f == 0 ? 255 : 0);
            cs_c[n * 4 + 1] = (GLubyte) (f == 0 ? 0 : 255);
            cs_c[n * 4 + 2] = 0;
            cs_c[n * 4 + 3] = 255;
            cs_i[n] = (GLushort) n;
            n++;
        }
}

static void CsObject(int how, BOOL shell)
{
    int i;

    if (shell)
    {
        glPushMatrix();
        if (!s_csarchipel)
            glScalef(1.25f, 1.25f, 1.25f);
        glColor4ub(0, 0, 0, 255);
    }
    if (how == CS_IMM)
    {
        glBegin(GL_TRIANGLES);
        for (i = 0; i < 36; i++)
        {
            if (!shell)
                glColor4ub(cs_c[i * 4], cs_c[i * 4 + 1], cs_c[i * 4 + 2], cs_c[i * 4 + 3]);
            glNormal3f(cs_n[i * 3], cs_n[i * 3 + 1], cs_n[i * 3 + 2]);
            glVertex3f(cs_v[i * 3], cs_v[i * 3 + 1], cs_v[i * 3 + 2]);
        }
        glEnd();
    }
    else
    {
        glEnableClientState(GL_VERTEX_ARRAY);
        if (!s_csarchipel)
            glEnableClientState(GL_NORMAL_ARRAY);
        if (shell)
            glDisableClientState(GL_COLOR_ARRAY);
        else
            glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, (shell && s_csarchipel) ? cs_sv : cs_v);
        glNormalPointer(GL_FLOAT, 0, cs_n);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cs_c);
        if (how == CS_LOCK)
            glLockArrays(0, 36);
        if (how == CS_ELEM)
            glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_SHORT, cs_i);
        else
            glDrawArrays(GL_TRIANGLES, 0, 36);
        if (how == CS_LOCK)
            glUnlockArrays();
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
    }
    if (shell)
        glPopMatrix();
}

static void CsPair(int how)
{
    glCullFace(GL_FRONT);
    CsObject(how, TRUE);
    glCullFace(GL_BACK);
    CsObject(how, FALSE);
}

/* Archipel's sea, before the models with culling off: a locked strip with a
 * colour array, in the bottom left corner */
static void CsSea(void)
{
    static GLfloat sv[4 * 3] = { -5, -5, -10,   -5, -3, -10,   -3, -5, -10,   -3, -3, -10 };
    static GLubyte sc[4 * 4] = { 0, 80, 140, 255,  0, 80, 140, 255,  0, 80, 140, 255,  0, 80, 140, 255 };

    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_CULL_FACE);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, sv);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, sc);
    glLockArrays(0, 4);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glUnlockArrays();
    glDisableClientState(GL_COLOR_ARRAY);
    glEnable(GL_CULL_FACE);
    glPopMatrix();
}

/* and its HUD after them: culling off, a texture, no fog; bottom right */
static void CsHud(void)
{
    GLuint t = GrayTex(200);

    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glEnable(GL_TEXTURE_2D);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, (GLdouble) S, (GLdouble) S, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(108.0f, 108.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f(124.0f, 108.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f(124.0f, 124.0f, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(108.0f, 124.0f, 0.0f);
    glEnd();
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &t);
    glEnable(GL_CULL_FACE);
}

/* light: 0 none, 1 the shader's one light, 2 plus a black GL_LIGHT1 (the CPU
 * path); fog: 1 linear from 50 to 100, so it adds nothing at 6; 2 Archipel's
 * (from 0.3 far to far, here 6 to 20, black so the shell stays black) with its
 * sea before the models and its HUD after them */
static void CsScene(const char *what, int how, int light, BOOL flat, int fog, GLuint list)
{
    static GLfloat fogblack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    char t[64];

    glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-1.0, 1.0, -1.0, 1.0, 2.0, 20.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    if (light)
    {
        LightFromViewer();
        if (light == 2)
            DarkLight1();
        glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
        glEnable(GL_COLOR_MATERIAL);
    }
    if (fog)
    {
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogf(GL_FOG_START, fog == 2 ? 6.0f : 50.0f);
        glFogf(GL_FOG_END, fog == 2 ? 20.0f : 100.0f);
        glFogfv(GL_FOG_COLOR, fogblack);
        glEnable(GL_FOG);
    }
    glTranslatef(0.0f, 0.0f, -6.0f);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glShadeModel(flat ? GL_FLAT : GL_SMOOTH);
    s_csarchipel = (BOOL) (fog == 2);
    if (fog == 2)
        CsSea();
    if (list != 0)
        glCallList(list);
    else
        CsPair(how);
    if (fog == 2)
        CsHud();
    s_csarchipel = FALSE;
    Show();
    glShadeModel(GL_SMOOTH);
    glDisable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDepthFunc(GL_LESS);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);
    glDisable(GL_LIGHT1);

    /* window x: the cube's front face reaches 64 +- 25.6, the shell's near
     * edge 64 +- 33.7; y is the middle row */
    strcpy(t, "cullshell ");
    strncat(t, what, 30);
    strcat(t, ": middle red");
    Want(t, 64, 64, 1.0f, 0.0f, 0.0f);
    strcpy(t, "cullshell ");
    strncat(t, what, 30);
    strcat(t, ": ring black");
    Want(t, 94, 64, 0.0f, 0.0f, 0.0f);
    strcpy(t, "cullshell ");
    strncat(t, what, 30);
    strcat(t, ": corner blue");
    Want(t, 4, 4, 0.0f, 0.0f, 1.0f);
}

/* one quad facing the viewer, in perspective, unlit */
static void CsQuad(const char *what, GLenum front, GLenum cull, BOOL arrays, float r, float g, float b)
{
    static GLfloat qv[4 * 3] = { -1, -1, 0,   1, -1, 0,   1, 1, 0,   -1, 1, 0 };

    glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-1.0, 1.0, -1.0, 1.0, 2.0, 20.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0.0f, 0.0f, -4.0f);
    glFrontFace(front);
    glEnable(GL_CULL_FACE);
    glCullFace(cull);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    if (arrays)
    {
        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, qv);
        glDrawArrays(GL_QUADS, 0, 4);
        glDisableClientState(GL_VERTEX_ARRAY);
    }
    else
        AQuad(-1.0f, -1.0f, 1.0f, 1.0f);
    Show();
    glDisable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    Want(what, 64, 64, r, g, b);
}

static void CullShellCase(void)
{
    GLuint l;

    Reset();
    CsBuild();

    /* the plain rule first: a counter-clockwise quad is a front face */
    CsQuad("cullshell: quad, cull GL_BACK: drawn", GL_CCW, GL_BACK, FALSE, 1.0f, 1.0f, 1.0f);
    CsQuad("cullshell: quad, cull GL_FRONT: gone", GL_CCW, GL_FRONT, FALSE, 0.0f, 0.0f, 1.0f);
    CsQuad("cullshell: quad array, cull GL_FRONT: gone", GL_CCW, GL_FRONT, TRUE, 0.0f, 0.0f, 1.0f);
    CsQuad("cullshell: quad, GL_CW, cull GL_BACK: gone", GL_CW, GL_BACK, FALSE, 0.0f, 0.0f, 1.0f);
    CsQuad("cullshell: quad, GL_CW, cull GL_FRONT: drawn", GL_CW, GL_FRONT, FALSE, 1.0f, 1.0f, 1.0f);

    /* Archipel's own frame first (ArGL_FrameFixed): unlit, GL_FLAT, fog,
     * locked glDrawArrays, the shell inflated on the CPU, no normals, the sea
     * before and the HUD after with culling off */
    CsScene("archipel", CS_LOCK, 0, TRUE, 2, 0);
    CsScene("immediate", CS_IMM, 0, FALSE, 0, 0);
    CsScene("arrays", CS_ARR, 0, FALSE, 0, 0);
    CsScene("locked", CS_LOCK, 0, FALSE, 0, 0);
    CsScene("elements", CS_ELEM, 0, FALSE, 0, 0);
    CsScene("flat arrays", CS_ARR, 0, TRUE, 0, 0);
    CsScene("flat locked", CS_LOCK, 0, TRUE, 0, 0);
    CsScene("flat fog locked", CS_LOCK, 0, TRUE, 1, 0);
    CsScene("lit arrays", CS_ARR, 1, FALSE, 0, 0);
    CsScene("lit cpu arrays", CS_ARR, 2, FALSE, 0, 0);
    CsScene("lit flat fog locked", CS_LOCK, 1, TRUE, 1, 0);

    l = glGenLists(1);
    glNewList(l, GL_COMPILE);
    CsPair(CS_IMM);
    glEndList();
    CsScene("list immediate", CS_IMM, 0, FALSE, 0, l);
    glDeleteLists(l, 1);

    /* KNOWN GAP, fails on b519 and on the 2026-12-03 build alike: the shell's
     * lists run glDrawArrays at once when compiled instead of keeping the
     * vertices as GL 1.1 does (dlist_shell.c, its header says so), so the
     * replay draws nothing. Not Archipel's path (no lists there). */
    l = glGenLists(1);
    glNewList(l, GL_COMPILE);
    CsPair(CS_ARR);
    glEndList();
    CsScene("list arrays (known gap)", CS_ARR, 0, FALSE, 0, l);
    glDeleteLists(l, 1);

    Reset();
}

/* --- fogcol ----------------------------------------------------------------------- */

/* Archipel's islands (PiStorm3D defect candidate 22, CarrierCommand
 * 2026-12-04): a byte colour array, R,G,B,A in memory, under GL_SMOOTH with
 * linear fog, locked glDrawArrays(GL_TRIANGLES) -- grass green (80,160,25)
 * came out steel blue on b519. One quad facing the viewer at eye distance d,
 * fog from 6 to 20 towards (0.5, 0.6, 0.7): GL's f = (20 - d) / 14, clamped,
 * the colour f * C + (1 - f) * fog. d 4: the colour itself; 13: half way;
 * 30: the fog colour. A channel order mistake shows in every one of them,
 * a fog factor mistake in the last two. */
static void FcQuad(float d, BOOL arrays)
{
    static GLfloat fv[6 * 3];
    static GLubyte fc[6 * 4];
    float h = d * 0.2f;
    int i;

    fv[0] = -h; fv[1] = -h;   fv[3] = h; fv[4] = -h;   fv[6] = h; fv[7] = h;
    fv[9] = -h; fv[10] = -h;  fv[12] = h; fv[13] = h;  fv[15] = -h; fv[16] = h;
    for (i = 0; i < 6; i++)
    {
        fv[i * 3 + 2] = -d;
        fc[i * 4 + 0] = 80;
        fc[i * 4 + 1] = 160;
        fc[i * 4 + 2] = 25;
        fc[i * 4 + 3] = 255;
    }
    if (arrays)
    {
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, fv);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, fc);
        glLockArrays(0, 6);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glUnlockArrays();
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
    }
    else
    {
        glBegin(GL_TRIANGLES);
        for (i = 0; i < 6; i++)
        {
            glColor4ub(fc[i * 4], fc[i * 4 + 1], fc[i * 4 + 2], fc[i * 4 + 3]);
            glVertex3f(fv[i * 3], fv[i * 3 + 1], fv[i * 3 + 2]);
        }
        glEnd();
    }
}

static void FcOne(const char *what, float d, BOOL arrays, BOOL fog)
{
    static GLfloat fogc[4] = { 0.5f, 0.6f, 0.7f, 1.0f };
    float f;

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-1.0, 1.0, -1.0, 1.0, 2.0, 40.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glShadeModel(GL_SMOOTH);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    if (fog)
    {
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogf(GL_FOG_START, 6.0f);
        glFogf(GL_FOG_END, 20.0f);
        glFogfv(GL_FOG_COLOR, fogc);
        glEnable(GL_FOG);
    }
    FcQuad(d, arrays);
    Show();
    glDisable(GL_FOG);
    glDisable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);

    f = fog ? (20.0f - d) / 14.0f : 1.0f;
    if (f > 1.0f)
        f = 1.0f;
    if (f < 0.0f)
        f = 0.0f;
    Want(what, 64, 64, f * (80.0f / 255.0f) + (1.0f - f) * fogc[0], f * (160.0f / 255.0f) + (1.0f - f) * fogc[1],
         f * (25.0f / 255.0f) + (1.0f - f) * fogc[2]);
}

static void FogColCase(void)
{
    Reset();
    FcOne("fogcol: no fog, arrays, d 13: the colour", 13.0f, TRUE, FALSE);
    FcOne("fogcol: fog, arrays, d 4: the colour", 4.0f, TRUE, TRUE);
    FcOne("fogcol: fog, arrays, d 13: half way", 13.0f, TRUE, TRUE);
    FcOne("fogcol: fog, arrays, d 30: the fog colour", 30.0f, TRUE, TRUE);
    FcOne("fogcol: fog, immediate, d 4: the colour", 4.0f, FALSE, TRUE);
    FcOne("fogcol: fog, immediate, d 13: half way", 13.0f, FALSE, TRUE);
    Reset();
}

/* --- flatcolour ------------------------------------------------------------------- */

/* What the flat shaders draw in (backend.fixed_color) must be the current
 * colour: GL's initial white before any glColor (the backend's set-up made it
 * 0, transparent black), and the current colour again after a scissored
 * glClear (its quad is drawn in the clear colour, and only CurrentColor was
 * put back). Seen through draws that take it as it is: a GL_POLYGON whose
 * first vertex has the current colour, and locked GL_TRIANGLES without a
 * colour array. Runs first on the fresh context, before anything sets a
 * colour. */
static void FlcPoly(void)
{
    glBegin(GL_POLYGON);
    DQuad(8.0f, 8.0f, 56.0f, 56.0f);
    glEnd();
}

static void FlcLocked(void)
{
    static GLfloat lv[4 * 3] = { 72, 8, 0,   120, 8, 0,   120, 56, 0,   72, 56, 0 };
    static GLushort li[6] = { 0, 1, 2, 0, 2, 3 };

    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, lv);
    glLockArrays(0, 4);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, li);
    glUnlockArrays();
    glDisableClientState(GL_VERTEX_ARRAY);
}

static void FlatColourCase(void)
{
    glShadeModel(GL_FLAT);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    FlcPoly();
    FlcLocked();
    Show();
    Want("flatcolour: no glColor yet, a polygon: white", 32, 32, 1.0f, 1.0f, 1.0f);
    Want("flatcolour: no glColor yet, locked triangles: white", 96, 32, 1.0f, 1.0f, 1.0f);

    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, S, S / 2);
    glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    FlcPoly();
    FlcLocked();
    Show();
    Want("flatcolour: after a scissored glClear, a polygon: green", 32, 32, 0.0f, 1.0f, 0.0f);
    Want("flatcolour: ... locked triangles: green", 96, 32, 0.0f, 1.0f, 0.0f);
    Want("flatcolour: ... the scissored clear: blue", 64, 100, 0.0f, 0.0f, 1.0f);
    glShadeModel(GL_SMOOTH);
}

/* flatlit (R): GL_FLAT with lighting -- each primitive in its provoking vertex's
 * LIT colour (GL 1.1 2.13.7). Colour material (ambient and diffuse from glColor),
 * one white directional light along the normal, no ambient anywhere: a vertex's
 * lit colour is its glColor. The lit draws were drawn smooth. */
static void FlatLitCase(void)
{
    static const GLfloat sq[4][2] = { { 0, 0 }, { 60, 0 }, { 60, 60 }, { 0, 60 } };
    static const GLfloat rgby[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 } };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    GLfloat v[6][2], c[6][3];
    int i;

    Reset();
    LitDefaults();
    Ortho();
    ClearErrors();      /* LitDefaults' glDisable(GL_NORMALIZE): refused by the base (defect 18) */
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, black);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_COLOR_MATERIAL);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHTING);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glShadeModel(GL_FLAT);

    /* two triangles: blue (vertex 2), yellow (vertex 5); the others red */
    v[0][0] = 0;  v[0][1] = 0;  v[1][0] = 60; v[1][1] = 0;  v[2][0] = 0;  v[2][1] = 60;
    v[3][0] = 60; v[3][1] = 0;  v[4][0] = 60; v[4][1] = 60; v[5][0] = 0;  v[5][1] = 60;
    for (i = 0; i < 6; i++)
    {
        c[i][0] = (i == 2) ? 0.0f : 1.0f;
        c[i][1] = (i == 5) ? 1.0f : 0.0f;
        c[i][2] = (i == 2) ? 1.0f : 0.0f;
    }
    Begin();
    FlatOne(GL_TRIANGLES, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 6);
    /* a strip TL BL TR BR at x 64: triangle 1 blue (vertex 2), 2 yellow (vertex 3) */
    {
        static const int order[4] = { 0, 3, 1, 2 };
        for (i = 0; i < 4; i++)
        {
            v[i][0] = sq[order[i]][0] + 64.0f;
            v[i][1] = sq[order[i]][1];
            c[i][0] = rgby[i][0]; c[i][1] = rgby[i][1]; c[i][2] = rgby[i][2];
        }
        FlatOne(GL_TRIANGLE_STRIP, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
    }
    /* a fan at y 64: triangle 1 blue (vertex 2), 2 yellow (vertex 3) */
    for (i = 0; i < 4; i++)
    {
        v[i][0] = sq[i][0];
        v[i][1] = sq[i][1] + 64.0f;
    }
    FlatOne(GL_TRIANGLE_FAN, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
    /* a polygon at 64,64: its first vertex (red) */
    for (i = 0; i < 4; i++)
    {
        v[i][0] = sq[i][0] + 64.0f;
        v[i][1] = sq[i][1] + 64.0f;
    }
    FlatOne(GL_POLYGON, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
    Show();
    Want("flatlit: GL_TRIANGLES first, its third vertex (blue)", 12, 12, 0.0f, 0.0f, 1.0f);
    Want("flatlit: GL_TRIANGLES second, its third vertex (yellow)", 48, 48, 1.0f, 1.0f, 0.0f);
    Want("flatlit: strip, triangle 1 (blue)", 64 + 12, 12, 0.0f, 0.0f, 1.0f);
    Want("flatlit: strip, triangle 2 (yellow)", 64 + 48, 48, 1.0f, 1.0f, 0.0f);
    Want("flatlit: fan, triangle 1 (blue)", 48, 64 + 12, 0.0f, 0.0f, 1.0f);
    Want("flatlit: fan, triangle 2 (yellow)", 12, 64 + 48, 1.0f, 1.0f, 0.0f);
    Want("flatlit: polygon, its first vertex (red), a", 64 + 12, 64 + 12, 1.0f, 0.0f, 0.0f);
    Want("flatlit: polygon, its first vertex (red), b", 64 + 48, 64 + 48, 1.0f, 0.0f, 0.0f);

    /* quads: the fourth vertex (yellow), in both halves */
    Begin();
    for (i = 0; i < 4; i++)
    {
        v[i][0] = sq[i][0];
        v[i][1] = sq[i][1];
    }
    FlatOne(GL_QUADS, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
    /* a quad strip TL BL TR BR at x 64: its quad's vertex 3 (yellow) */
    {
        static const int order[4] = { 0, 3, 1, 2 };
        for (i = 0; i < 4; i++)
        {
            v[i][0] = sq[order[i]][0] + 64.0f;
            v[i][1] = sq[order[i]][1];
        }
        FlatOne(GL_QUAD_STRIP, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
    }
    Show();
    Want("flatlit: quad, its fourth vertex (yellow), a", 12, 12, 1.0f, 1.0f, 0.0f);
    Want("flatlit: quad, its fourth vertex (yellow), b", 48, 48, 1.0f, 1.0f, 0.0f);
    Want("flatlit: quad strip, vertex 3 (yellow), a", 64 + 12, 12, 1.0f, 1.0f, 0.0f);
    Want("flatlit: quad strip, vertex 3 (yellow), b", 64 + 48, 48, 1.0f, 1.0f, 0.0f);

    /* lit and multitextured (two white textures, GL_MODULATE on both units):
     * the lit multitexture shaders read s0 t0 s1 t1, then the colour */
    {
        GLuint tx0, tx1;

        tx1 = RgbaTex(255, 255, 255);
        tx0 = RgbaTex(255, 255, 255);
        glActiveTextureARB(GL_TEXTURE1_ARB);
        glBindTexture(GL_TEXTURE_2D, tx1);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnable(GL_TEXTURE_2D);
        glActiveTextureARB(GL_TEXTURE0_ARB);
        glBindTexture(GL_TEXTURE_2D, tx0);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnable(GL_TEXTURE_2D);
        v[0][0] = 0;  v[0][1] = 0;  v[1][0] = 60; v[1][1] = 0;  v[2][0] = 0;  v[2][1] = 60;
        v[3][0] = 60; v[3][1] = 0;  v[4][0] = 60; v[4][1] = 60; v[5][0] = 0;  v[5][1] = 60;
        for (i = 0; i < 6; i++)
        {
            c[i][0] = (i == 2) ? 0.0f : 1.0f;
            c[i][1] = (i == 5) ? 1.0f : 0.0f;
            c[i][2] = (i == 2) ? 1.0f : 0.0f;
        }
        Begin();
        glBegin(GL_TRIANGLES);
        for (i = 0; i < 6; i++)
        {
            glColor4f(c[i][0], c[i][1], c[i][2], 1.0f);
            glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.5f, 0.5f);
            glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.5f, 0.5f);
            glVertex3f(v[i][0], v[i][1], 0.0f);
        }
        glEnd();
        /* the control: lit, multitextured, smooth, every vertex green */
        glShadeModel(GL_SMOOTH);
        glBegin(GL_TRIANGLES);
        for (i = 0; i < 6; i++)
        {
            glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
            glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.5f, 0.5f);
            glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.5f, 0.5f);
            glVertex3f(v[i][0] + 64.0f, v[i][1], 0.0f);
        }
        glEnd();
        glShadeModel(GL_FLAT);
        Show();
        Want("flatlit: multitextured, triangle 1 (blue)", 12, 12, 0.0f, 0.0f, 1.0f);
        Want("flatlit: multitextured, triangle 2 (yellow)", 48, 48, 1.0f, 1.0f, 0.0f);
        Want("flatlit: multitextured control, smooth green: green", 64 + 30, 30, 0.0f, 1.0f, 0.0f);
        glActiveTextureARB(GL_TEXTURE1_ARB);
        glDisable(GL_TEXTURE_2D);
        glActiveTextureARB(GL_TEXTURE0_ARB);
        glDisable(GL_TEXTURE_2D);
        glDeleteTextures(1, &tx0);
        glDeleteTextures(1, &tx1);
    }

    /* the test's own control: lit and smooth, every vertex green -- the light
     * gives each vertex its glColor */
    glShadeModel(GL_SMOOTH);
    Begin();
    for (i = 0; i < 4; i++)
    {
        v[i][0] = sq[i][0];
        v[i][1] = sq[i][1];
        c[i][0] = 0.0f; c[i][1] = 1.0f; c[i][2] = 0.0f;
    }
    FlatOne(GL_QUADS, (const GLfloat (*)[2]) v, (const GLfloat (*)[3]) c, 4);
    Show();
    Want("flatlit: control, lit smooth green quad: green", 30, 30, 0.0f, 1.0f, 0.0f);
    WantInt("flatlit: GL error", (LONG) glGetError(), (LONG) GL_NO_ERROR);

    glDisable(GL_COLOR_MATERIAL);
    LitDefaults();
    Reset();
}

/* flatpl (R): points and lines under GL_FLAT with per-vertex colours: a point in
 * its own colour, a segment in its provoking vertex's -- the second of the
 * segment, vertex 0 for a loop's closing one (GL 1.1 table 2.8). Both took the
 * current colour. Lines 3 pixels wide, points 5. */
static void FlatPlCase(void)
{
    Reset();
    glShadeModel(GL_FLAT);
    glLineWidth(3.0f);
    glPointSize(5.0f);
    Begin();
    /* points: red, then green (the current colour green after them) */
    glBegin(GL_POINTS);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glVertex3f(10.5f, 10.5f, 0.0f);
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glVertex3f(30.5f, 10.5f, 0.0f);
    glEnd();
    /* GL_LINES: (red, green) green, (green, blue) blue */
    glBegin(GL_LINES);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glVertex3f(4.0f, 30.5f, 0.0f);
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glVertex3f(60.0f, 30.5f, 0.0f);
    glVertex3f(4.0f, 40.5f, 0.0f);
    glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
    glVertex3f(60.0f, 40.5f, 0.0f);
    glEnd();
    /* a strip red, green, blue: segment 1 green, segment 2 blue */
    glBegin(GL_LINE_STRIP);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glVertex3f(70.0f, 10.5f, 0.0f);
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glVertex3f(120.0f, 10.5f, 0.0f);
    glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
    glVertex3f(120.5f, 60.0f, 0.0f);
    glEnd();
    /* a loop red, green, blue around a box: the closing segment (back to
     * vertex 0) red */
    glBegin(GL_LINE_LOOP);
    glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
    glVertex3f(70.5f, 80.0f, 0.0f);
    glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
    glVertex3f(70.5f, 120.0f, 0.0f);
    glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
    glVertex3f(120.0f, 120.5f, 0.0f);
    glEnd();
    Show();
    Want("flatpl: point 1 in its own colour (red)", 10, 10, 1.0f, 0.0f, 0.0f);
    Want("flatpl: point 2 in its own colour (green)", 30, 10, 0.0f, 1.0f, 0.0f);
    Want("flatpl: GL_LINES 1, its second vertex (green)", 30, 30, 0.0f, 1.0f, 0.0f);
    Want("flatpl: GL_LINES 2, its second vertex (blue)", 30, 40, 0.0f, 0.0f, 1.0f);
    Want("flatpl: strip segment 1 (green)", 95, 10, 0.0f, 1.0f, 0.0f);
    Want("flatpl: strip segment 2 (blue)", 120, 35, 0.0f, 0.0f, 1.0f);
    Want("flatpl: loop segment 1 (green)", 70, 100, 0.0f, 1.0f, 0.0f);
    Want("flatpl: loop closing segment, vertex 0 (red)", 95, 100, 1.0f, 0.0f, 0.0f);
    WantInt("flatpl: GL error", (LONG) glGetError(), (LONG) GL_NO_ERROR);
    glLineWidth(1.0f);
    glPointSize(1.0f);
    glShadeModel(GL_SMOOTH);
    Reset();
}

/* minfilter (R): a 64x64 texture with a mip chain (level 0 red, 1 green, the rest
 * blue) drawn at 32x32 (lambda 1): GL_NEAREST and GL_LINEAR minify from level 0
 * only (GL 1.1 3.8.8; the base read level 1); the mipmap filters read level 1;
 * magnified, level 0 under every min filter. */
static GLuint MipTex(void)
{
    static GLubyte buf[64 * 64 * 4];
    GLuint t;
    int lv, sz, i;

    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    for (lv = 0, sz = 64; sz >= 1; lv++, sz /= 2)
    {
        for (i = 0; i < sz * sz; i++)
        {
            buf[i * 4 + 0] = (GLubyte) ((lv == 0) ? 255 : 0);
            buf[i * 4 + 1] = (GLubyte) ((lv == 1) ? 255 : 0);
            buf[i * 4 + 2] = (GLubyte) ((lv >= 2) ? 255 : 0);
            buf[i * 4 + 3] = 255;
        }
        glTexImage2D(GL_TEXTURE_2D, lv, GL_RGBA, sz, sz, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf);
    }
    return t;
}

static void MinQuad(GLenum minf, GLfloat x, GLfloat y, GLfloat w, GLfloat tmax)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint) minf);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(x, y, 0.0f);
    glTexCoord2f(tmax, 0.0f); glVertex3f(x + w, y, 0.0f);
    glTexCoord2f(tmax, tmax); glVertex3f(x + w, y + w, 0.0f);
    glTexCoord2f(0.0f, tmax); glVertex3f(x, y + w, 0.0f);
    glEnd();
}

static void MinFilterCase(void)
{
    GLuint t;

    Reset();
    ClearErrors();
    glEnable(GL_TEXTURE_2D);
    t = MipTex();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    Begin();
    MinQuad(GL_NEAREST, 0.0f, 0.0f, 32.0f, 1.0f);
    MinQuad(GL_LINEAR, 32.0f, 0.0f, 32.0f, 1.0f);
    MinQuad(GL_NEAREST_MIPMAP_NEAREST, 64.0f, 0.0f, 32.0f, 1.0f);
    MinQuad(GL_LINEAR_MIPMAP_NEAREST, 96.0f, 0.0f, 32.0f, 1.0f);
    /* magnified 8x (a 4x4 corner on 32x32) */
    MinQuad(GL_LINEAR_MIPMAP_LINEAR, 0.0f, 64.0f, 32.0f, 1.0f / 16.0f);
    MinQuad(GL_LINEAR, 32.0f, 64.0f, 32.0f, 1.0f / 16.0f);
    Show();
    Want("minfilter: minified, GL_NEAREST: level 0 (red)", 16, 16, 1.0f, 0.0f, 0.0f);
    Want("minfilter: minified, GL_LINEAR: level 0 (red)", 48, 16, 1.0f, 0.0f, 0.0f);
    Want("minfilter: minified, NEAREST_MIPMAP_NEAREST: level 1", 80, 16, 0.0f, 1.0f, 0.0f);
    Want("minfilter: minified, LINEAR_MIPMAP_NEAREST: level 1", 112, 16, 0.0f, 1.0f, 0.0f);
    Want("minfilter: magnified, LINEAR_MIPMAP_LINEAR: level 0", 16, 80, 1.0f, 0.0f, 0.0f);
    Want("minfilter: magnified, GL_LINEAR: level 0", 48, 80, 1.0f, 0.0f, 0.0f);
    WantInt("minfilter: GL error", (LONG) glGetError(), (LONG) GL_NO_ERROR);
    glDeleteTextures(1, &t);
    Reset();
}

/* texbase (R): GL_REPLACE/GL_DECAL by the texture's base format (GL 1.1 table
 * 3.18), blended SRC_ALPHA/ONE_MINUS_SRC_ALPHA over black so the alpha shows:
 * ALPHA keeps the fragment's colour, RGB and LUMINANCE keep its alpha, an
 * INTENSITY texture is (I,I,I,I). The base took white for the colour and 1 for
 * the alpha, and stored INTENSITY as luminance (GLBench tex.format.a8/i8). */
static GLuint OneTex(GLint internal, GLenum format, const GLubyte *texel)
{
    static GLubyte buf[4 * 4 * 4];
    GLuint t;
    int i, n, k;

    n = (format == GL_RGBA) ? 4 : (format == GL_RGB) ? 3 : 1;
    for (i = 0; i < 16; i++)
        for (k = 0; k < n; k++)
            buf[i * n + k] = texel[k];
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    Nearest();
    glTexImage2D(GL_TEXTURE_2D, 0, internal, 4, 4, 0, format, GL_UNSIGNED_BYTE, buf);
    return t;
}

static void TbQuad(GLuint t, GLenum env, GLfloat x, GLfloat y, GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
    glBindTexture(GL_TEXTURE_2D, t);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, (GLint) env);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(x, y, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f(x + 28.0f, y, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f(x + 28.0f, y + 28.0f, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(x, y + 28.0f, 0.0f);
    glEnd();
}

static void TexBaseCase(void)
{
    static const GLubyte a153[1] = { 153 }, l200[1] = { 200 };
    static const GLubyte red[3] = { 255, 0, 0 }, green[4] = { 0, 255, 0, 255 };
    GLuint ta, ti, trgb, tl, trgba;
    int pass;

    Reset();
    ClearErrors();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    ta = OneTex(GL_ALPHA, GL_ALPHA, a153);
    ti = OneTex(GL_INTENSITY, GL_LUMINANCE, a153);
    trgb = OneTex(GL_RGB, GL_RGB, red);
    tl = OneTex(GL_LUMINANCE, GL_LUMINANCE, l200);
    trgba = OneTex(GL_RGBA, GL_RGBA, green);
    for (pass = 0; pass < 2; pass++)
    {
        /* pass 0 flat (the colour words), pass 1 smooth (per-vertex colours) */
        glShadeModel(pass ? GL_SMOOTH : GL_FLAT);
        Begin();
        TbQuad(ta, GL_REPLACE, 0.0f, 0.0f, 0.2f, 0.4f, 0.9f, 1.0f);
        TbQuad(ti, GL_REPLACE, 32.0f, 0.0f, 0.2f, 0.4f, 0.9f, 1.0f);
        TbQuad(trgb, GL_REPLACE, 64.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f);
        TbQuad(tl, GL_REPLACE, 96.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.5f);
        TbQuad(trgba, GL_REPLACE, 0.0f, 32.0f, 1.0f, 1.0f, 1.0f, 0.5f);
        TbQuad(trgb, GL_DECAL, 32.0f, 32.0f, 1.0f, 1.0f, 1.0f, 0.5f);
        TbQuad(ta, GL_MODULATE, 64.0f, 32.0f, 0.2f, 0.4f, 0.9f, 1.0f);
        TbQuad(ti, GL_MODULATE, 96.0f, 32.0f, 1.0f, 1.0f, 1.0f, 1.0f);
        Show();
        Printf("texbase: %s\n", (LONG) (pass ? "smooth" : "flat"));
        Want("texbase: ALPHA, REPLACE: Cf x At (31 61 138)", 14, 14, 0.12f, 0.24f, 0.54f);
        Want("texbase: INTENSITY, REPLACE: I x I (92)", 46, 14, 0.36f, 0.36f, 0.36f);
        Want("texbase: RGB, REPLACE: texel x Af (128 0 0)", 78, 14, 0.5f, 0.0f, 0.0f);
        Want("texbase: LUMINANCE, REPLACE: L x Af (100)", 110, 14, 0.392f, 0.392f, 0.392f);
        Want("texbase: RGBA, REPLACE: the texel (control)", 14, 46, 0.0f, 1.0f, 0.0f);
        Want("texbase: RGB, DECAL: texel x Af (128 0 0)", 46, 46, 0.5f, 0.0f, 0.0f);
        Want("texbase: ALPHA, MODULATE: Cf x At (control)", 78, 46, 0.12f, 0.24f, 0.54f);
        Want("texbase: INTENSITY, MODULATE: I x I (92)", 110, 46, 0.36f, 0.36f, 0.36f);
    }
    WantInt("texbase: GL error", (LONG) glGetError(), (LONG) GL_NO_ERROR);
    glDeleteTextures(1, &ta);
    glDeleteTextures(1, &ti);
    glDeleteTextures(1, &trgb);
    glDeleteTextures(1, &tl);
    glDeleteTextures(1, &trgba);
    glShadeModel(GL_SMOOTH);
    Reset();
}

/* finish (R): glFinish renders the draws binned so far and waits for them (GL 1.1
 * section 5.5; it waited only for the previous frame's render), and the pass goes
 * on on top of them: colour and depth survive the split. The draws' GPU time is
 * measured against glReadPixels, which renders and waits the same way. */
#define FIN_N 600

static void FinQuads(int n, GLfloat a)
{
    int i;

    glColor4f(1.0f, 0.0f, 0.0f, a);
    for (i = 0; i < n; i++)
    {
        glBegin(GL_QUADS);
        glVertex3f(0.0f, 0.0f, 0.0f);
        glVertex3f((GLfloat) S, 0.0f, 0.0f);
        glVertex3f((GLfloat) S, (GLfloat) S, 0.0f);
        glVertex3f(0.0f, (GLfloat) S, 0.0f);
        glEnd();
    }
}

static void FinRect(GLfloat x0, GLfloat x1, GLfloat z, GLfloat r, GLfloat g, GLfloat b)
{
    glColor3f(r, g, b);
    glBegin(GL_QUADS);
    glVertex3f(x0, 0.0f, z);
    glVertex3f(x1, 0.0f, z);
    glVertex3f(x1, (GLfloat) S, z);
    glVertex3f(x0, (GLfloat) S, z);
    glEnd();
}

static void FinishCase(void)
{
    GLubyte px[4];
    ULONG t0, tf, tr;
    LONG r;
    BOOL ok;

    Reset();
    ClearErrors();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    tf = 0;
    tr = 0;
    for (r = 0; r < rounds; r++)
    {
        Show();
        glFinish();
        Begin();
        FinQuads(FIN_N, 0.02f);
        t0 = Ticks();
        glFinish();
        tf += Ticks() - t0;
        Show();
        glFinish();
        Begin();
        FinQuads(FIN_N, 0.02f);
        t0 = Ticks();
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        tr += Ticks() - t0;
    }
    Show();
    Note("finish: ticks in glFinish after the quads", (LONG) tf);
    Note("finish: ticks in glReadPixels after the quads", (LONG) tr);
    ok = (BOOL) (tr >= 5 && tf * 2 >= tr);
    Count(ok);
    Printf("%s %-52s %ld against %ld ticks\n", (LONG) (ok ? "PASS" : "FAIL"),
           (LONG) "finish: glFinish waits for the binned draws", (LONG) tf, (LONG) tr);

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    Begin();
    FinRect(0.0f, (GLfloat) S, 5.0f, 1.0f, 0.0f, 0.0f);
    glFinish();
    FinRect(0.0f, (GLfloat) (S / 2), -5.0f, 0.0f, 1.0f, 0.0f);
    FinRect((GLfloat) (S / 2), (GLfloat) S, 10.0f, 0.0f, 0.0f, 1.0f);
    Show();
    Want("finish: drawn before it, depth kept (far quad hidden)", 32, 64, 1.0f, 0.0f, 0.0f);
    Want("finish: drawn after it, on top", 96, 64, 0.0f, 0.0f, 1.0f);

    /* a benchmark's order: draw, glFinish, glClear, draw -- the clear stands */
    glDisable(GL_DEPTH_TEST);
    Begin();
    FinRect(0.0f, (GLfloat) S, 0.0f, 1.0f, 0.0f, 0.0f);
    glFinish();
    glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    FinRect(0.0f, (GLfloat) (S / 2), 0.0f, 0.0f, 1.0f, 0.0f);
    Show();
    Want("finish: then glClear: the clear colour (blue)", 96, 64, 0.0f, 0.0f, 1.0f);
    Want("finish: then glClear, a draw: on the clear (green)", 32, 64, 0.0f, 1.0f, 0.0f);
    WantInt("finish: GL error", (LONG) glGetError(), (LONG) GL_NO_ERROR);
    Reset();
}

/* subglu (R; one context, so direct mode): a drawing subtask's gluDisk while
 * the main task compiles a list goes into the list (it was lost: the
 * recorders look the context up by task, and the subtask had none on
 * record). */
static GLUquadricObj *s_sg_q;
static struct Task *s_sg_parent;
static LONG s_sg_sig = -1;
static volatile LONG s_sg_done;

static void SubGluEntry(void)
{
    gluDisk(s_sg_q, 0.0, 16.0, 16, 1);
    s_sg_done = 1;
    Signal(s_sg_parent, 1UL << s_sg_sig);
}

static void SubGluCase(void)
{
    struct Process *p;
    GLuint list;

    Reset();
    s_sg_q = gluNewQuadric();
    list = glGenLists(1);
    s_sg_sig = AllocSignal(-1);
    if (s_sg_q == NULL || list == 0 || s_sg_sig < 0)
    {
        WantInt("subglu: a quadric, a list name and a signal", 0, 1);
        goto done;
    }
    s_sg_parent = FindTask(NULL);
    s_sg_done = 0;
    glNewList(list, GL_COMPILE);
    glTranslatef(64.0f, 64.0f, 0.0f);
    p = CreateNewProcTags(NP_Entry, (ULONG) SubGluEntry, NP_Name, (ULONG) "P3DTest subglu",
                          NP_StackSize, 16384, TAG_DONE);
    if (p != NULL)
        Wait(1UL << s_sg_sig);
    glEndList();
    Delay(5);                                   /* the subtask returns and goes */
    WantInt("subglu: the subtask ran", (LONG) s_sg_done, 1);
    Begin();
    glColor4f(1.0f, 1.0f, 0.0f, 1.0f);
    glCallList(list);
    glLoadIdentity();
    Show();
    Want("subglu: the subtask's gluDisk in the list (yellow)", 64 + 8, 64, 1.0f, 1.0f, 0.0f);
    Want("subglu: ... at the list's translation only", 20, 20, 0.0f, 0.0f, 0.0f);
done:
    if (list != 0)
        glDeleteLists(list, 1);
    if (s_sg_q != NULL)
        gluDeleteQuadric(s_sg_q);
    if (s_sg_sig >= 0)
        FreeSignal(s_sg_sig);
    s_sg_q = NULL;
    s_sg_sig = -1;
    Reset();
}

/* longcall + lateopen (R; two P3DTest programs): "longcall" runs a list of
 * about four seconds (CPU matrix calls only) in direct mode, with ENV:P3DLong
 * set while it runs; "lateopen", started beside it, makes its first context
 * once ENV:P3DLong is there and writes the tick its create returned to
 * ENV:P3DLongB. The create must wait for the list to end: the replay calls the
 * backend direct, and the maker only waits half a second for a direct call. */
static void UDec(char *p, ULONG v)
{
    char t[12];
    int n = 0;

    do
    {
        t[n++] = (char) ('0' + v % 10);
        v /= 10;
    } while (v != 0 && n < 11);
    while (n > 0)
        *p++ = t[--n];
    *p = 0;
}

/* ENV:P3DLongB's tick: unsigned (ticks since 1978 pass 2^31 -- StrToLong
 * made them negative) */
static ULONG UParse(const char *p)
{
    ULONG v = 0;

    while (*p >= '0' && *p <= '9')
        v = v * 10 + (ULONG) (*p++ - '0');
    return v;
}

/* longgeo's list: 2000 one-triangle blocks in the top left corner */
static void LongGeoBlocks(void)
{
    LONG i;

    for (i = 0; i < 2000; i++)
    {
        glBegin(GL_TRIANGLES);
        glVertex3f(0.0f, 0.0f, 0.0f);
        glVertex3f(2.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, 2.0f, 0.0f);
        glEnd();
    }
}

static void LongCallCase(BOOL geo)
{
    GLuint base;
    ULONG t0, t1, dt, tb;
    LONG n, i;
    char buf[24];

    Reset();
    base = glGenLists(3);
    if (base == 0)
    {
        WantInt("longcall: list names", 0, 1);
        return;
    }
    if (geo)
    {
        /* blocks only, each replayed as a draw; base + 1 is one such list */
        glNewList(base + 1, GL_COMPILE);
        LongGeoBlocks();
        glEndList();
    }
    else
    {
        glNewList(base, GL_COMPILE);
        for (i = 0; i < 1000; i++)
            glRotatef(0.001f, 0.0f, 0.0f, 1.0f);
        glEndList();
        glNewList(base + 1, GL_COMPILE);
        for (i = 0; i < 100; i++)
            glCallList(base);
        glEndList();
    }
    glPushMatrix();
    t0 = Ticks();
    glCallList(base + 1);
    dt = Ticks() - t0;
    glPopMatrix();
    /* about 200 ticks in all: well past the other program's create (some 75
     * ticks beside this one), well inside its five-second wait for the lock */
    n = 200 / (LONG) (dt > 0 ? dt : 1);
    if (n < 2)
        n = 2;
    if (n > 1000)
        n = 1000;
    if (geo)
    {
        /* the blocks themselves, n times over: a list calling a list is not
         * recorded on every library; 100 ticks in all, 200,000 blocks at most */
        n = 100 / (LONG) (dt > 0 ? dt : 1);
        if (n < 2)
            n = 2;
        if (n > 100)
            n = 100;
        Note("longgeo: ticks for 2000 one-triangle blocks from a list", (LONG) dt);
        glNewList(base + 2, GL_COMPILE);
        for (i = 0; i < n; i++)
            LongGeoBlocks();
        glEndList();
    }
    else
    {
        Note("longcall: ticks for 100,000 glRotatef from a list", (LONG) dt);
        glNewList(base + 2, GL_COMPILE);
        for (i = 0; i < n; i++)
            glCallList(base + 1);
        glEndList();
    }

    /* the other program at its create first (ENV:P3DReady): its start-up
     * takes a second or two beside this one's CPU load */
    for (i = 0; i < 1500; i++)
    {
        if (GetVar((STRPTR) "P3DReady", (STRPTR) buf, sizeof(buf), GVF_GLOBAL_ONLY) > 0)
            break;
        Delay(1);
    }
    DeleteVar((STRPTR) "P3DReady", GVF_GLOBAL_ONLY);
    if (i >= 1500)
    {
        WantInt("longcall: the other program ready (ENV:P3DReady)", 0, 1);
        glDeleteLists(base, 3);
        Reset();
        return;
    }
    DeleteVar((STRPTR) "P3DLongB", GVF_GLOBAL_ONLY);
    SetVar((STRPTR) "P3DLong", (STRPTR) "1", 1, GVF_GLOBAL_ONLY);
    glPushMatrix();
    t0 = Ticks();
    glCallList(base + 2);
    t1 = Ticks();
    glPopMatrix();
    DeleteVar((STRPTR) "P3DLong", GVF_GLOBAL_ONLY);
    Printf("longcall: the long list ran from tick %lu to %lu (%ld ticks)\n", t0, t1, (LONG) (t1 - t0));

    tb = 0;
    for (i = 0; i < 600; i++)
    {
        if (GetVar((STRPTR) "P3DLongB", (STRPTR) buf, sizeof(buf), GVF_GLOBAL_ONLY) > 0)
        {
            tb = UParse(buf);
            break;
        }
        Delay(1);
    }
    DeleteVar((STRPTR) "P3DLongB", GVF_GLOBAL_ONLY);
    Printf("longcall: the other program's create returned at tick %lu\n", tb);
    WantInt("longcall: the other program made its context", (LONG) (tb != 0), 1);
    WantInt("longcall: its create waited for the list to end", (LONG) (tb != 0 && tb >= t1), 1);
    glDeleteLists(base, 3);
    Reset();
}

/* lateopen: the first context of this program, made while "longcall" runs its
 * list (main, before the program's own context) */
static void LateOpenCase(void)
{
    char buf[24];
    ULONG ts, te;
    BOOL ok;
    LONG i;

    SetVar((STRPTR) "P3DReady", (STRPTR) "1", 1, GVF_GLOBAL_ONLY);
    for (i = 0; i < 1500; i++)
    {
        if (GetVar((STRPTR) "P3DLong", (STRPTR) buf, sizeof(buf), GVF_GLOBAL_ONLY) > 0)
            break;
        Delay(1);
    }
    if (i >= 1500)
    {
        WantInt("lateopen: the other program's long list seen (ENV:P3DLong)", 0, 1);
        return;
    }
    Delay(5);
    ts = Ticks();
    ok = (BOOL) (mglCreateContextFromBitMap(bm) != NULL);
    te = Ticks();
    UDec(buf, ok ? te : 0);
    SetVar((STRPTR) "P3DLongB", (STRPTR) buf, -1, GVF_GLOBAL_ONLY);
    Printf("lateopen: create from tick %lu to %lu: %s\n", ts, te, (LONG) (ok ? "a context" : "refused"));
    WantInt("lateopen: a context", (LONG) ok, 1);
    if (ok)
    {
        Reset();
        Begin();
        glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
        AQuad(0.0f, 0.0f, (GLfloat) S, (GLfloat) S);
        Show();
        Want("lateopen: it draws (green)", 64, 64, 0.0f, 1.0f, 0.0f);
        mglDeleteContext();
    }
}

/* cubes (R): GLExcess scene 7's load in small -- 1000 glutSolidCube a frame,
 * GL_FLAT, sphere-map texgen, a texture, exp2 fog, culling and depth -- for
 * ROUNDS frames; prints the ticks (a speed probe, no PASS/FAIL). */
static void CubesCase(void)
{
    static GLfloat fogc[4] = { 0.1f, 0.2f, 0.3f, 1.0f };
    GLuint t;
    ULONG t0, dt;
    LONG f, x, y, z;

    Reset();
    t = GrayTex(200);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45.0, 1.0, 0.1, 100.0);
    glMatrixMode(GL_MODELVIEW);
    glShadeModel(GL_FLAT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
    glFogf(GL_FOG_MODE, GL_EXP2);
    glFogf(GL_FOG_DENSITY, 0.025f);
    glFogfv(GL_FOG_COLOR, fogc);
    glEnable(GL_FOG);
    glColor4ub(255, 255, 255, 128);
    t0 = Ticks();
    for (f = 0; f < rounds; f++)
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glLoadIdentity();
        gluLookAt(5.0, 5.0, -3.0, 10.0, 10.0, 10.0, 0.0, 1.0, 0.0);
        for (x = 0; x < 10; x++)
            for (y = 0; y < 10; y++)
                for (z = 0; z < 10; z++)
                {
                    glPushMatrix();
                    glTranslatef(8.0f + 0.4f * (GLfloat) x, 8.0f + 0.4f * (GLfloat) y, 8.0f + 0.4f * (GLfloat) z);
                    glRotatef((GLfloat) (f * 7 + x + y + z), (GLfloat) (x & 1), (GLfloat) (y & 1), 1.0f);
                    glutSolidCube(0.15);
                    glPopMatrix();
                }
        mglSwitchDisplay();
    }
    dt = Ticks() - t0;
    Printf("cubes: %ld frames of 1000 glutSolidCube in %ld ticks (%ld ms a frame)\n", rounds, (LONG) dt,
           (LONG) (dt * 20 / (ULONG) (rounds > 0 ? rounds : 1)));
    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    glShadeModel(GL_SMOOTH);
    glDeleteTextures(1, &t);
    Reset();
}

int main(void)
{
    struct RDArgs *rd;
    LONG args[3];
    ULONG id;
    BOOL opened, ctx;
    int rc;

    rc = RETURN_FAIL;
    opened = FALSE;
    ctx = FALSE;
    memset(args, 0, sizeof(args));
    rd = ReadArgs((CONST_STRPTR) TEMPLATE, args, NULL);
    if (rd == NULL)
    {
        PrintFault(IoErr(), (CONST_STRPTR) "P3DTest");
        return RETURN_ERROR;
    }
    wanted = (STRPTR *) args[0];
    if (args[1])
        rounds = *(LONG *) args[1];
    verbose = (BOOL) (args[2] != 0);
    IntuitionBase = (struct IntuitionBase *) OpenLibrary((CONST_STRPTR) "intuition.library", 39);
    GfxBase = (struct GfxBase *) OpenLibrary((CONST_STRPTR) "graphics.library", 39);
    P96Base = OpenLibrary((CONST_STRPTR) "Picasso96API.library", 2);
    if (IntuitionBase == NULL || GfxBase == NULL || P96Base == NULL)
        goto out;
    if (!MiniGLOpen())
    {
        Printf("P3DTest: minigl.library did not open\n");
        goto out;
    }
    opened = TRUE;
    Printf("P3DTest: %s\n", (LONG) "minigl.library open");
    id = p96BestModeIDTags(P96BIDTAG_NominalWidth, 800, P96BIDTAG_NominalHeight, 600,
                           P96BIDTAG_Depth, 32, P96BIDTAG_FormatsAllowed, RGBFF_B8G8R8A8, TAG_DONE);
    scr = (id != (ULONG) INVALID_ID)
        ? p96OpenScreenTags(P96SA_DisplayID, id, P96SA_Width, 800, P96SA_Height, 600,
                            P96SA_Depth, 32, P96SA_Title, (ULONG) "P3DTest", TAG_DONE)
        : NULL;
    if (scr == NULL)
    {
        Printf("P3DTest: no 32-bit screen\n");
        goto out;
    }
    win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG) scr, WA_Left, 40, WA_Top, 40,
                         WA_InnerWidth, S, WA_InnerHeight, S, WA_Title, (ULONG) "P3DTest",
                         WA_DragBar, TRUE, WA_Activate, TRUE, TAG_DONE);
    bm = (win != NULL) ? AllocBitMap(S, S, 32, BMF_MINPLANES, scr->RastPort.BitMap) : NULL;
    if (bm == NULL)
    {
        Printf("P3DTest: no window or bitmap\n");
        goto out;
    }
    InitRastPort(&rp);
    rp.BitMap = bm;

    /* contexts of their own first: the library has one context at a time */
    if (Selected("bmfmt", TRUE))
        BmFmtCase();
    if (Selected("window", FALSE))
        WindowCase();
    if (Selected("cachefast", FALSE))
        CacheFastCase();
    if (Selected("cachedirect", FALSE))
        CacheDirectCase();
    if (Selected("ctxleak", FALSE))
        CtxLeakCase();
    if (Selected("modes", FALSE))
        ModesCase();
    if (Selected("bm16a", FALSE))
        Bm16AlphaCase();
    if (Selected("lateopen", FALSE))
    {
        LateOpenCase();
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }
    if (Selected("panfix", FALSE))
    {
        PanFixCase();
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }
    if (Selected("pan", FALSE))
    {
        PanCase();
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }
    if (Selected("xdelete", FALSE) || Selected("xdeletew", FALSE))
    {
        XDeleteCase((BOOL)Selected("xdeletew", FALSE));
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }
    if (Selected("loop", FALSE))
    {
        LoopCase();
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }
    if (Selected("full", FALSE))
    {
        FullCase();
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }
    if (Selected("flatduo", FALSE))
    {
        FlatDuoCase();
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }
    if (Selected("duo", FALSE))
    {
        DuoCase();
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }
    /* R: a library probe (Herald asking which library is installed): open,
     * close, no context. Run beside "holder", whose pointer must survive. */
    if (Selected("probe", FALSE))
    {
        Printf("probe: library opened, closing without a context\n");
        rc = RETURN_OK;
        goto out;
    }
    /* R: a program that leaves WITHOUT mglDeleteContext (run beside "holder",
     * which must keep drawing): a bitmap context, three frames, then exit. The
     * context and its bitmap are left behind on purpose -- that is the case. */
    if (Selected("leaver", FALSE))
    {
        struct BitMap *lb = AllocBitMap(S, S, 32, BMF_MINPLANES, scr->RastPort.BitMap);
        int f;

        if (lb != NULL && mglCreateContextFromBitMap(lb))
        {
            Reset();
            for (f = 0; f < 3; f++)
            {
                glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                mglSwitchDisplay();
            }
            Delay(25);
            Printf("leaver: 3 frames drawn, leaving without mglDeleteContext\n");
            rc = RETURN_OK;
        }
        else
            Printf("leaver: no context\n");
        goto out;
    }
    if (Selected("intruder", FALSE))
    {
        IntruderCase();
        Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
        rc = (failed != 0) ? RETURN_WARN : RETURN_OK;
        goto out;
    }

    if (!mglCreateContextFromBitMap(bm))
    {
        Printf("P3DTest: no context\n");
        rc = 20;
        goto out;
    }
    ctx = TRUE;
    Printf("P3DTest: GL_RENDERER %s\n", (LONG) glGetString(GL_RENDERER));
    Ortho();
    /* first: it needs the context as created, before any glColor */
    if (Selected("flatcolour", FALSE))
        FlatColourCase();
    if (Selected("finish", FALSE))
        FinishCase();
    if (Selected("minfilter", FALSE))
        MinFilterCase();
    if (Selected("texbase", FALSE))
        TexBaseCase();
    if (Selected("mtex", FALSE))
        MtexColCase();
    if (Selected("mtexdbg", FALSE))
        MtexDbgCase();
    if (Selected("orthofog", FALSE))
        OrthoFogCase();
    if (Selected("mtexlit", FALSE))
        MtexLitCase();
    if (Selected("flatlit2", FALSE))
        FlatLit2Case();
    if (Selected("flattwo", FALSE))
        FlatTwoCase();
    if (Selected("specgate", FALSE))
        SpecGateCase();
    if (Selected("flatlit", FALSE))
        FlatLitCase();
    if (Selected("flatpl", FALSE))
        FlatPlCase();
    if (Selected("null", TRUE))
        NullCase();
    if (Selected("nullbig", FALSE))
        NullBigCase();
    if (Selected("enable", TRUE))
        EnableCase();
    if (Selected("quadline", TRUE))
        QuadLineCase();
    if (Selected("normarray", TRUE))
        NormArrayCase();
    if (Selected("twoside", TRUE))
        TwoSideCase();
    if (Selected("twoside2", TRUE))
    {
        s_cpulit = TRUE;
        TwoSideCase();
        s_cpulit = FALSE;
    }
    if (Selected("litcpu", TRUE))
        LitCpuCase();
    if (Selected("litcpu3", TRUE))
    {
        s_litmode = 1;
        LitCpuCase();
        s_litmode = 0;
    }
    if (Selected("litcpu4", TRUE))
    {
        s_litmode = 2;
        LitCpuCase();
        s_litmode = 0;
    }
    if (Selected("litcpu2", TRUE))
    {
        s_dimlight = TRUE;
        LitCpuCase();
        s_dimlight = FALSE;
    }
    if (Selected("vbuf", TRUE))
        VbufCase();
    if (Selected("vbuf2", FALSE))
        Vbuf2Case();
    if (Selected("add", TRUE))
        AddCase();
    if (Selected("add2", TRUE))
        Add2Case();
    if (Selected("swapset", FALSE))
        SwapSetCase();
    if (Selected("swapcheck", FALSE))
        SwapCheckCase();
    if (Selected("texswap", TRUE))
        TexSwapCase();
    if (Selected("lscape", FALSE))
        LscapeCase();
    if (Selected("cache", TRUE))
        CacheCase();
    if (Selected("texleak", TRUE))
        TexLeakCase();
    if (Selected("multi", FALSE))
        MultiCase();
    if (Selected("holder", FALSE))
        HolderCase();
    if (Selected("dlist", FALSE))
        DListCase();
    if (Selected("dlistspeed", FALSE))
        DListSpeedCase();
    if (Selected("flat", FALSE))
        FlatCase();
    if (Selected("dlsem", FALSE))
        DlSemCase();
    if (Selected("dlelems", FALSE))
        DlElemsCase();
    if (Selected("litshear", FALSE))
        LitShearCase();
    if (Selected("litinf", FALSE))
        LitInfCase();
    if (Selected("litmulti", FALSE))
        LitMultiCase();
    if (Selected("litatt", FALSE))
        LitAttCase();
    if (Selected("litpad", FALSE))
        LitPadCase();
    if (Selected("litspot", FALSE))
        LitSpotCase();
    if (Selected("litspot2", FALSE))
        LitSpot2Case();
    if (Selected("flatarr", FALSE))
        FlatArrCase();
    if (Selected("cullshell", FALSE))
        CullShellCase();
    if (Selected("fogcol", FALSE))
        FogColCase();
    if (Selected("subglu", FALSE))
        SubGluCase();
    if (Selected("longcall", FALSE))
        LongCallCase(FALSE);
    if (Selected("longgeo", FALSE))
        LongCallCase(TRUE);
    if (Selected("cubes", FALSE))
        CubesCase();
    mglDeleteContext();
    ctx = FALSE;
    Printf("P3DTest: %ld passed, %ld failed\n", passed, failed);
    rc = (failed != 0) ? RETURN_WARN : RETURN_OK;

out:
    if (ctx)
        mglDeleteContext();
    if (bm != NULL)
        FreeBitMap(bm);
    if (win != NULL)
        CloseWindow(win);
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
