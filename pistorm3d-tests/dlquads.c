/*
 * DLQuads -- display lists of quads on minigl's direct path. GLExcess scene 3's
 * list (one glBegin/glEnd block of 127 x 127 textured quads, coloured outside
 * the list) and variants, each replayed with glCallList and drawn in immediate
 * mode on a 512 x 512 bitmap context (friend of an 800 x 600 32-bit P96
 * screen): microseconds a frame for both, and how many pixels differ.
 *
 *   quads, flat (scene 3)       GL_QUADS, GL_FLAT, colour set outside the list
 *   quad strips, flat           127 GL_QUAD_STRIP rows
 *   quads, own colours, flat    a colour per quad (must stay on the gathers)
 *   quads, smooth               GL_QUADS under GL_SMOOTH
 *   quad strips, lit smooth     lit, normals per vertex: GL_SMOOTH draws a strip
 *                               along the other diagonal than GL_FLAT's fans
 *   quads after 2-colour quads  scene 3's list right after an immediate block of
 *                               quads coloured X, blue, X: the list takes X, the
 *                               current colour, not the colour drawn last
 *   quads, one own colour       one glColor inside the block before its first
 *                               vertex (flat and smooth): the list keeps that
 *                               colour, not the current one, and may go direct
 *                               with it as the fixed colour; a quad drawn after
 *                               the list without a colour takes the block's
 *   quad strips, own colour     the same per strip row, a colour per row
 *
 * Usage: DLQuads   (a PASS when no pixel differs)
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

const char ver[] = "$VER: DLQuads 1.2 (8.12.2026)";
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

static ULONG Ticks(void)
{
    struct DateStamp ds;

    DateStamp(&ds);
    return (ULONG) ds.ds_Days * 4320000UL + (ULONG) ds.ds_Minute * 3000UL + (ULONG) ds.ds_Tick;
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



/* DLQuads: GLExcess scene 3's display list -- one glBegin/glEnd block of
 * 127 x 127 textured quads, coloured outside the list -- replayed with
 * glCallList, against the same block drawn in immediate mode (which always
 * takes the gather path). Per case: ms a frame for both, and how many of the
 * 512 x 512 pixels differ between the two pictures. Cases: GL_QUADS under
 * GL_FLAT (scene 3: the direct path with the change), GL_QUAD_STRIP rows,
 * quads with their own colours (must stay on the gather path) and GL_QUADS
 * under GL_SMOOTH (gather path). */
#define GN 127
static GLuint s_tex;
static ULONG *s_pa, *s_pb;

static void Vtx(int gx, int gy)
{
    GLfloat x = 4.0f + (GLfloat) gx * (504.0f / GN);
    GLfloat y = 4.0f + (GLfloat) gy * (504.0f / GN);
    GLfloat z = (GLfloat) ((gx * 7 + gy * 13) % 17) * 0.1f;

    glTexCoord2f((GLfloat) gx / GN, (GLfloat) gy / GN);
    glVertex3f(x, y, z);
}

/* A normal leaning a different way at each vertex, so Gouraud shading shows
 * which diagonal a quad was split along. */
static void VtxN(int gx, int gy)
{
    glNormal3f((GLfloat) ((gx * 5 + gy * 3) % 7 - 3) * 0.25f,
               (GLfloat) ((gx * 3 + gy * 5) % 5 - 2) * 0.3f, 1.0f);
    Vtx(gx, gy);
}

/* the block: 0 quads, 1 quad strips, 2 quads with their own colours, 3 quad
 * strips with normals, 5 quads with one colour of their own (a glColor before
 * the first vertex), 6 quad strips with one colour of their own each; 4 is
 * block 0 drawn after the 2-colour quads (Frame) */
static void Block(int kind)
{
    int gx, gy;

    if (kind == 1 || kind == 3 || kind == 6)
    {
        for (gy = 0; gy < GN; gy++)
        {
            glBegin(GL_QUAD_STRIP);
            if (kind == 6)
                glColor4f((GLfloat) (gy & 7) / 7.0f, 0.9f, (GLfloat) ((gy >> 3) & 7) / 7.0f, 1.0f);
            for (gx = 0; gx <= GN; gx++)
            {
                if (kind == 3)
                {
                    VtxN(gx, gy);
                    VtxN(gx, gy + 1);
                }
                else
                {
                    Vtx(gx, gy);
                    Vtx(gx, gy + 1);
                }
            }
            glEnd();
        }
        return;
    }
    glBegin(GL_QUADS);
    if (kind == 5)
        glColor4f(0.2f, 0.9f, 0.3f, 1.0f);
    for (gx = 0; gx < GN; gx++)
        for (gy = 0; gy < GN; gy++)
        {
            if (kind == 2)
                glColor4f((GLfloat) (gx & 7) / 7.0f, (GLfloat) (gy & 7) / 7.0f, 0.5f, 1.0f);
            Vtx(gx, gy);
            Vtx(gx, gy + 1);
            Vtx(gx + 1, gy + 1);
            Vtx(gx + 1, gy);
        }
    glEnd();
}

/* Three quads in front of the block, coloured X, blue, X: d_DrawQuads sends
 * them as two colour batches, X then blue, and the current colour is X. */
static void TwoColourQuads(void)
{
    glBegin(GL_QUADS);
    glColor4f(0.8f, 0.7f, 0.6f, 1.0f);
    glVertex3f(8.0f, 8.0f, 5.0f);
    glVertex3f(8.0f, 40.0f, 5.0f);
    glVertex3f(40.0f, 40.0f, 5.0f);
    glVertex3f(40.0f, 8.0f, 5.0f);
    glColor4f(0.0f, 0.0f, 1.0f, 1.0f);
    glVertex3f(48.0f, 8.0f, 5.0f);
    glVertex3f(48.0f, 40.0f, 5.0f);
    glVertex3f(80.0f, 40.0f, 5.0f);
    glVertex3f(80.0f, 8.0f, 5.0f);
    glColor4f(0.8f, 0.7f, 0.6f, 1.0f);
    glVertex3f(88.0f, 8.0f, 5.0f);
    glVertex3f(88.0f, 40.0f, 5.0f);
    glVertex3f(120.0f, 40.0f, 5.0f);
    glVertex3f(120.0f, 8.0f, 5.0f);
    glEnd();
}

static void Frame(int kind, GLuint list)
{
    Begin();
    if (kind == 4)
        TwoColourQuads();           /* leaves the current colour X */
    else
        glColor4f(0.8f, 0.7f, 0.6f, 1.0f);
    if (list)
        glCallList(list);
    else
        Block(kind == 4 ? 0 : kind);
    if (kind == 5 || kind == 6)
    {
        /* no colour of its own: the current one, which the block's glColor
         * left (the list records it after the block) */
        glBegin(GL_QUADS);
        glVertex3f(8.0f, 8.0f, 5.0f);
        glVertex3f(8.0f, 40.0f, 5.0f);
        glVertex3f(40.0f, 40.0f, 5.0f);
        glVertex3f(40.0f, 8.0f, 5.0f);
        glEnd();
    }
    Show();
}

static void Grab(ULONG *dst)
{
    int x, y;

    for (y = 0; y < S; y++)
        for (x = 0; x < S; x++)
            dst[y * S + x] = ReadRGB(&rp, x, y);
}

static LONG Time(int kind, GLuint list)
{
    ULONG t0, dt;
    LONG n = 0;

    t0 = Ticks();
    do
    {
        Frame(kind, list);
        n++;
        dt = Ticks() - t0;
    } while (dt < 100 && n < 400);
    return (LONG) (dt * 20000UL / (ULONG) n);   /* microseconds a frame */
}

static void Case(const char *name, int kind, GLenum shade)
{
    GLuint list;
    LONG tl, ti, diff = 0, i;

    Reset();
    glBindTexture(GL_TEXTURE_2D, s_tex);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glShadeModel(shade);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    if (kind == 3)
    {
        LitDefaults();
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
    }
    list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    Block(kind == 4 ? 0 : kind);
    glEndList();
    Frame(kind, list);              /* the first replay makes the GPU copy */
    Frame(kind, list);
    Grab(s_pa);
    Frame(kind, 0);
    Frame(kind, 0);
    Grab(s_pb);
    for (i = 0; i < (LONG) S * S; i++)
        if (s_pa[i] != s_pb[i])
            diff++;
    tl = Time(kind, list);
    ti = Time(kind, 0);
    Printf("DLQ %-26s list %5ld us a frame, immediate %5ld us; %ld of %ld pixels differ\n", (LONG) name,
           tl, ti, diff, (LONG) S * S);
    Count(diff == 0);
    glDeleteLists(list, 1);
    glShadeModel(GL_SMOOTH);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHT0);
    glDisable(GL_LIGHTING);
}

static void Run(void)
{
    static GLubyte tx[64 * 64 * 4];
    int x, y;

    for (y = 0; y < 64; y++)
        for (x = 0; x < 64; x++)
        {
            GLubyte *p = tx + (y * 64 + x) * 4;
            p[0] = (GLubyte) (x * 4);
            p[1] = (GLubyte) (y * 4);
            p[2] = (GLubyte) (((x >> 3) ^ (y >> 3)) & 1 ? 255 : 40);
            p[3] = 255;
        }
    glGenTextures(1, &s_tex);
    glBindTexture(GL_TEXTURE_2D, s_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, tx);
    Case("quads, flat (scene 3)", 0, GL_FLAT);
    Case("quad strips, flat", 1, GL_FLAT);
    Case("quads, own colours, flat", 2, GL_FLAT);
    Case("quads, smooth", 0, GL_SMOOTH);
    Case("quad strips, lit smooth", 3, GL_SMOOTH);
    Case("quads after 2-colour quads", 4, GL_FLAT);
    Case("quads, one own colour, flat", 5, GL_FLAT);
    Case("quads, one own colour, smooth", 5, GL_SMOOTH);
    Case("quad strips, own colour, flat", 6, GL_FLAT);
    glDeleteTextures(1, &s_tex);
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
                            P96SA_Depth, 32, P96SA_Title, (ULONG) "DLQuads", TAG_DONE)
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
        Printf("DLQuads: no context\n");
        goto out;
    }
    ctx = TRUE;
    Printf("DLQuads: GL_RENDERER %s\n", (LONG) glGetString(GL_RENDERER));
    Ortho();
    s_pa = (ULONG *) AllocVec((ULONG) S * S * 4, MEMF_ANY);
    s_pb = (ULONG *) AllocVec((ULONG) S * S * 4, MEMF_ANY);
    if (s_pa && s_pb)
        Run();
    if (s_pa)
        FreeVec(s_pa);
    if (s_pb)
        FreeVec(s_pb);
    mglDeleteContext();
    ctx = FALSE;
    Printf("DLQuads: %ld passed, %ld failed\n", passed, failed);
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
