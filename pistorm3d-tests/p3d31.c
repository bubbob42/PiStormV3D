/*
 * P3D31 -- minigl.library 31.0 cases that need 31.0's own entry points
 * (buffer objects, framebuffer objects). P3DTest is a 29.1 SDK client and
 * cannot call them; this one is built against the 31.0 SDK's headers and its
 * client import code (MiniGLOpen, the dispatch stub), with libnix.
 *
 *   litvbo  a lit grid from buffer objects (glDrawArrays, positions and
 *           normals in a GL_ARRAY_BUFFER: 31.0's direct path) under two
 *           lights, the second dim blue, against the same grid from glBegin
 *           (the gathers and the CPU lighting): the direct path must leave a
 *           draw the shader cannot light to the CPU
 *   fbo565  an R5G6B5PC target drawing into a framebuffer object: the object
 *           (an RGBA texture) has alpha, so GL_DST_ALPHA and
 *           GL_ONE_MINUS_DST_ALPHA read it; the 16-bit target's own rewrite
 *           (destination alpha as 1) is for the bitmap only
 *
 *   ilvn     glInterleavedArrays(GL_T2F_N3F_V3F), lit (its normals tilt the
 *           left half away from the light): from client memory, from a buffer
 *           object, and from that buffer after glBufferData grew it -- each
 *           against the same quad from glBegin
 *   spill    (named only: opens a 640x480 screen; ONLY on a library with the
 *           binner spill fix, core-35 -- without it the GPU breaks until a
 *           power cycle) one pass whose tile lists need megabytes: ~80,000
 *           long slivers (many tiles, few pixels), a green quad on top, then
 *           glReadPixels; then a light pass read back. With the spill cap
 *           large enough the heavy pass reads green; refused (a small cap),
 *           it is dropped -- and the light pass after it must still be right
 *   finbench (named only: opens a 640x480 screen) the cost of glFinish by
 *           where a frame calls it: none, after mglSwitchDisplay, before it,
 *           mid-frame -- 8 blended full-screen quads a frame, ms a frame
 *
 * P3D31 [CASE=name ...]   (no name: litvbo and fbo565)
 */

#include <exec/types.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <libraries/Picasso96.h>
#include <proto/Picasso96.h>
#include <proto/minigl.h>
#include <string.h>

#define S 128
#define LC_N 16
#define LC_STEP 4
#define LV_VERTS ((LC_N + 1) * 2)
#define TEMPLATE "CASE/M"

extern BOOL MiniGLOpen(void);

struct GfxBase *GfxBase;
struct Library *P96Base;

static STRPTR *wanted;
static LONG passed, failed;
static LONG tol = 6;
static ULONG lv_a[(S / LC_STEP) * (S / LC_STEP)];
static ULONG lv_c[(S / LC_STEP) * (S / LC_STEP)];
static GLfloat lv_buf[LC_N * LV_VERTS * 6];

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
    int i;

    if (wanted == NULL || wanted[0] == NULL)
        return TRUE;
    for (i = 0; wanted[i] != NULL; i++)
        if (Same((const char *) wanted[i], name))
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

static void SNPrintfOrCopy(char *dst, LONG size, const char *a, const char *b)
{
    LONG n = 0;

    while (*a && n < size - 1)
        dst[n++] = *a++;
    while (*b && n < size - 1)
        dst[n++] = *b++;
    dst[n] = 0;
}

static void WantPixel(struct RastPort *r, const char *what, LONG x, LONG y, LONG wr, LONG wg, LONG wb)
{
    ULONG px;
    LONG pr, pg, pb;
    BOOL ok;

    px = ReadRGB(r, x, y);
    pr = (LONG) ((px >> 16) & 0xff);
    pg = (LONG) ((px >> 8) & 0xff);
    pb = (LONG) (px & 0xff);
    ok = (BOOL) (Diff(pr, wr) <= tol && Diff(pg, wg) <= tol && Diff(pb, wb) <= tol);
    Count(ok);
    Printf("%s %-52s got %3ld %3ld %3ld  want %3ld %3ld %3ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what,
           pr, pg, pb, wr, wg, wb);
}

/* --- litvbo ----------------------------------------------------------------------- */

static GLfloat Sqrt(GLfloat x)
{
    double r;

    __asm__ ("fsqrt.x %1,%0" : "=f" (r) : "f" ((double) x));
    return (GLfloat) r;
}

static void LvVertex(int i, int j, int k, GLfloat *v)
{
    GLfloat x, y, nx, ny, nz, l;

    x = -1.0f + 2.0f * (GLfloat) i / LC_N;
    y = -1.0f + 2.0f * (GLfloat) (j + k) / LC_N;
    nx = 0.7f * x;
    ny = 0.7f * y;
    nz = 1.0f;
    /* unit normals: GL_NORMALIZE stays off, so neither path rescales */
    l = 1.0f / Sqrt(nx * nx + ny * ny + nz * nz);
    v[0] = x;
    v[1] = y;
    v[2] = 0.0f;
    v[3] = nx * l;
    v[4] = ny * l;
    v[5] = nz * l;
}

static void LvFill(void)
{
    int i, j, k, n;

    n = 0;
    for (j = 0; j < LC_N; j++)
        for (i = 0; i <= LC_N; i++)
            for (k = 0; k < 2; k++)
            {
                LvVertex(i, j, k, &lv_buf[n * 6]);
                n++;
            }
}

static void LvLights(BOOL second)
{
    static GLfloat lpos[4] = { 0.6f, 0.8f, 1.5f, 1.0f };
    static GLfloat la[4] = { 0.1f, 0.1f, 0.1f, 1.0f };
    static GLfloat ld[4] = { 0.9f, 0.9f, 0.8f, 1.0f };
    static GLfloat gamb[4] = { 0.15f, 0.15f, 0.15f, 1.0f };
    static GLfloat md[4] = { 0.8f, 0.6f, 0.4f, 1.0f };
    static GLfloat ma[4] = { 0.3f, 0.2f, 0.1f, 1.0f };
    static GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static GLfloat dim[4] = { 0.0f, 0.0f, 0.3f, 1.0f };

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glLightfv(GL_LIGHT0, GL_POSITION, lpos);
    glLightfv(GL_LIGHT0, GL_AMBIENT, la);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, ld);
    glLightfv(GL_LIGHT0, GL_SPECULAR, black);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, gamb);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, md);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, ma);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, black);
    glLightfv(GL_LIGHT1, GL_AMBIENT, black);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, dim);
    glLightfv(GL_LIGHT1, GL_SPECULAR, black);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    if (second)
        glEnable(GL_LIGHT1);
    else
        glDisable(GL_LIGHT1);
}

static void LvDraw(struct RastPort *r, BOOL vbo, BOOL second, ULONG *out, GLuint name)
{
    int j, i, k, n;
    LONG x, y;
    GLfloat v[6];

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glViewport(0, 0, S, S);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-0.6, 0.6, -0.6, 0.6, 1.0, 10.0);
    LvLights(second);
    glTranslatef(0.0f, 0.0f, -2.0f);
    if (vbo)
    {
        glBindBuffer(GL_ARRAY_BUFFER, name);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glVertexPointer(3, GL_FLOAT, 6 * sizeof(GLfloat), (const GLvoid *) 0);
        glNormalPointer(GL_FLOAT, 6 * sizeof(GLfloat), (const GLvoid *) (3 * sizeof(GLfloat)));
        for (j = 0; j < LC_N; j++)
            glDrawArrays(GL_TRIANGLE_STRIP, j * LV_VERTS, LV_VERTS);
        glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
    else
    {
        for (j = 0; j < LC_N; j++)
        {
            glBegin(GL_TRIANGLE_STRIP);
            for (i = 0; i <= LC_N; i++)
                for (k = 0; k < 2; k++)
                {
                    LvVertex(i, j, k, v);
                    glNormal3f(v[3], v[4], v[5]);
                    glVertex3f(v[0], v[1], v[2]);
                }
            glEnd();
        }
    }
    mglSwitchDisplay();
    glDisable(GL_LIGHT1);
    glDisable(GL_LIGHT0);
    glDisable(GL_LIGHTING);
    n = 0;
    for (y = LC_STEP / 2; y < S; y += LC_STEP)
        for (x = LC_STEP / 2; x < S; x += LC_STEP)
            out[n++] = ReadRGB(r, x, y);
}

/* The worst channel difference between two sample sets, and how many
 * samples differ by more than 3. */
static LONG LvCompare(const ULONG *a, const ULONG *b, LONG *over)
{
    LONG n, worst, d;
    int c;

    worst = 0;
    *over = 0;
    for (n = 0; n < (S / LC_STEP) * (S / LC_STEP); n++)
        for (c = 0; c < 24; c += 8)
        {
            d = Diff((LONG) ((a[n] >> c) & 0xff), (LONG) ((b[n] >> c) & 0xff));
            if (d > worst)
                worst = d;
            if (d > 3)
            {
                (*over)++;
                break;
            }
        }
    return worst;
}

static void LitVboCase(void)
{
    static ULONG vb[(S / LC_STEP) * (S / LC_STEP)];
    struct BitMap *b;
    struct RastPort r;
    GLuint name;
    LONG worst, over, lit, n;

    b = p96AllocBitMap(S, S, 32, BMF_CLEAR, NULL, RGBFB_B8G8R8A8);
    if (b == NULL)
    {
        Printf("SKIP litvbo: no B8G8R8A8 bitmap\n");
        return;
    }
    InitRastPort(&r);
    r.BitMap = b;
    if (!mglCreateContextFromBitMap(b))
    {
        WantInt("litvbo: a context on the bitmap", 0, 1);
        p96FreeBitMap(b);
        return;
    }
    LvFill();
    name = 0;
    glGenBuffers(1, &name);
    glBindBuffer(GL_ARRAY_BUFFER, name);
    glBufferData(GL_ARRAY_BUFFER, sizeof(lv_buf), lv_buf, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    WantInt("litvbo: buffer made (GL error)", (LONG) glGetError(), 0);

    /* one light: the shader lights both, the buffer draw takes the direct path */
    LvDraw(&r, FALSE, FALSE, lv_c, name);
    LvDraw(&r, TRUE, FALSE, vb, name);
    lit = 0;
    for (n = 0; n < (S / LC_STEP) * (S / LC_STEP); n++)
        if (lv_c[n] != 0)
            lit++;
    Note("litvbo: samples drawn (of 1024)", lit);
    WantBelow("litvbo: picture empty?", 1024 - lit, 1024);
    worst = LvCompare(lv_c, vb, &over);
    Note("litvbo: one light, buffer vs glBegin, worst", worst);
    WantBelow("litvbo: one light, samples differing by more than 3", over, 1);

    /* two lights: glBegin goes through the CPU lighting; the buffer draw must too */
    LvDraw(&r, FALSE, TRUE, lv_a, name);
    worst = LvCompare(lv_a, lv_c, &over);
    Note("litvbo: glBegin, two lights vs one, worst", worst);
    WantBelow("litvbo: the second light shows in glBegin (worst > 20)", 20 - worst, 0);
    LvDraw(&r, TRUE, TRUE, vb, name);
    worst = LvCompare(lv_a, vb, &over);
    Note("litvbo: two lights, buffer vs glBegin, worst", worst);
    WantBelow("litvbo: two lights, samples differing by more than 3", over, 1);
    WantInt("litvbo: GL error", (LONG) glGetError(), 0);

    glDeleteBuffers(1, &name);
    mglDeleteContext();
    p96FreeBitMap(b);
}

/* --- fbo565 ----------------------------------------------------------------------- */

static void Quad(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1, BOOL tex)
{
    glBegin(GL_QUADS);
    if (tex)
        glTexCoord2f(0.0f, 0.0f);
    glVertex2f(x0, y0);
    if (tex)
        glTexCoord2f(1.0f, 0.0f);
    glVertex2f(x1, y0);
    if (tex)
        glTexCoord2f(1.0f, 1.0f);
    glVertex2f(x1, y1);
    if (tex)
        glTexCoord2f(0.0f, 1.0f);
    glVertex2f(x0, y1);
    glEnd();
}

static void Ortho(GLint w, GLint h)
{
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, (GLdouble) w, (GLdouble) h, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

/* Draws into the object: a clear of (0, 0, 1, 0.25), then grey 0.8 blended
 * with (srcf, dstf); then shows the object's texture on the bitmap. */
static void FboPass(struct RastPort *r, GLuint fb, GLuint tex, GLenum srcf, GLenum dstf,
                    const char *what, LONG wr, LONG wg, LONG wb)
{
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fb);
    Ortho(64, 64);
    glDisable(GL_TEXTURE_2D);
    glClearColor(0.0f, 0.0f, 1.0f, 0.25f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(srcf, dstf);
    glColor4f(0.8f, 0.8f, 0.8f, 1.0f);
    Quad(0.0f, 0.0f, 64.0f, 64.0f, FALSE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ZERO);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);

    Ortho(S, S);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    Quad(0.0f, 0.0f, (GLfloat) S, (GLfloat) S, TRUE);
    glDisable(GL_TEXTURE_2D);
    mglSwitchDisplay();
    WantPixel(r, what, S / 2, S / 2, wr, wg, wb);
}

static void Fbo565Case(void)
{
    struct BitMap *b;
    struct RastPort r;
    GLuint tex, fb;
    GLenum st;

    b = p96AllocBitMap(S, S, 16, BMF_CLEAR, NULL, RGBFB_R5G6B5PC);
    if (b == NULL)
    {
        Printf("SKIP fbo565: no R5G6B5PC bitmap\n");
        return;
    }
    InitRastPort(&r);
    r.BitMap = b;
    if (!mglCreateContextFromBitMap(b))
    {
        WantInt("fbo565: a context on the R5G6B5PC bitmap", 0, 1);
        p96FreeBitMap(b);
        return;
    }
    tex = 0;
    fb = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffersEXT(1, &fb);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fb);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex, 0);
    st = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    WantInt("fbo565: the object is complete", (LONG) (st == GL_FRAMEBUFFER_COMPLETE_EXT), 1);
    if (st == GL_FRAMEBUFFER_COMPLETE_EXT)
    {
        tol = 15;   /* the bitmap holds 5/6/5 bits: 0.8 reads back 192 200 192 */
        /* control: no destination alpha in the factors */
        FboPass(&r, fb, tex, GL_ONE, GL_ZERO, "fbo565: control, grey drawn", 204, 204, 204);
        /* 0.8 x 0.25 + (0, 0, 1) x 0.75; reading alpha as 1 gives the grey */
        FboPass(&r, fb, tex, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA,
                "fbo565: the object's alpha 0.25 read", 51, 51, 242);
        tol = 6;
    }
    WantInt("fbo565: GL error", (LONG) glGetError(), 0);
    glDeleteFramebuffersEXT(1, &fb);
    glDeleteTextures(1, &tex);
    mglDeleteContext();
    p96FreeBitMap(b);
}

/* --- finbench -------------------------------------------------------------------- */

static ULONG Ticks(void)
{
    struct DateStamp ds;

    DateStamp(&ds);
    return (ULONG) ds.ds_Days * 4320000UL + (ULONG) ds.ds_Minute * 3000UL + (ULONG) ds.ds_Tick;
}

static void FinFrame(int mode, LONG f)
{
    int q;
    GLfloat c;

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    for (q = 0; q < 8; q++)
    {
        c = (GLfloat) ((f + q) & 7) / 16.0f;
        glBegin(GL_QUADS);
        glColor4f(c, 0.05f, 0.1f, 1.0f);
        glVertex2f(0.0f, 0.0f);
        glColor4f(0.05f, c, 0.1f, 1.0f);
        glVertex2f(640.0f, 0.0f);
        glColor4f(0.1f, 0.05f, c, 1.0f);
        glVertex2f(640.0f, 480.0f);
        glColor4f(c, c, 0.05f, 1.0f);
        glVertex2f(0.0f, 480.0f);
        glEnd();
        if (mode == 3 && q == 3)
            glFinish();
    }
    if (mode == 2)
        glFinish();
    mglSwitchDisplay();
    if (mode == 1)
        glFinish();
}

static void FinBenchCase(void)
{
    static const char *names[4] = { "no glFinish", "glFinish after the swap", "glFinish before the swap",
                                    "glFinish mid-frame" };
    ULONG t0, dt;
    LONG f, frames;
    int mode, round;

    mglChooseVertexBufferSize(1000);
    if (!mglCreateContext(0, 0, 640, 480))
    {
        WantInt("finbench: a 640x480 context", 0, 1);
        return;
    }
    glViewport(0, 0, 640, 480);
    Ortho(640, 480);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    frames = 150;
    for (f = 0; f < 20; f++)
        FinFrame(0, f);   /* warm up */
    for (round = 0; round < 2; round++)
        for (mode = 0; mode < 4; mode++)
        {
            t0 = Ticks();
            for (f = 0; f < frames; f++)
                FinFrame(mode, f);
            dt = Ticks() - t0;
            Printf("finbench: %-26s %4ld ticks for %ld frames: %ld.%02ld ms a frame\n", (LONG) names[mode],
                   (LONG) dt, frames, (LONG) (dt * 20 / (ULONG) frames),
                   (LONG) ((dt * 2000 / (ULONG) frames) % 100));
        }
    glDisable(GL_BLEND);
    Count(TRUE);
    mglDeleteContext();
}

/* --- ilvn ------------------------------------------------------------------------ */

#ifndef GL_T2F_N3F_V3F
#define GL_T2F_N3F_V3F 0x2A2B   /* GL 1.1; <mgl/gl.h> does not name it */
#endif

/* Two quads side by side (x 0..64, 64..128), T2F_N3F_V3F: the left one's normal
 * tilted (0.8, 0, 0.6), the right one's facing the viewer (0, 0, 1). */
static GLfloat iv_data[8 * 8];
static void IvFill(void)
{
    static const GLfloat q[8][3] = { { 0, 0, 0 }, { 64, 0, 0 }, { 64, 128, 0 }, { 0, 128, 0 },
                                     { 64, 0, 0 }, { 128, 0, 0 }, { 128, 128, 0 }, { 64, 128, 0 } };
    int i;

    for (i = 0; i < 8; i++)
    {
        GLfloat *v = &iv_data[i * 8];

        v[0] = 0.0f; v[1] = 0.0f;                      /* t */
        v[2] = (i < 4) ? 0.8f : 0.0f; v[3] = 0.0f; v[4] = (i < 4) ? 0.6f : 1.0f;   /* n */
        v[5] = q[i][0]; v[6] = q[i][1]; v[7] = q[i][2]; /* v */
    }
}

static void IvLight(void)
{
    static const GLfloat pos[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, white);
    glLightfv(GL_LIGHT0, GL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_SPECULAR, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, white);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
}

static void IlvNCase(void)
{
    static GLfloat big[8 * 8 * 64];
    struct BitMap *b;
    struct RastPort r;
    GLuint name;
    int how;
    static const char *hows[4] = { "glBegin", "client memory", "buffer object", "buffer grown by glBufferData" };

    b = p96AllocBitMap(S, S, 32, BMF_CLEAR, NULL, RGBFB_B8G8R8A8);
    if (b == NULL)
    {
        Printf("SKIP ilvn: no B8G8R8A8 bitmap\n");
        return;
    }
    InitRastPort(&r);
    r.BitMap = b;
    if (!mglCreateContextFromBitMap(b))
    {
        WantInt("ilvn: a context on the bitmap", 0, 1);
        p96FreeBitMap(b);
        return;
    }
    IvFill();
    name = 0;
    glGenBuffers(1, &name);
    for (how = 0; how < 4; how++)
    {
        char what[64];

        Ortho(S, S);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        IvLight();
        if (how == 0)
        {
            int i;

            glBegin(GL_QUADS);
            for (i = 0; i < 8; i++)
            {
                glNormal3fv(&iv_data[i * 8 + 2]);
                glVertex3fv(&iv_data[i * 8 + 5]);
            }
            glEnd();
        }
        else
        {
            if (how == 1)
            {
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glInterleavedArrays(GL_T2F_N3F_V3F, 0, iv_data);
            }
            else
            {
                glBindBuffer(GL_ARRAY_BUFFER, name);
                glBufferData(GL_ARRAY_BUFFER, sizeof(iv_data), iv_data, GL_STATIC_DRAW);
                glInterleavedArrays(GL_T2F_N3F_V3F, 0, (const GLvoid *) 0);
                if (how == 3)
                {
                    /* a bigger store: the old one is freed and every slot
                     * reading this buffer must follow it */
                    memcpy(big, iv_data, sizeof(iv_data));
                    glBufferData(GL_ARRAY_BUFFER, sizeof(big), big, GL_STATIC_DRAW);
                }
            }
            glDrawArrays(GL_QUADS, 0, 8);
            glDisableClientState(GL_VERTEX_ARRAY);
            glDisableClientState(GL_NORMAL_ARRAY);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
        mglSwitchDisplay();
        glDisable(GL_LIGHTING);
        glDisable(GL_LIGHT0);
        SNPrintfOrCopy(what, sizeof(what), hows[how], ": tilted, n.l 0.6");
        WantPixel(&r, what, 32, 64, 153, 153, 153);
        SNPrintfOrCopy(what, sizeof(what), hows[how], ": facing, n.l 1");
        WantPixel(&r, what, 96, 64, 255, 255, 255);
    }
    WantInt("ilvn: GL error", (LONG) glGetError(), 0);
    glDeleteBuffers(1, &name);
    mglDeleteContext();
    p96FreeBitMap(b);
}

/* --- spill ----------------------------------------------------------------------- */

#define SP_PER_CALL 2000
static GLfloat sp_v[SP_PER_CALL * 9];

static void SpRead(const char *what, GLubyte wr, GLubyte wg, GLubyte wb, BOOL want)
{
    GLubyte px[4];
    LONG ok;

    px[0] = px[1] = px[2] = 0xA5;
    px[3] = 0xA5;
    glReadPixels(320, 240, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    ok = (Diff((LONG) px[0], (LONG) wr) <= 16 && Diff((LONG) px[1], (LONG) wg) <= 16 && Diff((LONG) px[2], (LONG) wb) <= 16);
    if (want)
    {
        Count((BOOL) ok);
        Printf("%s %-52s got %3ld %3ld %3ld  want %3ld %3ld %3ld\n", (LONG) (ok ? "PASS" : "FAIL"), (LONG) what,
               (LONG) px[0], (LONG) px[1], (LONG) px[2], (LONG) wr, (LONG) wg, (LONG) wb);
    }
    else
        Printf("NOTE %-52s %3ld %3ld %3ld (%s)\n", (LONG) what, (LONG) px[0], (LONG) px[1], (LONG) px[2],
               (LONG) (ok ? "drawn" : "NOT drawn: the pass was dropped"));
}

static void SpillCase(void)
{
    LONG i, k, calls;
    ULONG t0;

    mglChooseVertexBufferSize(1000);
    if (!mglCreateContext(0, 0, 640, 480))
    {
        WantInt("spill: a 640x480 context", 0, 1);
        return;
    }
    Ortho(640, 480);
    glDisable(GL_DEPTH_TEST);
    /* slivers: from the top edge to the bottom edge, one pixel wide at the
     * bottom, spread across the width -- each crosses ~8 tile rows */
    for (i = 0; i < SP_PER_CALL; i++)
    {
        GLfloat x = (GLfloat) ((i * 37) % 640);
        GLfloat *v = &sp_v[i * 9];

        v[0] = x;            v[1] = 0.0f;   v[2] = 0.0f;
        v[3] = 639.0f - x;   v[4] = 479.0f; v[5] = 0.0f;
        v[6] = 640.0f - x;   v[7] = 479.0f; v[8] = 0.0f;
    }
    glVertexPointer(3, GL_FLOAT, 0, sp_v);
    glEnableClientState(GL_VERTEX_ARRAY);
    calls = 40;
    for (k = 0; k < 2; k++)
    {
        t0 = Ticks();
        glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glColor4f(1.0f, 0.0f, 0.0f, 1.0f);
        for (i = 0; i < calls; i++)
            glDrawArrays(GL_TRIANGLES, 0, SP_PER_CALL * 3);
        glColor4f(0.0f, 1.0f, 0.0f, 1.0f);
        Quad(0.0f, 0.0f, 640.0f, 480.0f, FALSE);
        SpRead(k ? "spill: heavy pass (80,000 slivers), 2nd" : "spill: heavy pass (80,000 slivers)", 0, 255, 0, FALSE);
        mglSwitchDisplay();
        Printf("NOTE spill: heavy frame took %ld ticks\n", (LONG) (Ticks() - t0));
        /* a light pass: must be right whatever happened to the heavy one */
        glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glColor4f(1.0f, 0.0f, 1.0f, 1.0f);
        Quad(300.0f, 220.0f, 340.0f, 260.0f, FALSE);
        SpRead(k ? "spill: light pass after it, 2nd" : "spill: light pass after it", 255, 0, 255, TRUE);
        mglSwitchDisplay();
    }
    glDisableClientState(GL_VERTEX_ARRAY);
    WantInt("spill: GL error", (LONG) glGetError(), 0);
    mglDeleteContext();
}

int main(void)
{
    struct RDArgs *rd;
    LONG args[1];
    int rc;

    rc = RETURN_FAIL;
    args[0] = 0;
    rd = ReadArgs((CONST_STRPTR) TEMPLATE, args, NULL);
    if (rd == NULL)
    {
        PrintFault(IoErr(), (CONST_STRPTR) "P3D31");
        return RETURN_ERROR;
    }
    wanted = (STRPTR *) args[0];
    GfxBase = (struct GfxBase *) OpenLibrary((CONST_STRPTR) "graphics.library", 39);
    P96Base = OpenLibrary((CONST_STRPTR) "Picasso96API.library", 2);
    if (GfxBase == NULL || P96Base == NULL)
        goto out;
    if (!MiniGLOpen())
    {
        Printf("P3D31: minigl.library (31.0 ABI) did not open\n");
        goto out;
    }
    if (Selected("litvbo"))
        LitVboCase();
    if (Selected("fbo565"))
        Fbo565Case();
    if (Selected("ilvn"))
        IlvNCase();
    if (wanted != NULL && wanted[0] != NULL && Selected("finbench"))
        FinBenchCase();
    if (wanted != NULL && wanted[0] != NULL && Selected("spill"))
        SpillCase();
    Printf("P3D31: %ld passed, %ld failed\n", passed, failed);
    rc = failed ? RETURN_WARN : RETURN_OK;
    MiniGLClose();
out:
    if (P96Base != NULL)
        CloseLibrary(P96Base);
    if (GfxBase != NULL)
        CloseLibrary((struct Library *) GfxBase);
    FreeArgs(rd);
    return rc;
}
