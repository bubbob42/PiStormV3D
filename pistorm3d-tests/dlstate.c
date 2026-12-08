/*
 * DLState -- display lists and the state around their blocks, on minigl:
 * a normal set in a block carried to the next block and past the list; a
 * glColor after a block's last vertex; glDeleteLists on the list being
 * compiled; glBindTexture under GL_COMPILE (the texture calls between act on
 * the named texture, the binding comes back at glEndList); a bind replayed on
 * the unit it was compiled on. A bitmap context on a 128 x 128 bitmap.
 *
 * Usage: DLState
 * The harness (pixel reads, Want, the bitmap context) is BGRATest's.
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

const char ver[] = "$VER: DLState 1.0 (8.12.2026)";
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



#ifndef GL_TEXTURE0_ARB
#define GL_TEXTURE0_ARB 0x84C0
#define GL_TEXTURE1_ARB 0x84C1
#endif

static GLuint SolidTex(GLuint name, GLubyte r, GLubyte g, GLubyte b)
{
    GLubyte px[2 * 2 * 3];
    int i;

    for (i = 0; i < 4; i++)
    {
        px[i * 3] = r;
        px[i * 3 + 1] = g;
        px[i * 3 + 2] = b;
    }
    glBindTexture(GL_TEXTURE_2D, name);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 2, 2, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    Nearest();
    return name;
}

static void TexQuad(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1)
{
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(x0, y0, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f(x1, y0, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f(x1, y1, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(x0, y1, 0.0f);
    glEnd();
}

/* light 0 from the viewer: a normal (0,0,1) is white, (1,0,0) is black */
static void LightFromViewer(void)
{
    static const GLfloat pos[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    static const GLfloat white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const GLfloat black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    LitDefaults();
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, white);
    glLightfv(GL_LIGHT0, GL_SPECULAR, black);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, black);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, white);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHTING);
}

static void Run(void)
{
    GLuint base = glGenLists(4);
    GLfloat cur[4];

    /* 1. a normal set in one block: the next block's vertices and the code
     * after the list take it */
    Reset();
    glNewList(base, GL_COMPILE);
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.0f, 1.0f);
    DQuad(0.0f, 0.0f, 60.0f, 60.0f);
    glEnd();
    glBegin(GL_QUADS);
    DQuad(68.0f, 0.0f, 128.0f, 60.0f);          /* no normal of its own */
    glEnd();
    glEndList();
    LightFromViewer();
    glNormal3f(1.0f, 0.0f, 0.0f);               /* across the light at the call */
    Begin();
    glCallList(base);
    AQuad(0.0f, 68.0f, 60.0f, 128.0f);          /* after the list, no normal */
    Show();
    Want("normal: the block's own (white)", 30, 30, 1.0f, 1.0f, 1.0f);
    Want("normal: carried to the next block (white)", 98, 30, 1.0f, 1.0f, 1.0f);
    Want("normal: current after the list (white)", 30, 98, 1.0f, 1.0f, 1.0f);
    glGetFloatv(GL_CURRENT_NORMAL, cur);
    WantInt("normal: GL_CURRENT_NORMAL z after the list x 100", (LONG) (cur[2] * 100.0f + 0.5f), 100);
    glDisable(GL_LIGHTING);
    glDisable(GL_LIGHT0);

    /* 2. a normal set while compiling under GL_COMPILE is not current after */
    glNormal3f(0.0f, 1.0f, 0.0f);
    glNewList(base + 1, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(0.0f, 0.0f, 0.0f); glVertex3f(1.0f, 0.0f, 0.0f); glVertex3f(0.0f, 1.0f, 0.0f);
    glEnd();
    glEndList();
    glGetFloatv(GL_CURRENT_NORMAL, cur);
    WantInt("GL_COMPILE leaves the current normal: y x 100", (LONG) (cur[1] * 100.0f + 0.5f), 100);

    /* 3. a glColor after the block's last vertex: the vertices take the
     * colour current at the call, and that glColor is current after it */
    Reset();
    glColor3f(0.0f, 0.0f, 1.0f);
    glNewList(base + 2, GL_COMPILE);
    glBegin(GL_QUADS);
    DQuad(0.0f, 0.0f, 128.0f, 128.0f);
    glColor3f(1.0f, 0.0f, 0.0f);
    glEnd();
    glEndList();
    glColor3f(0.0f, 1.0f, 0.0f);
    Begin();
    glCallList(base + 2);
    Show();
    Want("colour after the last vertex: the current at the call (green)", 64, 64, 0.0f, 1.0f, 0.0f);
    glGetFloatv(GL_CURRENT_COLOR, cur);
    WantInt("and that glColor current after the list: red x 100", (LONG) (cur[0] * 100.0f + 0.5f), 100);

    /* 4. glDeleteLists on the list being compiled: nothing is recorded after
     * it, and glColor works again */
    Reset();
    ClearErrors();
    glNewList(base + 3, GL_COMPILE);
    glDeleteLists(base + 3, 1);
    glEndList();
    (void) glGetError();                        /* glEndList may object */
    glColor3f(0.0f, 0.0f, 1.0f);
    Begin();
    AQuad(0.0f, 0.0f, 128.0f, 128.0f);
    Show();
    Want("glDeleteLists of the list compiled: glColor works (blue)", 64, 64, 0.0f, 0.0f, 1.0f);

    /* 5. glBindTexture under GL_COMPILE: the glTexImage2D after it fills the
     * named texture; the binding is the old one after glEndList; the list
     * draws with its own texture */
    Reset();
    SolidTex(40, 255, 0, 0);                    /* red, bound */
    glNewList(base, GL_COMPILE);
    glBindTexture(GL_TEXTURE_2D, 41);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    {
        static const GLubyte green[4 * 3] = { 0, 255, 0, 0, 255, 0, 0, 255, 0, 0, 255, 0 };
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 2, 2, 0, GL_RGB, GL_UNSIGNED_BYTE, green);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    TexQuad(0.0f, 0.0f, 60.0f, 128.0f);
    glEndList();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnable(GL_TEXTURE_2D);
    Begin();
    TexQuad(68.0f, 0.0f, 128.0f, 128.0f);       /* the binding after glEndList */
    glCallList(base);
    Show();
    Want("bind in a GL_COMPILE list: binding back after glEndList (red)", 98, 64, 1.0f, 0.0f, 0.0f);
    Want("bind in a GL_COMPILE list: the list's own texture (green)", 30, 64, 0.0f, 1.0f, 0.0f);
    glDisable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    /* 6. binds on two units in a list: each replayed on its own unit */
    Reset();
    SolidTex(42, 255, 255, 255);                /* white: unit 0 */
    SolidTex(43, 0, 0, 255);                    /* blue: unit 1 */
    SolidTex(44, 255, 0, 0);                    /* red: bound outside */
    glNewList(base + 1, GL_COMPILE);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    glBindTexture(GL_TEXTURE_2D, 43);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glBindTexture(GL_TEXTURE_2D, 42);
    glEndList();
    glActiveTextureARB(GL_TEXTURE1_ARB);
    glBindTexture(GL_TEXTURE_2D, 44);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glBindTexture(GL_TEXTURE_2D, 44);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glCallList(base + 1);                       /* unit 0 white, unit 1 blue */
    Begin();
    glBegin(GL_QUADS);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 0.0f);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 0.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 0.0f);
    glVertex3f(128.0f, 0.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 1.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 1.0f, 1.0f);
    glVertex3f(128.0f, 128.0f, 0.0f);
    glMultiTexCoord2fARB(GL_TEXTURE0_ARB, 0.0f, 1.0f); glMultiTexCoord2fARB(GL_TEXTURE1_ARB, 0.0f, 1.0f);
    glVertex3f(0.0f, 128.0f, 0.0f);
    glEnd();
    Show();
    Want("binds on two units in a list: white x blue (blue)", 64, 64, 0.0f, 0.0f, 1.0f);
    glActiveTextureARB(GL_TEXTURE1_ARB);
    glDisable(GL_TEXTURE_2D);
    glActiveTextureARB(GL_TEXTURE0_ARB);
    glDisable(GL_TEXTURE_2D);

    glDeleteLists(base, 4);
    Reset();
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
                            P96SA_Depth, 32, P96SA_Title, (ULONG) "DLState", TAG_DONE)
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
        Printf("DLState: no context\n");
        goto out;
    }
    ctx = TRUE;
    Printf("DLState: GL_RENDERER %s\n", (LONG) glGetString(GL_RENDERER));
    Ortho();
    Run();
    mglDeleteContext();
    ctx = FALSE;
    Printf("DLState: %ld passed, %ld failed\n", passed, failed);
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
