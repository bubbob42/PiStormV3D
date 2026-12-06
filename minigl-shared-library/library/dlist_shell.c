/*
 * dlist_shell.c -- display lists recorded as CALLS, in the shell (PiStorm3D
 * build): glNewList, glEndList, glCallList, glGenLists, glDeleteLists,
 * glIsList, and the four glGet names of lists.
 *
 * Ported from RadeonGL's lib/rgldlist.c (Marcus Gerards, 2026; RadeonGL's
 * library is under the Hyperion MiniGL Open Source License, as this shell).
 * Between glNewList and glEndList the calling task's own dispatch table (each
 * task has one, minigl_library.c) sends the calls GL compiles into a list to
 * the recorders here; glEndList puts the table's own entries back. A program
 * that never makes a list runs exactly the code it ran before. Each recorded
 * call keeps the backend function it stands for and its arguments, and
 * glCallList calls them again, so a list does what its calls did: vertices
 * and their attributes, textures bound, matrices, materials and lights,
 * enables, nested lists. (The backend's own lists, dlist.c, record the
 * vertices of glBegin/glEnd blocks only and run every other call at once.)
 *
 * Not recorded, as GL says: queries, the list calls themselves (but
 * glCallList), client array state and pointers, pixel storage and readback,
 * texture objects, glFlush/glFinish. Run at once as well, unlike GL (and as
 * in the backend): glTexImage2D/glTexSubImage2D and glDrawArrays/
 * glDrawElements. glArrayElement is compiled as GL 1.1 says: the arrays are
 * read when the list is made, and the list keeps the glTexCoord, glColor,
 * glNormal and glVertex calls they amount to. GLU is compiled as the calls it
 * makes: gluPerspective and gluLookAt are recorded (the backend's run past
 * the table), and gluSphere, gluCylinder and gluDisk keep the quadric's
 * settings, not the quadric (changing or deleting it later changes nothing).
 *
 * A name made again keeps its old list until glEndList (the new one is made
 * apart): a glCallList of it inside its own glNewList runs the old one, and a
 * list abandoned unfinished leaves the old one in place.
 *
 * The vector and double forms are recorded as the float call they amount to
 * (glVertex3fv as glVertex4f, glRotated as glRotatef, glColor4ub as
 * glColor4f), so replay needs few shapes of call. glFrustum, glOrtho,
 * glDepthRange and glClearDepth keep their doubles.
 *
 * Several contexts: lists belong to their context. A recorder runs on the
 * caller's own context only and needs no lock; what it executes under
 * GL_COMPILE_AND_EXECUTE goes through the table the task would use without
 * the list (locked while several contexts live). glCallList runs inside its
 * own (locked) entry, so the replayed calls go straight to the backend.
 */

#define MINIGL_LIBRARY_BUILD 1
#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <libraries/minigl_dispatch.h>
#include <stddef.h>

#ifndef GL_COLOR_INDEXES
#define GL_COLOR_INDEXES        0x1603
#endif
#ifndef GL_MAX_LIST_NESTING
#define GL_MAX_LIST_NESTING     0x0B31
#endif
#ifndef GL_COMPILE
#define GL_COMPILE              0x1300
#endif
#ifndef GL_COMPILE_AND_EXECUTE
#define GL_COMPILE_AND_EXECUTE  0x1301
#endif

#define DL_NESTING  64          /* GL_MAX_LIST_NESTING */
#define DL_NAMES    (1UL << 20) /* the most names a context's table holds */

extern const MGLDispatchTable MiniGLDispatchTable;
#define LIB MiniGLDispatchTable /* the backend's own functions: what a list replays */

/* minigl_library.c */
extern MGLDispatchTable *Sh_TaskTable(void);         /* the caller's own table, or NULL */
extern const MGLDispatchTable *Sh_BaseTable(void);   /* its entries without a list */
extern const MGLDispatchTable *Sh_BaseOf(const MGLDispatchTable *t);   /* t's, ditto */
extern GLcontext Sh_TaskContext(void);
extern MGLDispatchTable *Sh_TableOf(GLcontext c);  /* the table that holds c, or NULL */
extern int Sh_Enter(GLcontext c);                   /* the lock, c running (FALSE: not live) */
extern void Sh_Leave(void);
#define EXE (*Sh_BaseTable())   /* what a recorder runs under GL_COMPILE_AND_EXECUTE */

/* The backend's lists (dlist.c): a private list holds a list's plain blocks
 * as batches (Compile, below). The mask bits are dlist.c's DL_RL_*. */
extern GLuint mglv3d_DlSubOpen(GLcontext c);
extern GLint mglv3d_DlSubBatch(GLcontext c, GLuint relatch, GLuint nverts, GLuint nnorms);
extern void mglv3d_DlSubClose(GLcontext c);
extern void mglv3d_DlCallBatch(GLcontext c, GLuint list, GLuint index);
extern void GLDeleteLists(GLcontext c, GLuint list, GLsizei range);
/* glu.c: a quadric's four settings (normals, texture, draw style, orientation) */
extern void mglv3d_QuadricGet(const GLUquadricObj *q, GLenum *s);
extern void mglv3d_QuadricSet(GLUquadricObj *q, const GLenum *s);
/* vertexelements.c: what glArrayElement(i) reads now -- v[0..3] position,
 * [4..7] colour, [8..10] normal, [11..12] unit 0, [13..14] unit 1; returns the
 * MGLV3D_DL_* bits the arrays gave, and DL_EL_VERTEX for the position */
extern GLuint mglv3d_ElementValues(GLcontext c, GLint i, GLfloat *v);
#define DL_EL_VERTEX      0x10
#define MGLV3D_DL_COLOR   0x01
#define MGLV3D_DL_NORMAL  0x02
#define MGLV3D_DL_TEX0    0x04
#define MGLV3D_DL_TEX1    0x08
#define DL_TEX0_4F        0x100     /* S_BATCH: the block's last unit-0 coordinate was a glTexCoord4f */
#define DL_ATTRS (MGLV3D_DL_COLOR | MGLV3D_DL_NORMAL | MGLV3D_DL_TEX0 | MGLV3D_DL_TEX1)

#define DL_ERROR(x, err) GLFlagError((x), 1, (err))

/* --- storage ------------------------------------------------------------------------ */

/* The shapes of call a list replays: U a 32-bit integer (GLenum, GLuint,
 * GLint, GLsizei, GLbitfield), B a GLboolean, F a GLfloat, D a GLdouble, P
 * floats passed by pointer (kept in the list) */
enum
{
    S_V, S_U, S_B, S_UU, S_UB, S_UUU, S_UUUU, S_BBBB,
    S_F, S_FF, S_FFF, S_FFFF, S_UF, S_UFF, S_UUF, S_UP, S_UUP, S_P16,
    S_D, S_DD, S_D6, S_FU, S_FFU, S_CALL, S_QUAD,
    S_BATCH,                    /* a plain block as a backend batch (Compile) */
    S_G4, S_G9                  /* GLU's matrix calls: floats, no context */
};

typedef void (*FnV)(GLcontext);
typedef void (*FnU)(GLcontext, GLenum);
typedef void (*FnB)(GLcontext, GLboolean);
typedef void (*FnUU)(GLcontext, GLenum, GLenum);
typedef void (*FnUB)(GLcontext, GLenum, GLboolean);
typedef void (*FnUUU)(GLcontext, GLenum, GLenum, GLenum);
typedef void (*FnUUUU)(GLcontext, GLenum, GLenum, GLenum, GLenum);
typedef void (*FnBBBB)(GLcontext, GLboolean, GLboolean, GLboolean, GLboolean);
typedef void (*FnF)(GLcontext, GLfloat);
typedef void (*FnFF)(GLcontext, GLfloat, GLfloat);
typedef void (*FnFFF)(GLcontext, GLfloat, GLfloat, GLfloat);
typedef void (*FnFFFF)(GLcontext, GLfloat, GLfloat, GLfloat, GLfloat);
typedef void (*FnUF)(GLcontext, GLenum, GLfloat);
typedef void (*FnUFF)(GLcontext, GLenum, GLfloat, GLfloat);
typedef void (*FnUUF)(GLcontext, GLenum, GLenum, GLfloat);
typedef void (*FnUP)(GLcontext, GLenum, const GLfloat *);
typedef void (*FnUUP)(GLcontext, GLenum, GLenum, const GLfloat *);
typedef void (*FnP16)(GLcontext, const GLfloat *);
typedef void (*FnD)(GLcontext, GLdouble);
typedef void (*FnDD)(GLcontext, GLdouble, GLdouble);
typedef void (*FnD6)(GLcontext, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble);
typedef void (*FnFU)(GLcontext, GLfloat, GLint);
typedef void (*FnFFU)(GLcontext, GLfloat, GLfloat, GLint);
typedef void (*FnG4)(GLfloat, GLfloat, GLfloat, GLfloat);
typedef void (*FnG9)(GLfloat, GLfloat, GLfloat, GLfloat, GLfloat, GLfloat, GLfloat, GLfloat, GLfloat);

/* One list: its calls, each [shape << 16 | words] [function] [arguments] */
struct DList
{
    ULONG *op;
    ULONG n, cap;               /* longwords used, allocated */
    ULONG used;                 /* the name is a list (glGenLists or glNewList) */
    ULONG sub;                  /* the backend's private list with its batches, 0: none */
};

/* A context's lists (made at the first list call, kept in the map below) */
struct ShellDL
{
    struct DList *list;         /* by name; name 0 is never a list */
    ULONG nlist;
    ULONG compiling;            /* the name being made, 0 when none */
    struct DList pend;          /* ... its calls so far: list[compiling] keeps the old list until glEndList */
    ULONG mode;                 /* GL_COMPILE or GL_COMPILE_AND_EXECUTE */
    MGLDispatchTable *table;    /* the task table whose entries point here */
    ULONG full;                 /* a call that found no memory: GL_OUT_OF_MEMORY at glEndList */
    GLUquadricObj *rq;          /* the quadric the recorded quadric calls replay through */
    ULONG running;              /* Run is replaying (its nesting below) */
    ULONG nest_name[DL_NESTING];    /* Run's nested glCallLists: the list, and where it goes on */
    ULONG nest_at[DL_NESTING];
};

union FBits
{
    float f;
    ULONG u;
};

union DBits
{
    double d;
    ULONG u[2];
};

static ULONG UF(float f)
{
    union FBits b;

    b.f = f;
    return b.u;
}

static float FU(ULONG u)
{
    union FBits b;

    b.u = u;
    return b.f;
}

/* Each context's lists: a small map, context -> state (made at its first
 * list call, freed with the context: ShDL_Free). */
#define SHDL_MAX 32
static GLcontext dl_ctx[SHDL_MAX];
static struct ShellDL *dl_state[SHDL_MAX];

static struct ShellDL *State(GLcontext x, ULONG make)
{
    struct ShellDL *st;
    int i, free_i = -1;

    for (i = 0; i < SHDL_MAX; i++) {
        if (dl_ctx[i] == x)
            return dl_state[i];
        if (dl_ctx[i] == (GLcontext)0 && free_i < 0)
            free_i = i;
    }
    if (!make || free_i < 0)
        return NULL;
    st = (struct ShellDL *) AllocVec(sizeof(struct ShellDL), MEMF_ANY | MEMF_CLEAR);
    if (st == NULL)
        return NULL;
    dl_state[free_i] = st;
    dl_ctx[free_i] = x;
    return st;
}

/* Names below need valid: the table grown to cover them */
static BOOL Grow(struct ShellDL *dl, ULONG need)
{
    struct DList *p;
    ULONG n;

    /* FIRST: a name of 0xFFFFFFFF asks for 0 names, which "fit" -- tested
     * the other way round, glNewList(0xFFFFFFFF) wrote the entry in front of
     * the table (GLListFix froze a PiStorm with it) */
    if (need == 0 || need > DL_NAMES)
        return FALSE;               /* a name beyond a million (or one wrapped to 0): no memory */
    if (need <= dl->nlist)
        return TRUE;
    n = dl->nlist ? dl->nlist : 64;
    while (n < need)
        n *= 2;
    p = (struct DList *) AllocVec(n * sizeof(struct DList), MEMF_ANY | MEMF_CLEAR);
    if (p == NULL)
        return FALSE;
    if (dl->list != NULL)
    {
        CopyMem(dl->list, p, dl->nlist * sizeof(struct DList));
        FreeVec(dl->list);
    }
    dl->list = p;
    dl->nlist = n;
    return TRUE;
}

/* x: the list's context, running (inside its call) -- its batches go too; NULL
 * when the context goes (MGLDeleteContext frees its backend lists, and a
 * forgotten one can never run again) */
static void Empty(struct DList *L, GLcontext x)
{
    if (L->op != NULL)
        FreeVec(L->op);
    L->op = NULL;
    L->n = L->cap = 0;
    if (L->sub != 0 && x != NULL)
        GLDeleteLists(x, L->sub, 1);
    L->sub = 0;
}

/* Room for a call of nargs argument words in the list being made: its
 * argument words, or NULL (out of memory: noted, the call is lost) */
static ULONG *Put(struct ShellDL *dl, ULONG shape, APTR fn, ULONG nargs)
{
    struct DList *L;
    ULONG *p;
    ULONG cap;

    L = &dl->pend;
    if (L->n + nargs + 2 > L->cap)
    {
        cap = L->cap ? L->cap * 2 : 256;
        while (cap < L->n + nargs + 2)
            cap *= 2;
        p = (ULONG *) AllocVec(cap * 4, MEMF_ANY);
        if (p == NULL)
        {
            dl->full = 1;
            return NULL;
        }
        if (L->op != NULL)
        {
            CopyMem(L->op, p, L->n * 4);
            FreeVec(L->op);
        }
        L->op = p;
        L->cap = cap;
    }
    p = L->op + L->n;
    p[0] = (shape << 16) | (nargs + 2);
    p[1] = (ULONG) fn;
    L->n += nargs + 2;
    return p + 2;
}

/* How many floats a ...fv call reads for pname (GL's tables) */
static ULONG Count(GLenum pname)
{
    switch (pname)
    {
        case GL_AMBIENT: case GL_DIFFUSE: case GL_SPECULAR: case GL_POSITION:
        case GL_EMISSION: case GL_AMBIENT_AND_DIFFUSE: case GL_FOG_COLOR:
        case GL_LIGHT_MODEL_AMBIENT: case GL_OBJECT_PLANE: case GL_EYE_PLANE:
        case GL_TEXTURE_ENV_COLOR:
            return 4;
        case GL_SPOT_DIRECTION: case GL_COLOR_INDEXES:
            return 3;
    }
    return 1;
}

/* --- recording: one function a shape ------------------------------------------------------
 * Each returns TRUE when the call is to run now as well (GL_COMPILE_AND_EXECUTE). */

static BOOL Rec(GLcontext x, ULONG shape, APTR fn, ULONG n, const ULONG *a)
{
    struct ShellDL *dl;
    ULONG *p;
    ULONG i;

    if (x == NULL || (dl = State(x, 0)) == NULL || dl->compiling == 0)
        return x != NULL;           /* not making a list (another context): just run it */
    p = Put(dl, shape, fn, n);
    if (p != NULL)
        for (i = 0; i < n; i++)
            p[i] = a[i];
    return dl->mode == GL_COMPILE_AND_EXECUTE;
}

static BOOL R0(GLcontext x, ULONG shape, APTR fn)
{
    return Rec(x, shape, fn, 0, NULL);
}

static BOOL R1(GLcontext x, ULONG shape, APTR fn, ULONG a0)
{
    ULONG a[1];

    a[0] = a0;
    return Rec(x, shape, fn, 1, a);
}

static BOOL R2(GLcontext x, ULONG shape, APTR fn, ULONG a0, ULONG a1)
{
    ULONG a[2];

    a[0] = a0;
    a[1] = a1;
    return Rec(x, shape, fn, 2, a);
}

static BOOL R3(GLcontext x, ULONG shape, APTR fn, ULONG a0, ULONG a1, ULONG a2)
{
    ULONG a[3];

    a[0] = a0;
    a[1] = a1;
    a[2] = a2;
    return Rec(x, shape, fn, 3, a);
}

static BOOL R4(GLcontext x, ULONG shape, APTR fn, ULONG a0, ULONG a1, ULONG a2, ULONG a3)
{
    ULONG a[4];

    a[0] = a0;
    a[1] = a1;
    a[2] = a2;
    a[3] = a3;
    return Rec(x, shape, fn, 4, a);
}

/* ...fv with pname: [enum(s)] [count] [count floats] */
static BOOL RVec(GLcontext x, ULONG shape, APTR fn, ULONG e0, ULONG e1, ULONG ne, const GLfloat *v,
                 ULONG nv)
{
    ULONG a[2 + 1 + 16];
    ULONG i, k;

    k = 0;
    a[k++] = e0;
    if (ne == 2)
        a[k++] = e1;
    a[k++] = nv;
    for (i = 0; i < nv; i++)
        a[k++] = v ? UF(v[i]) : 0;
    return Rec(x, shape, fn, k, a);
}

static BOOL RDoubles(GLcontext x, ULONG shape, APTR fn, const GLdouble *d, ULONG nd)
{
    ULONG a[12];
    union DBits b;
    ULONG i;

    for (i = 0; i < nd; i++)
    {
        b.d = d[i];
        a[2 * i] = b.u[0];
        a[2 * i + 1] = b.u[1];
    }
    return Rec(x, shape, fn, 2 * nd, a);
}

/* --- the recorders, by the call they stand in for ------------------------------------- */

#define FN(name) ((APTR) LIB.name)

/* glBegin/glEnd: the backend's, which honour glPolygonMode (made and replayed) */
static void Rec_GLBegin(GLcontext x, GLenum m)          { if (R1(x, S_U, FN(GLBegin), m)) EXE.GLBegin(x, m); }
static void Rec_GLEnd(GLcontext x)                      { if (R0(x, S_V, FN(GLEnd))) EXE.GLEnd(x); }
static void Rec_GLLoadIdentity(GLcontext x)             { if (R0(x, S_V, FN(GLLoadIdentity))) EXE.GLLoadIdentity(x); }
static void Rec_GLPushMatrix(GLcontext x)               { if (R0(x, S_V, FN(GLPushMatrix))) EXE.GLPushMatrix(x); }
static void Rec_GLPopMatrix(GLcontext x)                { if (R0(x, S_V, FN(GLPopMatrix))) EXE.GLPopMatrix(x); }
static void Rec_GLMatrixMode(GLcontext x, GLenum m)     { if (R1(x, S_U, FN(GLMatrixMode), m)) EXE.GLMatrixMode(x, m); }
static void Rec_GLShadeModel(GLcontext x, GLenum m)     { if (R1(x, S_U, FN(GLShadeModel), m)) EXE.GLShadeModel(x, m); }
static void Rec_GLCullFace(GLcontext x, GLenum m)       { if (R1(x, S_U, FN(GLCullFace), m)) EXE.GLCullFace(x, m); }
static void Rec_GLFrontFace(GLcontext x, GLenum m)      { if (R1(x, S_U, FN(GLFrontFace), m)) EXE.GLFrontFace(x, m); }
static void Rec_GLDepthFunc(GLcontext x, GLenum f)      { if (R1(x, S_U, FN(GLDepthFunc), f)) EXE.GLDepthFunc(x, f); }
static void Rec_GLActiveTextureARB(GLcontext x, GLenum u) { if (R1(x, S_U, FN(GLActiveTextureARB), u)) EXE.GLActiveTextureARB(x, u); }
static void Rec_GLBlendEquation(GLcontext x, GLenum m)  { if (R1(x, S_U, FN(GLBlendEquation), m)) EXE.GLBlendEquation(x, m); }
static void Rec_GLClear(GLcontext x, GLbitfield m)      { if (R1(x, S_U, FN(GLClear), m)) EXE.GLClear(x, m); }
static void Rec_GLDepthMask(GLcontext x, GLboolean f)   { if (R1(x, S_B, FN(GLDepthMask), f)) EXE.GLDepthMask(x, f); }
static void Rec_GLBlendFunc(GLcontext x, GLenum s, GLenum d) { if (R2(x, S_UU, FN(GLBlendFunc), s, d)) EXE.GLBlendFunc(x, s, d); }
static void Rec_GLPolygonMode(GLcontext x, GLenum f, GLenum m) { if (R2(x, S_UU, FN(GLPolygonMode), f, m)) EXE.GLPolygonMode(x, f, m); }
static void Rec_GLColorMaterial(GLcontext x, GLenum f, GLenum m) { if (R2(x, S_UU, FN(GLColorMaterial), f, m)) EXE.GLColorMaterial(x, f, m); }
static void Rec_GLHint(GLcontext x, GLenum t, GLenum m) { if (R2(x, S_UU, FN(GLHint), t, m)) EXE.GLHint(x, t, m); }
static void Rec_GLBindTexture(GLcontext x, GLenum t, GLuint n) { if (R2(x, S_UU, FN(GLBindTexture), t, n)) EXE.GLBindTexture(x, t, n); }
static void Rec_MGLSetState(GLcontext x, GLenum c, GLboolean s) { if (R2(x, S_UB, FN(MGLSetState), c, s)) EXE.MGLSetState(x, c, s); }
static void Rec_GLTexGeni(GLcontext x, GLenum c, GLenum m, GLenum p) { if (R3(x, S_UUU, FN(GLTexGeni), c, m, p)) EXE.GLTexGeni(x, c, m, p); }
static void Rec_GLTexEnvi(GLcontext x, GLenum t, GLenum p, GLint v) { if (R3(x, S_UUU, FN(GLTexEnvi), t, p, (ULONG) v)) EXE.GLTexEnvi(x, t, p, v); }
static void Rec_GLTexParameteri(GLcontext x, GLenum t, GLenum p, GLint v) { if (R3(x, S_UUU, FN(GLTexParameteri), t, p, (ULONG) v)) EXE.GLTexParameteri(x, t, p, v); }
static void Rec_GLBlendFuncSeparate(GLcontext x, GLenum a, GLenum b, GLenum c, GLenum d) { if (R4(x, S_UUUU, FN(GLBlendFuncSeparate), a, b, c, d)) EXE.GLBlendFuncSeparate(x, a, b, c, d); }
static void Rec_GLScissor(GLcontext x, GLint a, GLint b, GLsizei w, GLsizei h) { if (R4(x, S_UUUU, FN(GLScissor), (ULONG) a, (ULONG) b, (ULONG) w, (ULONG) h)) EXE.GLScissor(x, a, b, w, h); }
static void Rec_GLViewport(GLcontext x, GLint a, GLint b, GLsizei w, GLsizei h) { if (R4(x, S_UUUU, FN(GLViewport), (ULONG) a, (ULONG) b, (ULONG) w, (ULONG) h)) EXE.GLViewport(x, a, b, w, h); }
static void Rec_GLColorMask(GLcontext x, GLboolean r, GLboolean g, GLboolean b, GLboolean a) { if (R4(x, S_BBBB, FN(GLColorMask), r, g, b, a)) EXE.GLColorMask(x, r, g, b, a); }
static void Rec_GLPointSize(GLcontext x, GLfloat s)     { if (R1(x, S_F, FN(GLPointSize), UF(s))) EXE.GLPointSize(x, s); }
static void Rec_GLLineWidth(GLcontext x, GLfloat w)     { if (R1(x, S_F, FN(GLLineWidth), UF(w))) EXE.GLLineWidth(x, w); }
static void Rec_GLPolygonOffset(GLcontext x, GLfloat f, GLfloat u) { if (R2(x, S_FF, FN(GLPolygonOffset), UF(f), UF(u))) EXE.GLPolygonOffset(x, f, u); }
static void Rec_GLTexCoord2f(GLcontext x, GLfloat s, GLfloat t) { if (R2(x, S_FF, FN(GLTexCoord2f), UF(s), UF(t))) EXE.GLTexCoord2f(x, s, t); }
static void Rec_GLTexCoord2fv(GLcontext x, GLfloat *v)  { Rec_GLTexCoord2f(x, v[0], v[1]); }
static void Rec_GLNormal3f(GLcontext x, GLfloat a, GLfloat b, GLfloat c) { if (R3(x, S_FFF, FN(GLNormal3f), UF(a), UF(b), UF(c))) EXE.GLNormal3f(x, a, b, c); }
static void Rec_GLNormal3fv(GLcontext x, GLfloat *n)    { Rec_GLNormal3f(x, n[0], n[1], n[2]); }
static void Rec_GLScalef(GLcontext x, GLfloat a, GLfloat b, GLfloat c) { if (R3(x, S_FFF, FN(GLScalef), UF(a), UF(b), UF(c))) EXE.GLScalef(x, a, b, c); }
static void Rec_GLScaled(GLcontext x, GLdouble a, GLdouble b, GLdouble c) { Rec_GLScalef(x, (GLfloat) a, (GLfloat) b, (GLfloat) c); }
static void Rec_GLTranslatef(GLcontext x, GLfloat a, GLfloat b, GLfloat c) { if (R3(x, S_FFF, FN(GLTranslatef), UF(a), UF(b), UF(c))) EXE.GLTranslatef(x, a, b, c); }
static void Rec_GLTranslated(GLcontext x, GLdouble a, GLdouble b, GLdouble c) { Rec_GLTranslatef(x, (GLfloat) a, (GLfloat) b, (GLfloat) c); }
static void Rec_GLVertex4f(GLcontext x, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { if (R4(x, S_FFFF, FN(GLVertex4f), UF(a), UF(b), UF(c), UF(d))) EXE.GLVertex4f(x, a, b, c, d); }
static void Rec_GLVertex2fv(GLcontext x, GLfloat *v)    { Rec_GLVertex4f(x, v[0], v[1], 0.0f, 1.0f); }
static void Rec_GLVertex3fv(GLcontext x, GLfloat *v)    { Rec_GLVertex4f(x, v[0], v[1], v[2], 1.0f); }
static void Rec_GLVertex4fv(GLcontext x, GLfloat *v)    { Rec_GLVertex4f(x, v[0], v[1], v[2], v[3]); }
static void Rec_GLColor4f(GLcontext x, GLfloat r, GLfloat g, GLfloat b, GLfloat a) { if (R4(x, S_FFFF, FN(GLColor4f), UF(r), UF(g), UF(b), UF(a))) EXE.GLColor4f(x, r, g, b, a); }
static void Rec_GLColor3fv(GLcontext x, GLfloat *v)     { Rec_GLColor4f(x, v[0], v[1], v[2], 1.0f); }
static void Rec_GLColor4fv(GLcontext x, GLfloat *v)     { Rec_GLColor4f(x, v[0], v[1], v[2], v[3]); }
static void Rec_GLColor4ub(GLcontext x, GLubyte r, GLubyte g, GLubyte b, GLubyte a)
{
    Rec_GLColor4f(x, r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}
static void Rec_GLColor3ubv(GLcontext x, GLubyte *v)    { Rec_GLColor4ub(x, v[0], v[1], v[2], 255); }
static void Rec_GLColor4ubv(GLcontext x, GLubyte *v)    { Rec_GLColor4ub(x, v[0], v[1], v[2], v[3]); }
static void Rec_GLTexCoord4f(GLcontext x, GLfloat s, GLfloat t, GLfloat r, GLfloat q) { if (R4(x, S_FFFF, FN(GLTexCoord4f), UF(s), UF(t), UF(r), UF(q))) EXE.GLTexCoord4f(x, s, t, r, q); }
static void Rec_GLTexCoord4fv(GLcontext x, GLfloat *v)  { Rec_GLTexCoord4f(x, v[0], v[1], v[2], v[3]); }
static void Rec_GLRotatef(GLcontext x, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { if (R4(x, S_FFFF, FN(GLRotatef), UF(a), UF(b), UF(c), UF(d))) EXE.GLRotatef(x, a, b, c, d); }
static void Rec_GLRotated(GLcontext x, GLdouble a, GLdouble b, GLdouble c, GLdouble d)
{
    Rec_GLRotatef(x, (GLfloat) a, (GLfloat) b, (GLfloat) c, (GLfloat) d);
}
static void Rec_GLClearColor(GLcontext x, GLclampf r, GLclampf g, GLclampf b, GLclampf a) { if (R4(x, S_FFFF, FN(GLClearColor), UF(r), UF(g), UF(b), UF(a))) EXE.GLClearColor(x, r, g, b, a); }
static void Rec_GLAlphaFunc(GLcontext x, GLenum f, GLclampf r) { if (R2(x, S_UF, FN(GLAlphaFunc), f, UF(r))) EXE.GLAlphaFunc(x, f, r); }
static void Rec_GLFogf(GLcontext x, GLenum p, GLfloat v) { if (R2(x, S_UF, FN(GLFogf), p, UF(v))) EXE.GLFogf(x, p, v); }
static void Rec_GLLightModelf(GLcontext x, GLenum p, GLfloat v) { if (R2(x, S_UF, FN(GLLightModelf), p, UF(v))) EXE.GLLightModelf(x, p, v); }
static void Rec_GLMultiTexCoord2fARB(GLcontext x, GLenum u, GLfloat s, GLfloat t) { if (R3(x, S_UFF, FN(GLMultiTexCoord2fARB), u, UF(s), UF(t))) EXE.GLMultiTexCoord2fARB(x, u, s, t); }
static void Rec_GLMultiTexCoord2fvARB(GLcontext x, GLenum u, GLfloat *v) { Rec_GLMultiTexCoord2fARB(x, u, v[0], v[1]); }
static void Rec_GLLightf(GLcontext x, GLenum l, GLenum p, GLfloat v) { if (R3(x, S_UUF, FN(GLLightf), l, p, UF(v))) EXE.GLLightf(x, l, p, v); }
static void Rec_GLMaterialf(GLcontext x, GLenum f, GLenum p, GLfloat v) { if (R3(x, S_UUF, FN(GLMaterialf), f, p, UF(v))) EXE.GLMaterialf(x, f, p, v); }
static void Rec_GLFogfv(GLcontext x, GLenum p, GLfloat *v) { if (RVec(x, S_UP, FN(GLFogfv), p, 0, 1, v, Count(p))) EXE.GLFogfv(x, p, v); }
static void Rec_GLLightModelfv(GLcontext x, GLenum p, const GLfloat *v) { if (RVec(x, S_UP, FN(GLLightModelfv), p, 0, 1, v, Count(p))) EXE.GLLightModelfv(x, p, v); }
static void Rec_GLLightfv(GLcontext x, GLenum l, GLenum p, const GLfloat *v) { if (RVec(x, S_UUP, FN(GLLightfv), l, p, 2, v, Count(p))) EXE.GLLightfv(x, l, p, v); }
static void Rec_GLMaterialfv(GLcontext x, GLenum f, GLenum p, const GLfloat *v) { if (RVec(x, S_UUP, FN(GLMaterialfv), f, p, 2, v, Count(p))) EXE.GLMaterialfv(x, f, p, v); }
static void Rec_GLTexGenfv(GLcontext x, GLenum c, GLenum p, const GLfloat *v) { if (RVec(x, S_UUP, FN(GLTexGenfv), c, p, 2, v, Count(p))) EXE.GLTexGenfv(x, c, p, v); }
static void Rec_GLTexEnvfv(GLcontext x, GLenum t, GLenum p, const GLfloat *v) { if (RVec(x, S_UUP, FN(GLTexEnvfv), t, p, 2, v, Count(p))) EXE.GLTexEnvfv(x, t, p, v); }

static BOOL RMatrix(GLcontext x, APTR fn, const GLfloat *m)
{
    ULONG a[16];
    ULONG i;

    for (i = 0; i < 16; i++)
        a[i] = UF(m[i]);
    return Rec(x, S_P16, fn, 16, a);
}

static void Rec_GLLoadMatrixf(GLcontext x, const GLfloat *m) { if (RMatrix(x, FN(GLLoadMatrixf), m)) EXE.GLLoadMatrixf(x, m); }
static void Rec_GLMultMatrixf(GLcontext x, const GLfloat *m) { if (RMatrix(x, FN(GLMultMatrixf), m)) EXE.GLMultMatrixf(x, m); }

static void Rec_GLLoadMatrixd(GLcontext x, const GLdouble *m)
{
    GLfloat f[16];
    ULONG i;

    for (i = 0; i < 16; i++)
        f[i] = (GLfloat) m[i];
    Rec_GLLoadMatrixf(x, f);
}

static void Rec_GLMultMatrixd(GLcontext x, const GLdouble *m)
{
    GLfloat f[16];
    ULONG i;

    for (i = 0; i < 16; i++)
        f[i] = (GLfloat) m[i];
    Rec_GLMultMatrixf(x, f);
}

static void Rec_GLClearDepth(GLcontext x, GLclampd d)
{
    if (RDoubles(x, S_D, FN(GLClearDepth), &d, 1))
        EXE.GLClearDepth(x, d);
}

static void Rec_GLDepthRange(GLcontext x, GLclampd n, GLclampd f)
{
    GLdouble d[2];

    d[0] = n;
    d[1] = f;
    if (RDoubles(x, S_DD, FN(GLDepthRange), d, 2))
        EXE.GLDepthRange(x, n, f);
}

static void Rec_GLFrustum(GLcontext x, GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n,
                          GLdouble f)
{
    GLdouble d[6];

    d[0] = l; d[1] = r; d[2] = b; d[3] = t; d[4] = n; d[5] = f;
    if (RDoubles(x, S_D6, FN(GLFrustum), d, 6))
        EXE.GLFrustum(x, l, r, b, t, n, f);
}

static void Rec_GLOrtho(GLcontext x, GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n,
                        GLdouble f)
{
    GLdouble d[6];

    d[0] = l; d[1] = r; d[2] = b; d[3] = t; d[4] = n; d[5] = f;
    if (RDoubles(x, S_D6, FN(GLOrtho), d, 6))
        EXE.GLOrtho(x, l, r, b, t, n, f);
}

static void Rec_GLRotatefEXT(GLcontext x, GLfloat a, const GLint xyz)
{
    if (R2(x, S_FU, FN(GLRotatefEXT), UF(a), (ULONG) xyz))
        EXE.GLRotatefEXT(x, a, xyz);
}

static void Rec_GLRotatefEXTs(GLcontext x, GLfloat s, GLfloat c, const GLint xyz)
{
    if (R3(x, S_FFU, FN(GLRotatefEXTs), UF(s), UF(c), (ULONG) xyz))
        EXE.GLRotatefEXTs(x, s, c, xyz);
}

/* gluSphere, gluCylinder, gluDisk: no context argument (the task's). GLU
 * compiles the calls a quadric makes, so the list keeps the quadric's settings
 * as they are now (normals, texture, draw style, orientation; glu.c's struct
 * is its own, mglv3d_QuadricGet) with the call's arguments, and replays them
 * through a quadric of the context's own (dl->rq, made at the first such
 * call): the program may change or delete its quadric after glEndList. The
 * GLUT solids (no quadric) are recorded the same way. */
enum { Q_SPHERE, Q_CYLINDER, Q_DISK, Q_CUBE, Q_SSPHERE, Q_CONE, Q_TORUS, Q_DODECA };

/* The context a context-less call (GLU, GLUT) records into: the calling
 * task's (Sh_TaskContext). A program's drawing subtask whose calls went
 * direct has none on record -- the shell never saw a call of it -- and its
 * GLU call was lost (neither recorded nor run). It came through a table
 * holding a list's recorders, so through the table of a context making one:
 * that context, when only one is making a list (always so in direct mode,
 * where one context lives). NULL when none or several are. */
static GLcontext RecContext(void)
{
    GLcontext x = Sh_TaskContext();
    GLcontext one = (GLcontext)0;
    int i, n = 0;

    if (x != (GLcontext)0)
        return x;
    Forbid();
    for (i = 0; i < SHDL_MAX; i++)
        if (dl_ctx[i] != (GLcontext)0 && dl_state[i] != NULL && dl_state[i]->compiling != 0) {
            one = dl_ctx[i];
            n++;
        }
    Permit();
    return (n == 1) ? one : (GLcontext)0;
}

/* [kind] [normals texture style orientation] [a b c] [s1 s2] */
static BOOL RShape(GLUquadricObj *q, ULONG kind, float a, float b, float c, LONG s1, LONG s2)
{
    ULONG v[10];
    GLenum st[4];
    GLcontext x = RecContext();
    struct ShellDL *dl;
    ULONG i;

    if (x == NULL || (dl = State(x, 0)) == NULL || dl->compiling == 0)
        return x != NULL;           /* not making a list: just run it */
    if (kind <= Q_DISK)
    {
        if (q == NULL)
            return TRUE;            /* not recorded; run now, it reports GL_INVALID_VALUE */
        if (dl->rq == NULL && (dl->rq = LIB.GLUNewQuadric()) == NULL)
        {
            dl->full = 1;           /* nothing to replay it through: not recorded */
            return dl->mode == GL_COMPILE_AND_EXECUTE;
        }
        mglv3d_QuadricGet(q, st);
    }
    else
        st[0] = st[1] = st[2] = st[3] = 0;
    v[0] = kind;
    for (i = 0; i < 4; i++)
        v[1 + i] = st[i];
    v[5] = UF(a);
    v[6] = UF(b);
    v[7] = UF(c);
    v[8] = (ULONG) s1;
    v[9] = (ULONG) s2;
    return Rec(x, S_QUAD, NULL, 10, v);
}

static void Rec_GLUSphere(GLUquadricObj *q, GLdouble r, GLint sl, GLint st)
{
    if (RShape(q, Q_SPHERE, (float) r, 0.0f, 0.0f, sl, st))
        EXE.GLUSphere(q, r, sl, st);
}

static void Rec_GLUCylinder(GLUquadricObj *q, GLdouble b, GLdouble t, GLdouble h, GLint sl, GLint st)
{
    if (RShape(q, Q_CYLINDER, (float) b, (float) t, (float) h, sl, st))
        EXE.GLUCylinder(q, b, t, h, sl, st);
}

static void Rec_GLUDisk(GLUquadricObj *q, GLdouble in, GLdouble out, GLint sl, GLint lo)
{
    if (RShape(q, Q_DISK, (float) in, (float) out, 0.0f, sl, lo))
        EXE.GLUDisk(q, in, out, sl, lo);
}

static void Rec_GLUTSolidCube(GLdouble sz)
{
    if (RShape(NULL, Q_CUBE, (float) sz, 0.0f, 0.0f, 0, 0))
        EXE.GLUTSolidCube(sz);
}

static void Rec_GLUTSolidSphere(GLdouble r, GLint sl, GLint st)
{
    if (RShape(NULL, Q_SSPHERE, (float) r, 0.0f, 0.0f, sl, st))
        EXE.GLUTSolidSphere(r, sl, st);
}

static void Rec_GLUTSolidCone(GLdouble b, GLdouble h, GLint sl, GLint st)
{
    if (RShape(NULL, Q_CONE, (float) b, (float) h, 0.0f, sl, st))
        EXE.GLUTSolidCone(b, h, sl, st);
}

static void Rec_GLUTSolidTorus(GLdouble in, GLdouble out, GLint sides, GLint rings)
{
    if (RShape(NULL, Q_TORUS, (float) in, (float) out, 0.0f, sides, rings))
        EXE.GLUTSolidTorus(in, out, sides, rings);
}

static void Rec_GLUTSolidDodecahedron(void)
{
    if (RShape(NULL, Q_DODECA, 0.0f, 0.0f, 0.0f, 0, 0))
        EXE.GLUTSolidDodecahedron();
}

/* gluPerspective and gluLookAt: the backend's multiply the matrix directly
 * (glu.c's glFrustum/glMultMatrixf), past this table, so they are recorded as
 * themselves and replayed on the running context. */
static void Rec_GLUPerspective(GLfloat fovy, GLfloat aspect, GLfloat zn, GLfloat zf)
{
    ULONG v[4];

    v[0] = UF(fovy);
    v[1] = UF(aspect);
    v[2] = UF(zn);
    v[3] = UF(zf);
    if (Rec(RecContext(), S_G4, FN(GLUPerspective), 4, v))
        EXE.GLUPerspective(fovy, aspect, zn, zf);
}

static void Rec_GLULookAt(GLfloat ex, GLfloat ey, GLfloat ez, GLfloat cx, GLfloat cy, GLfloat cz,
                          GLfloat ux, GLfloat uy, GLfloat uz)
{
    ULONG v[9];

    v[0] = UF(ex); v[1] = UF(ey); v[2] = UF(ez);
    v[3] = UF(cx); v[4] = UF(cy); v[5] = UF(cz);
    v[6] = UF(ux); v[7] = UF(uy); v[8] = UF(uz);
    if (Rec(RecContext(), S_G9, FN(GLULookAt), 9, v))
        EXE.GLULookAt(ex, ey, ez, cx, cy, cz, ux, uy, uz);
}

/* glArrayElement inside a list: GL 1.1 reads the arrays when the list is
 * made, so the values element i gives now are recorded as the calls they
 * amount to (texture coordinates, colour, normal, then the vertex, GL's
 * order), read as the backend's own gather reads them
 * (mglv3d_ElementValues). A block of them is plain then, and replays as a
 * batch. Under GL_COMPILE_AND_EXECUTE the element runs now as well. */
static void Rec_GLArrayElement(GLcontext x, GLint i)
{
    struct ShellDL *dl;
    GLfloat v[15];
    GLuint has;

    if (x != NULL && (dl = State(x, 0)) != NULL && dl->compiling != 0)
    {
        has = mglv3d_ElementValues(x, i, v);
        if (has & MGLV3D_DL_TEX0)
            R2(x, S_FF, FN(GLTexCoord2f), UF(v[11]), UF(v[12]));
        if (has & MGLV3D_DL_TEX1)
            R3(x, S_UFF, FN(GLMultiTexCoord2fARB), GL_TEXTURE1_ARB, UF(v[13]), UF(v[14]));
        if (has & MGLV3D_DL_COLOR)
            R4(x, S_FFFF, FN(GLColor4f), UF(v[4]), UF(v[5]), UF(v[6]), UF(v[7]));
        if (has & MGLV3D_DL_NORMAL)
            R3(x, S_FFF, FN(GLNormal3f), UF(v[8]), UF(v[9]), UF(v[10]));
        if (has & DL_EL_VERTEX)
            R4(x, S_FFFF, FN(GLVertex4f), UF(v[0]), UF(v[1]), UF(v[2]), UF(v[3]));
        if (dl->mode != GL_COMPILE_AND_EXECUTE)
            return;
    }
    if (x != NULL)
        EXE.GLArrayElement(x, i);
}

/* A glCallList inside a list being made: recorded; under
 * GL_COMPILE_AND_EXECUTE run through the table base like any other call (so
 * it is locked, and on a live context only, when several contexts live). */
static void Rec_GLCallList(GLcontext x, GLuint list)
{
    if (R1(x, S_CALL, NULL, list))
        EXE.GLCallList(x, list);
}

/* The entries a list records, and their recorders */
static const struct
{
    UWORD off;
    APTR rec;
} swap[] =
{
#define SW(name) { offsetof(MGLDispatchTable, name), (APTR) Rec_##name }
    SW(GLBegin), SW(GLEnd), SW(GLLoadIdentity), SW(GLPushMatrix), SW(GLPopMatrix),
    SW(GLMatrixMode), SW(GLShadeModel), SW(GLCullFace), SW(GLFrontFace), SW(GLDepthFunc),
    SW(GLActiveTextureARB), SW(GLBlendEquation), SW(GLClear), SW(GLDepthMask), SW(GLBlendFunc),
    SW(GLPolygonMode), SW(GLColorMaterial), SW(GLHint), SW(GLBindTexture), SW(MGLSetState),
    SW(GLTexGeni), SW(GLTexEnvi), SW(GLTexParameteri), SW(GLBlendFuncSeparate), SW(GLScissor),
    SW(GLViewport), SW(GLColorMask), SW(GLPointSize), SW(GLLineWidth), SW(GLPolygonOffset),
    SW(GLTexCoord2f), SW(GLTexCoord2fv), SW(GLNormal3f), SW(GLNormal3fv), SW(GLScalef),
    SW(GLScaled), SW(GLTranslatef), SW(GLTranslated), SW(GLVertex4f), SW(GLVertex2fv),
    SW(GLVertex3fv), SW(GLVertex4fv), SW(GLColor4f), SW(GLColor3fv), SW(GLColor4fv),
    SW(GLColor4ub), SW(GLColor3ubv), SW(GLColor4ubv), SW(GLTexCoord4f), SW(GLTexCoord4fv),
    SW(GLRotatef), SW(GLRotated), SW(GLClearColor), SW(GLAlphaFunc), SW(GLFogf),
    SW(GLLightModelf), SW(GLMultiTexCoord2fARB), SW(GLMultiTexCoord2fvARB), SW(GLLightf),
    SW(GLMaterialf), SW(GLFogfv), SW(GLLightModelfv), SW(GLLightfv), SW(GLMaterialfv),
    SW(GLTexGenfv), SW(GLTexEnvfv), SW(GLLoadMatrixf), SW(GLMultMatrixf), SW(GLLoadMatrixd),
    SW(GLMultMatrixd), SW(GLClearDepth), SW(GLDepthRange), SW(GLFrustum), SW(GLOrtho),
    SW(GLRotatefEXT), SW(GLRotatefEXTs), SW(GLCallList), SW(GLUSphere), SW(GLUCylinder), SW(GLUDisk),
    SW(GLArrayElement), SW(GLUTSolidCube), SW(GLUTSolidSphere), SW(GLUTSolidCone), SW(GLUTSolidTorus),
    SW(GLUTSolidDodecahedron), SW(GLUPerspective), SW(GLULookAt)
#undef SW
};

/* Under Forbid: minigl_library.c rewrites a task's table (another program
 * made or deleted a context: Retable) under Forbid too, and a swap it cut in
 * two left backend entries in a table it had just wrapped -- unlocked calls
 * on another program's state. (Nested in the callers that hold Forbid.) */
static void Swap(MGLDispatchTable *t, BOOL in)
{
    ULONG i;
    APTR *e;

    Forbid();
    for (i = 0; i < sizeof(swap) / sizeof(swap[0]); i++)
    {
        e = (APTR *) ((UBYTE *) t + swap[i].off);
        *e = in ? swap[i].rec : *(APTR *) ((UBYTE *) Sh_BaseOf(t) + swap[i].off);
    }
    Permit();
}

/* TRUE when a list is still being made through table t (by any context). */
static BOOL OtherCompiles(MGLDispatchTable *t)
{
    int i;

    if (t == NULL)
        return FALSE;
    for (i = 0; i < SHDL_MAX; i++)
        if (dl_ctx[i] != (GLcontext)0 && dl_state[i] != NULL && dl_state[i]->compiling != 0
            && dl_state[i]->table == t)
            return TRUE;
    return FALSE;
}

/* --- replay ---------------------------------------------------------------------------- */

/* One recorded call p (its header word first), but a nested glCallList (Run) */
static void Exec(GLcontext x, struct ShellDL *dl, const ULONG *p)
{
    const ULONG *a = p + 2;
    APTR fn = (APTR) p[1];
    ULONG n = p[0] & 0xffff;
    GLfloat v[16];
    union DBits d[6];
    GLenum st[4];
    ULONG i;

    switch (p[0] >> 16)
    {
        case S_V:    ((FnV) fn)(x); break;
        case S_U:    ((FnU) fn)(x, a[0]); break;
        case S_B:    ((FnB) fn)(x, (GLboolean) a[0]); break;
        case S_UU:   ((FnUU) fn)(x, a[0], a[1]); break;
        case S_UB:   ((FnUB) fn)(x, a[0], (GLboolean) a[1]); break;
        case S_UUU:  ((FnUUU) fn)(x, a[0], a[1], a[2]); break;
        case S_UUUU: ((FnUUUU) fn)(x, a[0], a[1], a[2], a[3]); break;
        case S_BBBB: ((FnBBBB) fn)(x, (GLboolean) a[0], (GLboolean) a[1], (GLboolean) a[2],
                                   (GLboolean) a[3]); break;
        case S_F:    ((FnF) fn)(x, FU(a[0])); break;
        case S_FF:   ((FnFF) fn)(x, FU(a[0]), FU(a[1])); break;
        case S_FFF:  ((FnFFF) fn)(x, FU(a[0]), FU(a[1]), FU(a[2])); break;
        case S_FFFF: ((FnFFFF) fn)(x, FU(a[0]), FU(a[1]), FU(a[2]), FU(a[3])); break;
        case S_UF:   ((FnUF) fn)(x, a[0], FU(a[1])); break;
        case S_UFF:  ((FnUFF) fn)(x, a[0], FU(a[1]), FU(a[2])); break;
        case S_UUF:  ((FnUUF) fn)(x, a[0], a[1], FU(a[2])); break;
        case S_UP:
            for (i = 0; i < a[1] && i < 16; i++)
                v[i] = FU(a[2 + i]);
            ((FnUP) fn)(x, a[0], v);
            break;
        case S_UUP:
            for (i = 0; i < a[2] && i < 16; i++)
                v[i] = FU(a[3 + i]);
            ((FnUUP) fn)(x, a[0], a[1], v);
            break;
        case S_P16:
            for (i = 0; i < 16; i++)
                v[i] = FU(a[i]);
            ((FnP16) fn)(x, v);
            break;
        case S_D:
        case S_DD:
        case S_D6:
            for (i = 0; i < 6 && 2 * i + 1 < n - 2; i++)
            {
                d[i].u[0] = a[2 * i];
                d[i].u[1] = a[2 * i + 1];
            }
            if ((p[0] >> 16) == S_D)
                ((FnD) fn)(x, d[0].d);
            else if ((p[0] >> 16) == S_DD)
                ((FnDD) fn)(x, d[0].d, d[1].d);
            else
                ((FnD6) fn)(x, d[0].d, d[1].d, d[2].d, d[3].d, d[4].d, d[5].d);
            break;
        case S_FU:   ((FnFU) fn)(x, FU(a[0]), (GLint) a[1]); break;
        case S_FFU:  ((FnFFU) fn)(x, FU(a[0]), FU(a[1]), (GLint) a[2]); break;
        case S_QUAD:
            if (a[0] <= Q_DISK)
            {
                if (dl == NULL || dl->rq == NULL)
                    break;          /* (cannot happen: recorded only with one) */
                for (i = 0; i < 4; i++)
                    st[i] = a[1 + i];
                mglv3d_QuadricSet(dl->rq, st);
            }
            if (a[0] == Q_SPHERE)
                LIB.GLUSphere(dl->rq, (GLdouble) FU(a[5]), (GLint) a[8], (GLint) a[9]);
            else if (a[0] == Q_CYLINDER)
                LIB.GLUCylinder(dl->rq, (GLdouble) FU(a[5]), (GLdouble) FU(a[6]), (GLdouble) FU(a[7]),
                                (GLint) a[8], (GLint) a[9]);
            else if (a[0] == Q_DISK)
                LIB.GLUDisk(dl->rq, (GLdouble) FU(a[5]), (GLdouble) FU(a[6]), (GLint) a[8], (GLint) a[9]);
            else if (a[0] == Q_CUBE)
                LIB.GLUTSolidCube((GLdouble) FU(a[5]));
            else if (a[0] == Q_SSPHERE)
                LIB.GLUTSolidSphere((GLdouble) FU(a[5]), (GLint) a[8], (GLint) a[9]);
            else if (a[0] == Q_CONE)
                LIB.GLUTSolidCone((GLdouble) FU(a[5]), (GLdouble) FU(a[6]), (GLint) a[8], (GLint) a[9]);
            else if (a[0] == Q_TORUS)
                LIB.GLUTSolidTorus((GLdouble) FU(a[5]), (GLdouble) FU(a[6]), (GLint) a[8], (GLint) a[9]);
            else
                LIB.GLUTSolidDodecahedron();
            break;
        case S_G4:   ((FnG4) fn)(FU(a[0]), FU(a[1]), FU(a[2]), FU(a[3])); break;
        case S_G9:
            ((FnG9) fn)(FU(a[0]), FU(a[1]), FU(a[2]), FU(a[3]), FU(a[4]), FU(a[5]), FU(a[6]), FU(a[7]),
                        FU(a[8]));
            break;
        case S_BATCH:
            /* What the block's calls leave current, set FIRST: the draw reads
             * some of it as GLEnd would have, after the calls (a flat-shaded
             * triangle takes the current colour, draw.c's fixed_color). Only
             * attributes the block sets are set here, and only ones it never
             * sets are refreshed in the batch, so the two do not meet. */
            if (a[2] & MGLV3D_DL_COLOR)
                LIB.GLColor4f(x, FU(a[3]), FU(a[4]), FU(a[5]), FU(a[6]));
            if (a[2] & MGLV3D_DL_NORMAL)
                LIB.GLNormal3f(x, FU(a[7]), FU(a[8]), FU(a[9]));
            if (a[2] & MGLV3D_DL_TEX0)
            {
                if (a[2] & DL_TEX0_4F)
                    LIB.GLTexCoord4f(x, FU(a[10]), FU(a[11]), FU(a[12]), FU(a[13]));
                else
                    LIB.GLTexCoord2f(x, FU(a[10]), FU(a[11]));
            }
            if (a[2] & MGLV3D_DL_TEX1)
                LIB.GLMultiTexCoord2fARB(x, GL_TEXTURE1_ARB, FU(a[14]), FU(a[15]));
            mglv3d_DlCallBatch(x, a[0], a[1]);
            break;
    }
}

/* A list, with the lists it calls (GL_MAX_LIST_NESTING deep), without
 * recursion: a level cost about 110 bytes of the caller's stack (Exec's
 * locals), so a list that calls itself 64 times overran a 4 KB stack. The
 * nesting is kept in the context's list state instead. By offset: a list is
 * never changed while it replays (the one being made is apart, and no
 * recorded call makes or deletes one). */
static BOOL Callable(const struct ShellDL *dl, ULONG name)
{
    return name != 0 && name < dl->nlist && dl->list[name].used;
}

static void Run(GLcontext x, struct ShellDL *dl, ULONG name)
{
    const ULONG *p;
    ULONG d, at;

    if (!Callable(dl, name) || dl->running)
        return;                     /* (running: two tasks replaying on one context at once) */
    dl->running = 1;
    d = 0;
    dl->nest_name[0] = name;
    dl->nest_at[0] = 0;
    for (;;)
    {
        name = dl->nest_name[d];
        at = dl->nest_at[d];
        if (at >= dl->list[name].n)
        {
            if (d == 0)
                break;
            d--;                    /* back in the list that called it */
            continue;
        }
        p = dl->list[name].op + at;
        dl->nest_at[d] = at + (p[0] & 0xffff);
        if ((p[0] >> 16) != S_CALL)
            Exec(x, dl, p);
        else if (Callable(dl, p[2]) && d + 1 < DL_NESTING)
        {
            d++;
            dl->nest_name[d] = p[2];
            dl->nest_at[d] = 0;
        }
    }
    dl->running = 0;
}

/* --- plain blocks as backend batches (glEndList) ----------------------------------------
 * Replaying a list call by call costs one glVertex call a vertex: GLExcess's
 * scene 3, one glBegin(GL_QUADS) block of 64,516 vertices, ran at half the
 * speed it reaches with the backend's own lists. RadeonGL (rgldlist.c, 0.23)
 * gathers a list's plain geometry at glEndList into arrays its card keeps;
 * here the fast path is the backend's lists (dlist.c: a block's finished
 * vertex buffer, drawn by GLEnd's own code). So at glEndList each plain block
 * of the list runs once more into a private backend list, and the list
 * replays that batch in place of the block's calls.
 *
 * A plain block: glBegin, then only glVertex, glColor, glNormal, glTexCoord
 * and glMultiTexCoord (units 0 and 1), then glEnd. RadeonGL's rules for the
 * attributes: one the block never sets is the value current at replay (the
 * backend refreshes it: mglv3d_DlSubBatch's mask); one it sets before its
 * first vertex is the block's own; one whose first vertices take the current
 * value and later ones the block's own is neither -- that block stays calls.
 * After the batch the current values are the last ones the block set, as
 * after its calls (the S_BATCH call keeps them, and sets them before the
 * batch draws, as the calls had before GLEnd). Blocks with anything else
 * (glMaterial, glArrayElement, glCallList, ...) stay calls. */

#define BATCH_ARGS 16   /* S_BATCH: list, batch, set mask, colour 4, normal 3, unit 0 4, unit 1 2 */

/* The block whose glBegin is at offset 'at': TRUE when it is plain. *end is
 * the offset after its glEnd, *rl the attributes it never sets, fin[0..13]
 * S_BATCH's arguments 2..15 (what it leaves current), cnt[0] its vertices and
 * cnt[1] its normals plus one (the backend's slot 0). */
static BOOL Plain(const struct DList *L, ULONG at, ULONG *end, ULONG *rl, ULONG *fin, ULONG *cnt)
{
    const ULONG *p = L->op + at;
    ULONG k, n, shape, bit, had = 0, early = 0, verts = 0, norms = 0, i;
    APTR fn;

    if ((p[0] >> 16) != S_U || (APTR) p[1] != FN(GLBegin) || p[2] > GL_POLYGON)
        return FALSE;
    for (i = 0; i < 14; i++)
        fin[i] = 0;
    for (k = at + (p[0] & 0xffff); k < L->n; k += n)
    {
        p = L->op + k;
        n = p[0] & 0xffff;
        shape = p[0] >> 16;
        fn = (APTR) p[1];
        if (fn == FN(GLEnd) && shape == S_V)
            break;
        if (fn == FN(GLVertex4f) && shape == S_FFFF)
        {
            verts++;
            continue;
        }
        if (fn == FN(GLColor4f) && shape == S_FFFF)
        {
            bit = MGLV3D_DL_COLOR;
            for (i = 0; i < 4; i++)
                fin[1 + i] = p[2 + i];
        }
        else if (fn == FN(GLNormal3f) && shape == S_FFF)
        {
            bit = MGLV3D_DL_NORMAL;
            norms++;
            for (i = 0; i < 3; i++)
                fin[5 + i] = p[2 + i];
        }
        else if (fn == FN(GLTexCoord2f) && shape == S_FF)
        {
            bit = MGLV3D_DL_TEX0;
            fin[8] = p[2];
            fin[9] = p[3];
            fin[0] &= ~DL_TEX0_4F;
        }
        else if (fn == FN(GLTexCoord4f) && shape == S_FFFF)
        {
            bit = MGLV3D_DL_TEX0;
            for (i = 0; i < 4; i++)
                fin[8 + i] = p[2 + i];
            fin[0] |= DL_TEX0_4F;
        }
        else if (fn == FN(GLMultiTexCoord2fARB) && shape == S_UFF && p[2] == GL_TEXTURE0_ARB)
        {
            bit = MGLV3D_DL_TEX0;
            fin[8] = p[3];
            fin[9] = p[4];
            fin[0] &= ~DL_TEX0_4F;
        }
        else if (fn == FN(GLMultiTexCoord2fARB) && shape == S_UFF && p[2] == GL_TEXTURE1_ARB)
        {
            bit = MGLV3D_DL_TEX1;
            fin[12] = p[3];
            fin[13] = p[4];
        }
        else
            return FALSE;           /* anything else: the block stays calls */
        if (verts == 0)
            early |= bit;
        else if (!(early & bit))
            return FALSE;           /* first vertices took the current value, later ones its own */
        had |= bit;
    }
    if (k >= L->n || verts == 0)
        return FALSE;               /* no glEnd in the list, or no vertex */
    *end = k + n;
    *rl = DL_ATTRS & ~had;
    fin[0] |= had;
    cnt[0] = verts;
    cnt[1] = norms + 1;
    return TRUE;
}

/* glEndList: the list's plain blocks into a private backend list, each
 * replaced by its batch. Nothing changes when a step finds no memory (the
 * calls stay). x is running (inside its glEndList call). */
static void Compile(GLcontext x, struct DList *L)
{
    ULONG at, n, end, rl, nb, k, i, size, made = 0;
    ULONG fin[14], cnt[2];
    ULONG *blk = NULL;          /* per plain block: at, end, batch index (or ~0) */
    ULONG *op;
    GLuint sub;
    GLint ix;

    /* how many plain blocks */
    nb = 0;
    for (at = 0; at < L->n; at += n)
    {
        n = L->op[at] & 0xffff;
        if (Plain(L, at, &end, &rl, fin, cnt))
        {
            nb++;
            n = end - at;
        }
    }
    if (nb == 0)
        return;
    blk = (ULONG *) AllocVec(nb * 3 * 4, MEMF_ANY);
    if (blk == NULL)
        return;
    sub = mglv3d_DlSubOpen(x);
    if (sub == 0)
    {
        FreeVec(blk);
        return;
    }
    /* each block's calls once more, into the private list */
    k = 0;
    size = L->n;
    for (at = 0; at < L->n && k < nb; at += n)
    {
        n = L->op[at] & 0xffff;
        if (!Plain(L, at, &end, &rl, fin, cnt))
            continue;
        n = end - at;
        for (i = at; i < end; i += L->op[i] & 0xffff)
            Exec(x, NULL, L->op + i);
        ix = mglv3d_DlSubBatch(x, rl, cnt[0], cnt[1]);
        blk[3 * k] = at;
        blk[3 * k + 1] = end;
        blk[3 * k + 2] = (ix >= 0) ? (ULONG) ix : ~0UL;
        if (ix >= 0)
        {
            size = size - (end - at) + 2 + BATCH_ARGS;
            made++;
        }
        k++;
    }
    mglv3d_DlSubClose(x);
    if (size == L->n && made == 0)
    {
        GLDeleteLists(x, sub, 1);   /* no block made a batch */
        FreeVec(blk);
        return;
    }
    /* the list again, each block that made a batch as one S_BATCH call */
    op = (ULONG *) AllocVec((size ? size : 1) * 4, MEMF_ANY);
    if (op == NULL)
    {
        GLDeleteLists(x, sub, 1);
        FreeVec(blk);
        return;
    }
    n = 0;                      /* longwords written */
    at = 0;
    for (k = 0; k < nb; k++)
    {
        if (blk[3 * k + 2] == ~0UL)
            continue;           /* no batch: its calls stay (copied with the rest) */
        CopyMem(L->op + at, op + n, (blk[3 * k] - at) * 4);
        n += blk[3 * k] - at;
        Plain(L, blk[3 * k], &end, &rl, fin, cnt);
        op[n] = ((ULONG) S_BATCH << 16) | (2 + BATCH_ARGS);
        op[n + 1] = 0;
        op[n + 2] = sub;
        op[n + 3] = blk[3 * k + 2];
        for (i = 0; i < 14; i++)
            op[n + 4 + i] = fin[i];
        n += 2 + BATCH_ARGS;
        at = blk[3 * k + 1];
    }
    CopyMem(L->op + at, op + n, (L->n - at) * 4);
    n += L->n - at;
    FreeVec(L->op);
    L->op = op;
    L->n = n;
    L->cap = size ? size : 1;
    L->sub = sub;
    FreeVec(blk);
}

/* --- the six calls ---------------------------------------------------------------------- */

GLuint Shell_GLGenLists(GLcontext context, GLsizei range)
{
    struct ShellDL *dl;
    ULONG first, i;

    if (context == NULL)
        return 0;
    if (range < 0)
    {
        DL_ERROR(context, GL_INVALID_VALUE);
        return 0;
    }
    if (range == 0 || (dl = State(context, 1)) == NULL)
        return 0;
    /* range CONSECUTIVE free names, the first returned (a program may
     * address base + 1 ... itself) */
    for (first = 1; ; first += i + 1)
    {
        if (!Grow(dl, first + (ULONG) range))
        {
            DL_ERROR(context, GL_OUT_OF_MEMORY);
            return 0;
        }
        for (i = 0; i < (ULONG) range && !dl->list[first + i].used && first + i != dl->compiling; i++)
            ;                       /* (a new name being made is not handed out) */
        if (i == (ULONG) range)
            break;
    }
    for (i = 0; i < (ULONG) range; i++)
        dl->list[first + i].used = 1;
    return first;
}

void Shell_GLDeleteLists(GLcontext context, GLuint list, GLsizei range)
{
    struct ShellDL *dl;
    ULONG i, n;

    if (context == NULL)
        return;
    if (range < 0)
    {
        DL_ERROR(context, GL_INVALID_VALUE);
        return;
    }
    if ((dl = State(context, 0)) == NULL)
        return;
    /* names that are no lists are passed over, as GL says */
    for (i = 0; i < (ULONG) range; i++)
    {
        n = list + i;
        if (n >= dl->nlist)
            break;                  /* past the table no name is a list ((1, 0x7FFFFFFF) went round 2^31 times) */
        if (n == 0 || !dl->list[n].used)
            continue;               /* (the old list of a name being made goes; the new one comes at glEndList) */
        Empty(&dl->list[n], context);
        dl->list[n].used = 0;
    }
}

GLboolean Shell_GLIsList(GLcontext context, GLuint list)
{
    struct ShellDL *dl;

    if (context == NULL || (dl = State(context, 0)) == NULL)
        return GL_FALSE;
    return (list != 0 && list < dl->nlist && dl->list[list].used) ? GL_TRUE : GL_FALSE;
}

void Shell_GLNewList(GLcontext context, GLuint list, GLenum mode)
{
    struct ShellDL *dl;
    MGLDispatchTable *t;

    if (context == NULL)
        return;
    if (mode != GL_COMPILE && mode != GL_COMPILE_AND_EXECUTE)
    {
        DL_ERROR(context, GL_INVALID_ENUM);
        return;
    }
    if (list == 0)
    {
        DL_ERROR(context, GL_INVALID_VALUE);
        return;
    }
    if (list >= DL_NAMES)
    {
        DL_ERROR(context, GL_OUT_OF_MEMORY);    /* as a table that cannot grow (RadeonGL's rgldlfix.c) */
        return;
    }
    dl = State(context, 1);
    if (dl != NULL && dl->compiling != 0)
    {
        DL_ERROR(context, GL_INVALID_OPERATION);
        return;
    }
    /* the table that holds this context: the calling task's own, or -- for a
     * drawing subtask -- its program's */
    t = Sh_TableOf(context);
    if (dl == NULL || t == NULL || !Grow(dl, list + 1))
    {
        DL_ERROR(context, GL_OUT_OF_MEMORY);
        return;
    }
    Empty(&dl->pend, NULL);     /* (empty: every end of a list being made takes it) */
    dl->compiling = list;       /* list[list] keeps an old list until glEndList replaces it */
    dl->mode = mode;
    dl->full = 0;
    dl->table = t;
    Swap(t, TRUE);
}

void Shell_GLEndList(GLcontext context)
{
    struct ShellDL *dl;
    MGLDispatchTable *t;
    struct DList made;
    ULONG name, full;

    if (context == NULL)
        return;
    if ((dl = State(context, 0)) == NULL || dl->compiling == 0)
    {
        DL_ERROR(context, GL_INVALID_OPERATION);
        return;
    }
    /* The list made, taken out: from here no recorder writes it */
    t = dl->table;
    name = dl->compiling;
    full = dl->full;
    made = dl->pend;
    dl->pend.op = NULL;
    dl->pend.n = dl->pend.cap = 0;
    dl->table = NULL;               /* first: a table rewrite meanwhile must not put them back */
    dl->compiling = 0;
    if (t != NULL && !OtherCompiles(t))
        Swap(t, FALSE);
    /* Its plain blocks as backend batches, on the RUNNING context: under the
     * lock, as a wrapped call. With one context glEndList came in direct, and
     * a program making a second context switches the backend away once this
     * task's direct call is over (BeforeMake) -- a switch in the middle of
     * Compile left the private list "being made" and every later glEnd of
     * this context captured into it. Sh_Enter tells BeforeMake the direct
     * call is over, waits for the new context, and makes this one run again.
     * Sh_Enter may wait: the context's lists are looked up again after it,
     * and a context deleted meanwhile is not touched (nor is its error). */
    if (Sh_Enter(context) && (dl = State(context, 0)) != NULL && name < dl->nlist)
    {
        Compile(context, &made);
        Empty(&dl->list[name], context);    /* the old list of the name, if any */
        dl->list[name] = made;
        dl->list[name].used = 1;
        made.op = NULL;
        if (full)
            DL_ERROR(context, GL_OUT_OF_MEMORY);   /* calls were lost */
    }
    Sh_Leave();
    if (made.op != NULL)
        FreeVec(made.op);           /* the context went while glEndList waited (no batch was made) */
}

/* Under the lock in direct mode too (in the wrapped one the wrapper's lock is
 * taken again: it nests). A list can run long, and a second program's create
 * waits only half a second for a direct call to end (BeforeMake); it waits on
 * the lock for this one. */
void Shell_GLCallList(GLcontext context, GLuint list)
{
    struct ShellDL *dl;

    if (context == NULL)
        return;
    if (Sh_Enter(context) && (dl = State(context, 0)) != NULL)
        Run(context, dl, list);     /* no lists at all: an undefined name, ignored */
    Sh_Leave();
}

/* minigl_library.c rewrote a task's table (one context became two, or two
 * one): a list being made through it gets its recorders back. */
void ShDL_TableReset(MGLDispatchTable *t)
{
    if (OtherCompiles(t))
        Swap(t, TRUE);
}

/* minigl_library.c: a task's table is handed back at its last close -- a list
 * being made through it is abandoned (its calls so far are dropped, an old
 * list of the name stays) and the table gets its own entries back, so the
 * next opener of that table does not find recorders in it. Under Forbid:
 * stores, and FreeVec. */
void ShDL_TableGone(MGLDispatchTable *t)
{
    int i;
    BOOL had = FALSE;

    for (i = 0; i < SHDL_MAX; i++)
        if (dl_ctx[i] != (GLcontext)0 && dl_state[i] != NULL && dl_state[i]->compiling != 0
            && dl_state[i]->table == t) {
            dl_state[i]->table = NULL;
            dl_state[i]->compiling = 0;
            Empty(&dl_state[i]->pend, NULL);    /* the old list of the name stays */
            had = TRUE;
        }
    if (had)
        Swap(t, FALSE);
}

/* minigl_library.c forgot context x (its task's last close): a list it was
 * making is abandoned, and the table it made it through gets its own entries
 * back unless another list is being made there. Under Forbid: stores, and
 * FreeVec. */
void ShDL_Abandon(GLcontext x)
{
    struct ShellDL *dl = (x != NULL) ? State(x, 0) : NULL;
    MGLDispatchTable *t;

    if (dl == NULL || dl->compiling == 0)
        return;
    t = dl->table;
    dl->table = NULL;
    dl->compiling = 0;
    Empty(&dl->pend, NULL);         /* the old list of the name stays */
    if (t != NULL && !OtherCompiles(t))
        Swap(t, FALSE);
}

/* glGet's list names, for the four glGet entries below: TRUE when pname is
 * one (answered from this context's lists) */
static BOOL ListGet(GLcontext x, GLenum pname, LONG *out)
{
    struct ShellDL *dl;

    switch (pname)
    {
        case GL_LIST_INDEX:         dl = (x != NULL) ? State(x, 0) : NULL;
                                    *out = (dl != NULL) ? (LONG) dl->compiling : 0; return TRUE;
        case GL_LIST_MODE:          dl = (x != NULL) ? State(x, 0) : NULL;
                                    *out = (dl != NULL && dl->compiling) ? (LONG) dl->mode : 0;
                                    return TRUE;
        case GL_MAX_LIST_NESTING:   *out = DL_NESTING; return TRUE;
        case GL_LIST_BASE:          *out = 0; return TRUE;
    }
    return FALSE;
}

/* The backend's own glGet functions. NOT through LIB: these four shell
 * functions ARE the table's glGet entries, and forwarding through it called
 * them again until the stack ran out (it hung a PiStorm). */
extern void GLGetIntegerv(GLcontext context, GLenum pname, GLint *params);
extern void GLGetFloatv(GLcontext context, GLenum pname, GLfloat *params);
extern void GLGetBooleanv(GLcontext context, GLenum pname, GLboolean *params);
extern void GLGetDoublev(GLcontext context, GLenum pname, GLdouble *params);

void Shell_GLGetIntegerv(GLcontext context, GLenum pname, GLint *params)
{
    LONG v;

    if (params != NULL && ListGet(context, pname, &v)) { params[0] = (GLint) v; return; }
    GLGetIntegerv(context, pname, params);
}

void Shell_GLGetFloatv(GLcontext context, GLenum pname, GLfloat *params)
{
    LONG v;

    if (params != NULL && ListGet(context, pname, &v)) { params[0] = (GLfloat) v; return; }
    GLGetFloatv(context, pname, params);
}

void Shell_GLGetBooleanv(GLcontext context, GLenum pname, GLboolean *params)
{
    LONG v;

    if (params != NULL && ListGet(context, pname, &v)) { params[0] = v ? GL_TRUE : GL_FALSE; return; }
    GLGetBooleanv(context, pname, params);
}

void Shell_GLGetDoublev(GLcontext context, GLenum pname, GLdouble *params)
{
    LONG v;

    if (params != NULL && ListGet(context, pname, &v)) { params[0] = (GLdouble) v; return; }
    GLGetDoublev(context, pname, params);
}

/* The context goes (Shell_MGLDeleteContext, a task's last close): its lists,
 * the one being made, and the task's table back if a list was being made;
 * the quadric its lists replay through. Under Forbid from LibClose: FreeVec
 * and free() only (malloc is AllocMem, runtime_shim.c). */
void ShDL_Free(GLcontext x)
{
    struct ShellDL *dl;
    ULONG i;
    int k;

    for (k = 0; k < SHDL_MAX; k++)
        if (dl_ctx[k] == x)
            break;
    if (k == SHDL_MAX)
        return;
    dl = dl_state[k];
    dl_ctx[k] = (GLcontext)0;
    dl_state[k] = NULL;
    if (dl->compiling != 0 && dl->table != NULL && !OtherCompiles(dl->table))
        Swap(dl->table, FALSE);
    for (i = 0; i < dl->nlist; i++)
        Empty(&dl->list[i], NULL);
    Empty(&dl->pend, NULL);
    if (dl->list != NULL)
        FreeVec(dl->list);
    if (dl->rq != NULL)
        LIB.GLUDeleteQuadric(dl->rq);
    FreeVec(dl);
}

/* minigl_library.c: nobody has the library open any more (LibClose, under
 * Forbid): every context's lists go -- forgotten contexts are never deleted,
 * and their map entries would otherwise fill the map for good. */
void ShDL_FreeAll(void)
{
    int k;

    for (k = 0; k < SHDL_MAX; k++)
        if (dl_ctx[k] != (GLcontext)0)
            ShDL_Free(dl_ctx[k]);
}
