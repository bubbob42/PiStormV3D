/*
 * (C) 2025-2026 Dennis van der Boon
 *
 * Display lists, as CAPTURED VERTEX BATCHES rather than a recorded command
 * stream.
 *
 * WHAT IS CAPTURED. A glBegin/glEnd block inside glNewList..glEndList already
 * accumulates finished vertices in context->VertexBuffer -- GLVertex4f latches the
 * current colour, texture coordinates and normal INDEX into each vertex as it goes.
 * So the whole of a block's per-vertex state is already sitting in one flat array
 * by the time GLEnd is reached, and capturing means copying that array out. Replay
 * points the context's buffers at the copy and runs GLEnd's own path.
 *
 * WHY NOT A COMMAND STREAM. MESA does not record vertices as command nodes either
 * (OPCODE_VERTEX_LIST), and here the reason is measurable: glxsglut scene03's list
 * is a single glBegin(GL_QUADS) block of 127*127*4 = 64,516 vertices. A command
 * stream replays 64,516 glVertex3f calls per frame and hits the same vertex-buffer
 * ceiling on every one. This replays none of them and reuses d_DrawQuads' existing
 * 4-slot flat-colour batching untouched.
 *
 * WHY NOT BAKED GEOMETRY. Nothing is pre-transformed, and that is load-bearing, not
 * laziness. scene06's ship is sphere-mapped: v_GenTexCoords computes its texture
 * coordinates from the modelview in force during CurrentDraw, so a replay under a
 * rotated modelview must recompute them. Storing transformed vertices would freeze
 * the ship's reflection. The same applies to any texgen mode and to fog.
 *
 * THE ONE PIECE OF STATE THAT NEEDS SPECIAL HANDLING IS COLOUR, and it is subtle
 * enough to be worth stating plainly. GLVertex4f latches the CURRENT colour into
 * every vertex, so a naive capture freezes it. But GL says a vertex that set no
 * colour of its own inside the list takes the colour current at EXECUTION time --
 * and scene03 calls glColor4f every frame, outside its list. Frozen colour would
 * pin its terrain to whatever was current when the list was built.
 *
 * So capture checks whether the block's vertex colours are all identical. If they
 * are, the block said nothing about colour and the batch is marked colour-agnostic:
 * replay re-latches the colour current at that moment into the copy. If they
 * differ, the block really did set per-vertex colours and they are replayed as
 * captured. The test costs one O(n) pass at capture, once, and never at replay.
 *
 * SCOPE, stated rather than discovered later:
 *
 *   - Only glBegin/glEnd blocks are recorded. Other GL calls between glNewList and
 *     glEndList EXECUTE IMMEDIATELY and are not replayed. Real GL records most of
 *     them. This is the honest limit of a vertex-batch design and it is what
 *     both of glxsglut's lists need: each contains exactly one glBegin block
 *     and nothing else.
 *     A list whose effect depends on, say, a glBindTexture inside it will not
 *     reproduce that on replay.
 *
 *   - CAPACITY. A capture can only hold what the vertex buffer held. The buffer
 *     grows with the block up to MGL_VB_GROW_MAX (65,536, gl.h), so scene03's
 *     64,516 fits; a longer block is truncated at capture exactly as it would be
 *     when drawn directly, with GL_OUT_OF_MEMORY already flagged by GLVertex4f.
 *
 *   - One list namespace, file-static rather than per-context. GL scopes lists to a
 *     context share group; this driver runs one context at a time (MGLCreateContext
 *     hands back the single mini_CurrentContext the gl* macros dereference), so a
 *     per-context table would hold the same thing. It is kept out of GLcontext
 *     deliberately: that struct's size is part of the shared library's structSize
 *     contract, and display lists do not need to move it.
 * ========================================================================== */

#include "sysinc.h"
#include "../../backend/include/v3d_device.h"
#include "../../backend/include/v3d_texture.h"
#include "../../backend/hw/v3d_debug.h"     /* D() */

#include <mgl/gl.h>
#include <stdlib.h>
#include <string.h>

/*
 * fog.c exports no header, so each caller declares this itself --
 * vertexbuffer_min.c:59 does the same.
 *
 * WORTH KNOWING BEFORE TRUSTING THE CALL BELOW: fog_Set has no observable effect in
 * the current architecture. Its whole body is three stores
 * (backend.fog_enable/fog_start/fog_end from Fog_State/FogStart/FogEnd), and
 * draw.c:3032-3037 performs those same three stores from the same GL state on EVERY
 * draw call -- its comment says "fog_Set's three stores, inline". So the GLEnd call
 * this replay mirrors is already dead weight.
 *
 * It is mirrored anyway, deliberately: if draw.c ever stops doing that inline sync,
 * the direct path and the replay path must not diverge silently. A guarded no-op is
 * cheaper than that class of bug.
 */
extern void fog_Set(GLcontext context);
extern int v_TexGenActive(GLcontext context);     /* draw.c */

/* One recorded glBegin/glEnd block. */
typedef struct
{
    GLenum      primitive;      /* CurrentPrimitive at capture */
    DrawFn      draw;           /* CurrentDraw; NULL for an ArrayElement batch */
    MGLVertex  *verts;
    GLuint      nverts;
    MGLNormal  *norms;          /* the whole NormalBuffer prefix, indices intact */
    GLuint      nnorms;
    GLuint     *elems;          /* non-NULL only for an ArrayElement batch */
    GLboolean   colour_agnostic;/* every captured colour identical -> re-latch */
    GLboolean   realw;          /* context->VBRealW at capture */
    /* Direct replay: a block of a primitive the direct
     * path draws, every vertex with w = 1 and q = 1, can be drawn from a GPU
     * copy of its position, normal and s,t (8 floats a vertex, byte-swapped),
     * made at its first replay. A list never changes, so neither does it. */
    GLboolean   direct_ok;
    GLboolean   gpu_failed;
    v3d_mem     gpu;
    GLubyte     relatch;        /* DL_RL_*: set by the shell (mglv3d_DlSubBatch) */
    GLfloat    *keep;           /* its own unit-0 s,t while texgen draws it (dl_ReplayBatch) */
    GLubyte     rlhas;          /* DL_RL_*: refreshed at least once, with the values below */
    MGLColor    rlcolor;        /* the values the last refresh wrote */
    GLfloat     rlt0[2], rlt1[2];
    GLuint      gpu_nverts;     /* vertices in the GPU copy: nverts, or 6 a quad */
} dl_batch;

/*
 * A batch the shell's display lists made (dlist_shell.c, mglv3d_DlSub*) carries
 * DL_RL_SHELL and says exactly which attributes its block never set: those take
 * the value current at replay, as GL gives a vertex that specified none of its
 * own. The shell knows from the recorded calls; the colour test above is only a
 * guess (a block that set one colour before its first vertex looks the same as
 * one that set none), so a shell batch does not use it. The values are the
 * shell's MGLV3D_DL_* too.
 */
#define DL_RL_COLOR   0x01      /* the colour */
#define DL_RL_NORMAL  0x02      /* the normal (vertices that kept the one at glBegin) */
#define DL_RL_TEX0    0x04      /* unit 0's s, t (q as at glBegin: 1) */
#define DL_RL_TEX1    0x08      /* unit 1's s, t */
#define DL_RL_SHELL   0x80      /* made by the shell: the bits above decide */

typedef struct
{
    GLboolean   inuse;
    dl_batch   *batch;
    GLuint      count, cap;
} dl_list;

/*
 * Name 0 is reserved by GL and never handed out, so entry 0 of this table is
 * unused and a list name indexes it directly.
 */
static dl_list *s_list;
static GLuint   s_nlist;

static GLuint   s_compiling;    /* list being built, 0 when not compiling */

/* The context the batches' GPU copies were made for (one context at a time,
 * see the header comment): their blocks are parked or freed through it. */
static GLcontext s_gpu_context;

extern void MGLFlushPendingRender(GLcontext context);   /* context.c */
extern int  d_DrawBatchDirect(GLcontext context, GLenum mode, GLuint nverts, const GLubyte *gpu);   /* draw.c */

static void dl_FreeGpu(dl_batch *b, GLboolean gpu_idle)
{
    if (!b->gpu.hostptr || !s_gpu_context)
        return;
    if (gpu_idle || v3d_texture_park_mem(&s_gpu_context->device, &b->gpu) != 0)
    {
        if (!gpu_idle)
            MGLFlushPendingRender(s_gpu_context);
        v3d_mem_free(&s_gpu_context->device, &b->gpu);
    }
    b->gpu.hostptr = 0;
}
static GLenum   s_mode;         /* GL_COMPILE or GL_COMPILE_AND_EXECUTE */

/* The shell's private list being built (mglv3d_DlSubOpen .. Close): a capture
 * that finds no memory must not draw the block at glEndList. Never set across
 * a context switch: the shell opens and closes it inside one locked call. */
static GLboolean s_sub;

/* ---------------------------------------------------------------- table ---- */

static GLboolean dl_Grow(GLuint need)
{
    GLuint   n = (s_nlist == 0) ? 64 : s_nlist;
    dl_list *p;

    /* FIRST: glNewList(0xFFFFFFFF) asks for list + 1 = 0, which "fits", and
     * wrote s_list[0xFFFFFFFF]; from 2^31 the doubling below never ends, from
     * 2^27 the byte size wraps. A name of 2^20 or more is no memory. */
    if (need == 0 || need > (1UL << 20))
        return GL_FALSE;
    if (need < s_nlist)
        return GL_TRUE;

    while (n <= need)
        n *= 2;

    p = (dl_list *)realloc(s_list, (size_t)n * sizeof(dl_list));
    if (p == NULL)
        return GL_FALSE;

    memset(p + s_nlist, 0, (size_t)(n - s_nlist) * sizeof(dl_list));
    s_list  = p;
    s_nlist = n;
    return GL_TRUE;
}

static void dl_FreeBatches(dl_list *L)
{
    GLuint i;

    for (i = 0; i < L->count; i++)
    {
        dl_FreeGpu(&L->batch[i], GL_FALSE);
        free(L->batch[i].verts);
        free(L->batch[i].norms);
        free(L->batch[i].elems);
        free(L->batch[i].keep);
    }
    free(L->batch);
    L->batch = NULL;
    L->count = L->cap = 0;
}

/*
 * Context teardown. The name table only ever grows, and glDeleteLists frees a
 * list's batches without returning the table itself, so nothing here was ever
 * given back. These are file statics, so in the resident library the next
 * program would inherit this one's table. Safe on an already-deleted entry:
 * dl_FreeBatches left count 0 and batch NULL.
 */
/* MGLDeleteContext, before v3d_free: every batch's GPU copy, the GPU idle.
 * dl_FreeAll, which runs after v3d_free, then finds none.
 *
 * ONLY FOR THE CONTEXT THAT MADE THEM. Copies are made for one context,
 * s_gpu_context, and another context's replays draw through the gathers
 * (dl_GpuCopy). With several contexts the deleted one may not be it: its own
 * batches then have no copies, and resetting s_gpu_context would leave the
 * owner's copies unfreeable (dl_FreeGpu returns without an owner). */
void dl_FreeGpuAll(GLcontext context)
{
    GLuint i, k;

    if (s_gpu_context != context)
        return;
    for (i = 0; i < s_nlist; i++)
        for (k = 0; k < s_list[i].count; k++)
            dl_FreeGpu(&s_list[i].batch[k], GL_TRUE);
    s_gpu_context = NULL;
}

void dl_FreeAll(void)
{
    GLuint i;

    for (i = 0; i < s_nlist; i++)
        dl_FreeBatches(&s_list[i]);

    free(s_list);
    s_list      = NULL;
    s_nlist     = 0;
    s_compiling = 0;
    s_mode      = 0;
    s_sub       = GL_FALSE;
}

/* ---------------------------------------------------------------- names ---- */

/* SEVERAL CONTEXTS (draw.c, mglv3d_ContextSwitch): the lists, their names and
 * the list being compiled belong to the context that made them, so all of
 * this file's state travels with it. One namespace for every program let two
 * programs that name their lists themselves (glNewList(1, ...) without
 * glGenLists) overwrite each other's, and another context's glEnd was
 * captured into a list being compiled. With no context to switch to (before
 * a create) the state is empty; MGLDeleteContext frees the running context's
 * lists (dl_FreeAll). */
void dl_SwapContext(GLcontext from, GLcontext to)
{
    if (from)
    {
        from->DlList      = (void *)s_list;
        from->DlNList     = s_nlist;
        from->DlCompiling = s_compiling;
        from->DlMode      = s_mode;
    }
    if (to)
    {
        s_list      = (dl_list *)to->DlList;
        s_nlist     = to->DlNList;
        s_compiling = to->DlCompiling;
        s_mode      = to->DlMode;
    }
    else
    {
        s_list      = NULL;
        s_nlist     = 0;
        s_compiling = 0;
        s_mode      = 0;
    }
}

/* For glGet (others.c): the list being compiled (0 when none) and its mode
 * (0 when none, as GL answers GL_LIST_MODE outside glNewList/glEndList). */
GLuint dl_CompilingList(void)
{
    return s_compiling;
}

GLenum dl_CompilingMode(void)
{
    return (s_compiling != 0) ? s_mode : (GLenum)0;
}

/*
 * GL requires `range` CONSECUTIVE unused names and returns the first, or 0 if it
 * cannot. Consecutive matters: a caller may legitimately do
 * `base = glGenLists(4)` and then address base+1 .. base+3 itself.
 */
GLuint GLGenLists(GLcontext context, GLsizei range)
{
    GLuint first, i;

    if (range < 0)
    {
        GLFlagError(context, 1, GL_INVALID_VALUE);
        return 0;
    }
    if (range == 0)
        return 0;

    for (first = 1; ; first++)
    {
        /* No room for the range -- past dl_Grow's 2^20 names, or the table
         * cannot grow: 0, as GL says, and GL_OUT_OF_MEMORY, as glNewList gives
         * for a name it cannot hold. */
        if (!dl_Grow(first + (GLuint)range))
        {
            GLFlagError(context, 1, GL_OUT_OF_MEMORY);
            return 0;
        }

        for (i = 0; i < (GLuint)range; i++)
            if (s_list[first + i].inuse)
                break;

        if (i == (GLuint)range)
            break;

        first += i;             /* skip the whole occupied stretch, not one name */
    }

    for (i = 0; i < (GLuint)range; i++)
    {
        s_list[first + i].inuse = GL_TRUE;
        s_list[first + i].batch = NULL;
        s_list[first + i].count = s_list[first + i].cap = 0;
    }
    return first;
}

void GLDeleteLists(GLcontext context, GLuint list, GLsizei range)
{
    GLuint i;

    (void)context;

    if (range < 0)
    {
        GLFlagError(context, 1, GL_INVALID_VALUE);
        return;
    }

    /* GL says names that are not lists are silently ignored, and 0 always is. */
    for (i = 0; i < (GLuint)range; i++)
    {
        GLuint n = list + i;

        /* Past the table no name is a list: stop there (glDeleteLists(1,
         * 0x7FFFFFFF) went round 2^31 times; a range that wraps to 0 would
         * have deleted names below `list`). */
        if (n >= s_nlist)
            break;
        if (n == 0 || !s_list[n].inuse)
            continue;

        /* Deleting the list being compiled would leave s_compiling dangling. */
        if (n == s_compiling)
            s_compiling = 0;

        dl_FreeBatches(&s_list[n]);
        s_list[n].inuse = GL_FALSE;
    }
}

GLboolean GLIsList(GLcontext context, GLuint list)
{
    (void)context;
    return (list != 0 && list < s_nlist && s_list[list].inuse) ? GL_TRUE : GL_FALSE;
}

/* -------------------------------------------------------------- compile ---- */

void GLNewList(GLcontext context, GLuint list, GLenum mode)
{
    if (mode != GL_COMPILE && mode != GL_COMPILE_AND_EXECUTE)
    {
        GLFlagError(context, 1, GL_INVALID_ENUM);
        return;
    }
    if (list == 0)
    {
        GLFlagError(context, 1, GL_INVALID_VALUE);
        return;
    }
    if (s_compiling != 0)
    {
        /* GL: glNewList inside glNewList is GL_INVALID_OPERATION. */
        GLFlagError(context, 1, GL_INVALID_OPERATION);
        return;
    }
    if (!dl_Grow(list + 1))
    {
        GLFlagError(context, 1, GL_OUT_OF_MEMORY);
        return;
    }

    /* glNewList on a name glGenLists never handed out is legal -- it defines it. */
    if (s_list[list].inuse)
        dl_FreeBatches(&s_list[list]);       /* redefining replaces */
    s_list[list].inuse = GL_TRUE;

    s_compiling = list;
    s_mode      = mode;
}

void GLEndList(GLcontext context)
{
    if (s_compiling == 0)
    {
        GLFlagError(context, 1, GL_INVALID_OPERATION);
        return;
    }
    s_compiling = 0;
}

/*
 * Called from GLEnd, with the block's vertices still in context->VertexBuffer.
 *
 * Returns GL_TRUE when GLEnd should NOT draw -- i.e. the block was captured under
 * GL_COMPILE. Under GL_COMPILE_AND_EXECUTE it captures and returns GL_FALSE so the
 * block also draws now, which is what that mode means.
 */
GLboolean dl_CaptureBatch(GLcontext context)
{
    dl_list  *L;
    dl_batch *b;
    GLuint    nv = context->VertexBufferPointer;
    GLuint    nn;

    if (s_compiling == 0)
        return GL_FALSE;

    L = &s_list[s_compiling];

    if (L->count == L->cap)
    {
        GLuint    cap = (L->cap == 0) ? 4 : L->cap * 2;
        dl_batch *p   = (dl_batch *)realloc(L->batch, (size_t)cap * sizeof(dl_batch));
        if (p == NULL)
        {
            GLFlagError(context, 1, GL_OUT_OF_MEMORY);
            return s_sub;                    /* draw it at least once (not the shell's) */
        }
        L->batch = p;
        L->cap   = cap;
    }

    b = &L->batch[L->count];
    memset(b, 0, sizeof(*b));
    b->primitive = context->CurrentPrimitive;

    /*
     * The NORMAL prefix is copied whole, not per referenced index, because
     * MGLVertex.normal is an INDEX into it. Copying [0, NormalBufferPointer]
     * keeps every index valid without renumbering anything. NormalBufferPointer
     * is the NEXT free slot, so the live prefix is that plus one: slot 0 is the
     * default normal and a vertex can legitimately reference it.
     */
    nn = context->NormalBufferPointer + 1;

    b->verts = (MGLVertex *)malloc((size_t)nv * sizeof(MGLVertex));
    b->norms = (MGLNormal *)malloc((size_t)nn * sizeof(MGLNormal));
    if (b->verts == NULL || b->norms == NULL)
    {
        free(b->verts);
        free(b->norms);
        GLFlagError(context, 1, GL_OUT_OF_MEMORY);
        return s_sub;
    }
    memcpy(b->verts, context->VertexBuffer, (size_t)nv * sizeof(MGLVertex));
    memcpy(b->norms, context->NormalBuffer, (size_t)nn * sizeof(MGLNormal));
    b->nverts = nv;
    b->nnorms = nn;
    /* The replay bypasses GLBegin, so the block's own real-w answer has to
     * travel with it -- otherwise a draw reads whatever the last immediate-mode
     * block left in context->VBRealW. */
    b->realw = context->VBRealW;

    if (context->UsedArrayElement)
    {
        /* An ArrayElement block dispatches through GLDrawElements rather than
         * CurrentDraw, so its index array has to travel with it. */
        b->elems = (GLuint *)malloc((size_t)nv * sizeof(GLuint));
        if (b->elems == NULL)
        {
            free(b->verts);
            free(b->norms);
            GLFlagError(context, 1, GL_OUT_OF_MEMORY);
            return s_sub;
        }
        memcpy(b->elems, context->ElementIndex, (size_t)nv * sizeof(GLuint));
        b->draw = NULL;
    }
    else
    {
        b->draw = context->CurrentDraw;
    }

    /* Colour uniformity, one pass. See the header comment. */
    {
        GLuint    i;
        MGLColor  c0 = b->verts[0].color;

        b->colour_agnostic = GL_TRUE;
        for (i = 1; i < nv; i++)
        {
            if (b->verts[i].color.r != c0.r || b->verts[i].color.g != c0.g ||
                b->verts[i].color.b != c0.b || b->verts[i].color.a != c0.a)
            {
                b->colour_agnostic = GL_FALSE;
                break;
            }
        }
    }

    /* Direct replay: a primitive the direct path draws and no real w or q,
     * which the direct path does not carry. Quads keep their own per-quad flat
     * colours (d_DrawQuads splits a GL_FLAT block by each quad's provoking
     * vertex), which the direct path's one fixed colour cannot -- unless the
     * batch is colour-agnostic: then every vertex takes the colour current at
     * replay, so every quad's flat colour IS the fixed colour. Such a quad
     * batch goes direct as triangles (dl_GpuCopy). GLExcess scene 3 is one:
     * 64,516 vertices of GL_QUADS, drawn under GL_FLAT, coloured outside. */
    {
        GLuint i;
        GLenum p = b->primitive;
        GLboolean quads = (p == GL_QUADS || p == GL_QUAD_STRIP) ? GL_TRUE : GL_FALSE;

        b->direct_ok = (b->draw != NULL && b->elems == NULL && nv > 0 && !b->realw &&
                        (p == GL_TRIANGLES || p == GL_TRIANGLE_STRIP || p == GL_TRIANGLE_FAN ||
                         p == GL_POLYGON || p == GL_POINTS || p == GL_LINES ||
                         p == GL_LINE_STRIP || p == GL_LINE_LOOP ||
                         (quads && b->colour_agnostic && nv >= 4))) ? GL_TRUE : GL_FALSE;
        for (i = 0; b->direct_ok && i < nv; i++)
            if (b->verts[i].v.w != 1.0f || b->verts[i].q != 1.0f)
                b->direct_ok = GL_FALSE;
    }

    L->count++;
    return (s_mode == GL_COMPILE) ? GL_TRUE : GL_FALSE;
}

/* --------------------------------------------------------------- replay ---- */

static ULONG dl_Swap(GLfloat f)
{
    ULONG u;
    memcpy(&u, &f, 4);
    return ((u >> 24) & 0xFF) | ((u >> 8) & 0xFF00) | ((u << 8) & 0xFF0000) | (u << 24);
}

/*
 * A quad batch's copy is written as triangles: GL_QUADS and GL_QUAD_STRIP have
 * no direct V3D primitive. d_DrawQuads draws each quad as a 4-vertex fan in
 * perimeter order, i.e. triangles (v0,v1,v2) and (v0,v2,v3); GL_QUAD_STRIP quad
 * k's perimeter is (2k, 2k+1, 2k+3, 2k+2), as d_DrawQuadStrip swaps it under
 * GL_FLAT. The copy takes the same two triangles, same winding, same diagonal,
 * so it draws what the gather path draws. (Under GL_SMOOTH d_DrawQuadStrip
 * draws one triangle strip, split along the other diagonal: dl_ReplayBatch sends
 * that case through the gathers.) A trailing incomplete quad draws nothing, as
 * there.
 * Returns the copy's vertex count; order[] (NULL: just count) gets the batch
 * vertex for each copy vertex.
 */
static ULONG dl_QuadOrder(const dl_batch *b, GLuint *order)
{
    ULONG nq, q, n = 0;
    GLuint p[4];

    nq = (b->primitive == GL_QUADS) ? b->nverts / 4 : (b->nverts >= 4 ? (b->nverts - 2) / 2 : 0);
    if (order == NULL)
        return nq * 6;
    for (q = 0; q < nq; q++)
    {
        if (b->primitive == GL_QUADS)
        {
            p[0] = q * 4; p[1] = q * 4 + 1; p[2] = q * 4 + 2; p[3] = q * 4 + 3;
        }
        else
        {
            p[0] = q * 2; p[1] = q * 2 + 1; p[2] = q * 2 + 3; p[3] = q * 2 + 2;
        }
        order[n++] = p[0]; order[n++] = p[1]; order[n++] = p[2];
        order[n++] = p[0]; order[n++] = p[2]; order[n++] = p[3];
    }
    return n;
}

/*
 * The batch's GPU copy: x,y,z, the normal, s,t per vertex, as the GPU reads
 * floats. The normal is the one d_PackNormal3 (draw.c) packs for the same
 * vertex in the replay's own state: its index when the batch carries normals
 * (NormalBufferPointer, set to nnorms - 1 at replay, above 0), else entry 0,
 * and (0,0,1) for an all-zero entry 0.
 */
static const GLubyte *dl_GpuCopy(GLcontext context, dl_batch *b)
{
    GLboolean quads = (b->primitive == GL_QUADS || b->primitive == GL_QUAD_STRIP) ? GL_TRUE : GL_FALSE;
    ULONG count = quads ? dl_QuadOrder(b, NULL) : b->nverts;
    ULONG len = count * 32, i, *w;
    GLboolean indexed = (b->nnorms > 1) ? GL_TRUE : GL_FALSE;
    GLuint *order = NULL;

    if (b->gpu.hostptr)
        return (const GLubyte *)b->gpu.hostptr;
    if (b->gpu_failed)
        return NULL;
    if (s_gpu_context && s_gpu_context != context)
        return NULL;   /* made for another context: draw through the gathers */
    if (count == 0)
    {
        b->gpu_failed = GL_TRUE;
        return NULL;
    }
    if (quads)
    {
        order = (GLuint *)malloc((size_t)count * sizeof(GLuint));
        if (order == NULL)
        {
            b->gpu_failed = GL_TRUE;
            return NULL;
        }
        dl_QuadOrder(b, order);
    }
    if (v3d_mem_pool_alloc(&context->device, &b->gpu, len) != 0)
    {
        free(order);
        b->gpu.hostptr = 0;
        b->gpu_failed = GL_TRUE;
        return NULL;
    }
    s_gpu_context = context;
    b->gpu_nverts = (GLuint)count;
    w = (ULONG *)b->gpu.hostptr;
    for (i = 0; i < count; i++, w += 8)
    {
        const MGLVertex *v = &b->verts[order ? order[i] : i];
        GLuint ni = indexed ? v->normal : 0;
        const MGLNormal *n;

        if (ni >= b->nnorms)
            ni = 0;
        n = &b->norms[ni];
        w[0] = dl_Swap(v->v.x);
        w[1] = dl_Swap(v->v.y);
        w[2] = dl_Swap(v->v.z);
        if (ni == 0 && n->x == 0.0f && n->y == 0.0f && n->z == 0.0f)
        {
            w[3] = dl_Swap(0.0f);
            w[4] = dl_Swap(0.0f);
            w[5] = dl_Swap(1.0f);
        }
        else
        {
            w[3] = dl_Swap(n->x);
            w[4] = dl_Swap(n->y);
            w[5] = dl_Swap(n->z);
        }
        w[6] = dl_Swap(v->v.u0);
        w[7] = dl_Swap(v->v.v0);
    }
    free(order);
    CachePreDMA(b->gpu.hostptr, &len, 0);
    return (const GLubyte *)b->gpu.hostptr;
}

/*
 * Replay one batch. The context's buffers are pointed at the captured arrays for
 * the duration and restored afterwards -- zero copy, and the reason the design is
 * cheap. Everything the draw reads beyond the vertices (modelview, texture
 * binding, texgen mode, fog, texenv) is whatever is current NOW, which is what
 * makes a list drawn under a rotating modelview animate.
 */
static void dl_ReplayBatch(GLcontext context, dl_batch *b)
{
    MGLVertex *save_vb  = context->VertexBuffer;
    MGLNormal *save_nb  = context->NormalBuffer;
    GLuint     save_vbp = context->VertexBufferPointer;
    GLuint     save_nbp = context->NormalBufferPointer;
    GLuint     save_vbs = context->VertexBufferSize;
    GLenum     save_pr  = context->CurrentPrimitive;
    DrawFn     save_dr  = context->CurrentDraw;
    GLboolean  save_uae = context->UsedArrayElement;
    GLboolean  save_rw  = context->VBRealW;
    GLfloat   *keep;
    GLboolean  texgen;
    GLboolean  save_ucc = context->UpdateCurrentColor;

    if (b->nverts == 0)
        return;

    /* Straight from the batch's GPU copy when the state allows (draw.c,
     * d_DrawBatchDirect); the gathers below otherwise. The colour a direct
     * draw uses is the current one too: flat shapes take the fixed colour,
     * lit ones none. So a GL_FLAT batch with colours of its own goes through
     * the gathers, where each primitive takes its provoking vertex's colour
     * (draw.c, d_FlatDraw); a lit GL_FLAT one is declined in draw.c.
     *
     * A quad strip's copy holds per-quad fans, d_DrawQuadStrip's GL_FLAT
     * drawing; under GL_SMOOTH it draws one triangle strip instead, whose
     * quads split along the other diagonal. Such a replay takes the gathers. */
    /* Not a shell batch whose normals or texcoords are relatched below: the GPU
     * copy holds the ones it was made with, and the refresh writes only
     * b->verts. */
    if (b->direct_ok && !(b->relatch & (DL_RL_NORMAL | DL_RL_TEX0 | DL_RL_TEX1)) &&
        (b->colour_agnostic || context->ShadeModel != GL_FLAT) &&
        !(b->primitive == GL_QUAD_STRIP && context->ShadeModel == GL_SMOOTH))
    {
        const GLubyte *g = dl_GpuCopy(context, b);

        GLboolean quads = (b->primitive == GL_QUADS || b->primitive == GL_QUAD_STRIP) ? GL_TRUE : GL_FALSE;

        if (g && d_DrawBatchDirect(context, quads ? GL_TRIANGLES : b->primitive,
                                   quads ? b->gpu_nverts : b->nverts, g))
            return;
    }

    /*
     * A colour-agnostic batch takes the colour current at replay. GL gives a
     * vertex that specified no colour of its own the colour in force at execution,
     * and scene03 depends on it: glColor4f changes every frame, outside the list.
     */
    if (!(b->relatch & DL_RL_SHELL))
    {
        if (b->colour_agnostic)
        {
            GLuint i;
            for (i = 0; i < b->nverts; i++)
            {
                b->verts[i].color.r = context->CurrentColor.r;
                b->verts[i].color.g = context->CurrentColor.g;
                b->verts[i].color.b = context->CurrentColor.b;
                b->verts[i].color.a = context->CurrentColor.a;
            }
        }
    }
    else
    {
        /*
         * A shell batch: exactly the attributes its block never set take the
         * current value, as they would have when the block's calls ran now.
         * The normal is by index: vertices before the block's first glNormal
         * point at slot 0, which GLBegin filled with the normal current then,
         * so slot 0 alone is refreshed. A texture coordinate the block never
         * set has q 1, as GLBegin leaves it for such a vertex.
         */
        GLuint i;
        GLubyte rl = b->relatch;

        if ((rl & DL_RL_NORMAL) && b->nnorms > 0)
            b->norms[0] = save_nb[save_nbp];
        /* An attribute whose current value is the one this batch was last
         * refreshed with needs no pass over its vertices (a list called every
         * frame with the same texture coordinate, scene 3's 64,516 vertices). */
        if ((b->rlhas & DL_RL_COLOR) && b->rlcolor.r == context->CurrentColor.r
            && b->rlcolor.g == context->CurrentColor.g && b->rlcolor.b == context->CurrentColor.b
            && b->rlcolor.a == context->CurrentColor.a)
            rl &= (GLubyte)~DL_RL_COLOR;
        if ((b->rlhas & DL_RL_TEX0) && b->rlt0[0] == context->CurTexU0 && b->rlt0[1] == context->CurTexV0)
            rl &= (GLubyte)~DL_RL_TEX0;
        if ((b->rlhas & DL_RL_TEX1) && b->rlt1[0] == context->CurTexU1 && b->rlt1[1] == context->CurTexV1)
            rl &= (GLubyte)~DL_RL_TEX1;
        if (rl & DL_RL_COLOR)
            b->rlcolor = context->CurrentColor;
        if (rl & DL_RL_TEX0)
        {
            b->rlt0[0] = context->CurTexU0;
            b->rlt0[1] = context->CurTexV0;
        }
        if (rl & DL_RL_TEX1)
        {
            b->rlt1[0] = context->CurTexU1;
            b->rlt1[1] = context->CurTexV1;
        }
        b->rlhas |= (GLubyte)(rl & (DL_RL_COLOR | DL_RL_TEX0 | DL_RL_TEX1));
        if (rl & (DL_RL_COLOR | DL_RL_TEX0 | DL_RL_TEX1))
        {
            for (i = 0; i < b->nverts; i++)
            {
                MGLVertex *v = &b->verts[i];

                if (rl & DL_RL_COLOR)
                    v->color = context->CurrentColor;
                if (rl & DL_RL_TEX0)
                {
                    v->v.u0 = context->CurTexU0;
                    v->v.v0 = context->CurTexV0;
                    v->q    = 1.0f;
                }
                if (rl & DL_RL_TEX1)
                {
                    v->v.u1 = context->CurTexU1;
                    v->v.v1 = context->CurTexV1;
                }
            }
        }
    }

    /*
     * Texgen writes the coordinates it generates into the vertex buffer (draw.c
     * v_RunTexGen), which during a replay is the batch: a block's OWN unit-0
     * coordinates would be gone for every later replay without texgen. They are
     * kept aside while such a draw runs (the copy made once, at the first one).
     * A shell batch that takes the current coordinates refreshes them anyway.
     */
    keep = NULL;
    texgen = (GLboolean)(v_TexGenActive(context) != 0);
    if (texgen
        && !((b->relatch & DL_RL_SHELL) && (b->relatch & DL_RL_TEX0)))
    {
        if (b->keep == NULL)
            b->keep = (GLfloat *)malloc((size_t)b->nverts * 2 * sizeof(GLfloat));
        keep = b->keep;
        if (keep == NULL)
        {
            /* Without the copy the draw would spoil the batch for good. */
            GLFlagError(context, 1, GL_OUT_OF_MEMORY);
            return;
        }
        {
            GLuint i;
            for (i = 0; i < b->nverts; i++)
            {
                keep[2 * i]     = b->verts[i].v.u0;
                keep[2 * i + 1] = b->verts[i].v.v0;
            }
        }
    }

    /*
     * An ArrayElement batch keeps the context's OWN buffers: GLDrawElements
     * gathers every vertex afresh from the arrays (by the batch's indices) into
     * the vertex and normal buffers, as a direct glDrawElements does, and those
     * are sized for a whole chunk. The batch's arrays are not: its norms are the
     * block's immediate normals only (usually just slot 0), and with
     * GL_NORMAL_ARRAY on the gather writes one normal per vertex -- through the
     * batch's norms that ran past the allocation. Nothing the gather reads is in
     * the batch's own arrays.
     */
    if (b->elems == NULL)
    {
        context->VertexBuffer        = b->verts;
        context->NormalBuffer        = b->norms;
        context->VertexBufferPointer = b->nverts;
        context->NormalBufferPointer = (b->nnorms > 0) ? (b->nnorms - 1) : 0;
        context->VertexBufferSize    = b->nverts;
    }
    context->CurrentPrimitive    = b->primitive;
    context->VBRealW             = b->realw;
    /* What GLBegin clears and glColor sets: whether the batch's vertices can
     * differ from the current colour, which GL_FLAT and the multitexture
     * colour look at (draw.c, d_FlatWanted, mt_colour). A colour-agnostic batch was given it just above. */
    context->UpdateCurrentColor  = b->colour_agnostic ? GL_FALSE : GL_TRUE;

    /*
     * GLEnd's remaining responsibilities, in its order. The empty-block early-out is
     * handled above; the rest is reproduced here rather than by calling GLEnd,
     * because GLEnd would re-enter dl_CaptureBatch on a nested glCallList inside a
     * list being compiled.
     *
     * The fog step is one of them and is a no-op today -- see the note on fog_Set
     * above. Mirrored for fidelity, not effect.
     */
    if (context->FogDirty && context->Fog_State)
    {
        fog_Set(context);
        context->FogDirty = GL_FALSE;
    }

#ifdef AUTOMATIC_LOCKING_ENABLE
    if (context->LockMode == MGL_LOCK_AUTOMATIC)
        MGLLockDisplay(context);
#endif

    if (b->elems != NULL)
    {
        context->UsedArrayElement = GL_TRUE;
        GLDrawElements(context, b->primitive, (GLsizei)b->nverts,
                       GL_UNSIGNED_INT, b->elems);
    }
    else if (b->draw != NULL)
    {
        context->CurrentDraw = b->draw;
        MGL_CPULIT_DRAW(context, b->draw(context));
    }
    else
    {
        D(("GLCallList: batch has no draw function, dropping %ld vertices\n",
           (LONG)b->nverts));
    }

#ifdef AUTOMATIC_LOCKING_ENABLE
    if (context->LockMode == MGL_LOCK_AUTOMATIC)
        MGLUnlockDisplay(context);
#endif

    if (keep != NULL)
    {
        GLuint i;
        for (i = 0; i < b->nverts; i++)
        {
            b->verts[i].v.u0 = keep[2 * i];
            b->verts[i].v.v0 = keep[2 * i + 1];
        }
    }
    /* texgen wrote over coordinates refreshed from the current one: the next
     * replay refreshes them again, whatever the current value */
    if (texgen)
        b->rlhas &= (GLubyte)~DL_RL_TEX0;

    context->VertexBuffer        = save_vb;
    context->NormalBuffer        = save_nb;
    context->VertexBufferPointer = save_vbp;
    context->NormalBufferPointer = save_nbp;
    context->VertexBufferSize    = save_vbs;
    context->CurrentPrimitive    = save_pr;
    context->CurrentDraw         = save_dr;
    context->UsedArrayElement    = save_uae;
    context->VBRealW             = save_rw;
    context->UpdateCurrentColor  = save_ucc;
}

void GLCallList(GLcontext context, GLuint list)
{
    dl_list *L;
    GLuint   i;

    /* GL: an undefined name is silently ignored, not an error. */
    if (list == 0 || list >= s_nlist || !s_list[list].inuse)
        return;

    L = &s_list[list];
    for (i = 0; i < L->count; i++)
        dl_ReplayBatch(context, &L->batch[i]);
}

/* -------------------------------------------------- the shell's batches ---- */
/*
 * The shell's display lists (dlist_shell.c) record CALLS, and a big glBegin/
 * glEnd block replayed call by call costs one glVertex call a vertex: GLExcess
 * scene 3 (one block of 64,516 vertices) ran at half the speed of this file's
 * lists. At glEndList the shell therefore runs each plain block of the list
 * once more into a private list here -- the capture above, so a batch draws
 * exactly as GLEnd draws the block -- and replays the batch instead of the
 * calls. The attribute values current before are put back afterwards, and
 * the error state: glEndList changes no state, and a block that could not be
 * made a batch keeps its calls, so nothing was lost to report.
 *
 *   name = mglv3d_DlSubOpen(c)       a private list (GL_COMPILE); 0: none
 *   (one block's calls)              GLBegin .. GLEnd, the core's own
 *   i = mglv3d_DlSubBatch(c, rl, nv, nn)  after each block: its batch, marked
 *                                    with the attributes it never set; -1: none
 *                                    (nv vertices and nn normals were sent:
 *                                    a batch with fewer lost some to memory)
 *   mglv3d_DlSubClose(c)             the list ends, the attributes come back
 *   mglv3d_DlCallBatch(c, name, i)   replays batch i
 *   GLDeleteLists(c, name, 1)        frees them
 *
 * One at a time, inside the shell's (locked) call on the running context.
 */
static struct
{
    MGLColor  color;
    GLboolean updcolor;
    v3d_u32   fixed;
    MGLNormal n0, ncur;
    GLuint    nbp, vbp;
    GLfloat   u0, v0, q0, u1, v1, s, t, q;
    GLboolean qvalid, realw, uae;
    GLenum    prim, error;
    DrawFn    draw;
} s_saved;

static GLuint s_subcount;       /* batches in the private list after the last block */

GLuint mglv3d_DlSubOpen(GLcontext context)
{
    GLuint name;

    /* Not while a list of this file is being made (the shell's lists keep
     * programs away from it, so never in practice), nor inside a block: the
     * capture reuses the vertex buffer an open block is filling. */
    if (s_compiling != 0 || s_sub || context->CurrentPrimitive != GL_BASE)
        return 0;
    name = GLGenLists(context, 1);
    if (name == 0)
        return 0;

    s_saved.color    = context->CurrentColor;
    s_saved.updcolor = context->UpdateCurrentColor;
    s_saved.fixed    = context->backend.fixed_color;
    s_saved.nbp      = context->NormalBufferPointer;
    s_saved.n0       = context->NormalBuffer[0];
    s_saved.ncur     = context->NormalBuffer[context->NormalBufferPointer];
    s_saved.vbp      = context->VertexBufferPointer;
    s_saved.u0       = context->CurTexU0;
    s_saved.v0       = context->CurTexV0;
    s_saved.q0       = context->CurTexQ0;
    s_saved.u1       = context->CurTexU1;
    s_saved.v1       = context->CurTexV1;
    s_saved.s        = context->CurrentTexS;
    s_saved.t        = context->CurrentTexT;
    s_saved.q        = context->CurrentTexQ;
    s_saved.qvalid   = context->CurrentTexQValid;
    s_saved.realw    = context->VBRealW;
    s_saved.uae      = context->UsedArrayElement;
    s_saved.prim     = context->CurrentPrimitive;
    s_saved.draw     = context->CurrentDraw;
    s_saved.error    = context->CurrentError;

    s_compiling = name;
    s_mode      = GL_COMPILE;
    s_sub       = GL_TRUE;
    s_subcount  = 0;
    return name;
}

GLint mglv3d_DlSubBatch(GLcontext context, GLuint relatch, GLuint nverts, GLuint nnorms)
{
    dl_list  *L;
    dl_batch *b;

    (void)context;
    if (!s_sub || s_compiling == 0)
        return -1;
    L = &s_list[s_compiling];
    /* No new batch: an empty block (GLEnd draws nothing), or no memory for
     * the copy -- the shell then keeps the block's calls. */
    if (L->count == s_subcount)
        return -1;
    b = &L->batch[L->count - 1];
    /* Vertices or normals the buffer could not grow for are dropped (with
     * GL_OUT_OF_MEMORY): such a batch would draw the block short on every
     * call, so it goes and the calls stay. */
    if (b->nverts != nverts || b->nnorms != nnorms)
    {
        free(b->verts);
        free(b->norms);
        free(b->elems);
        free(b->keep);
        L->count--;
        return -1;
    }
    b->relatch = (GLubyte)((relatch & 0x0F) | DL_RL_SHELL);
    s_subcount = L->count;
    return (GLint)(L->count - 1);
}

void mglv3d_DlSubClose(GLcontext context)
{
    if (!s_sub)
        return;
    s_compiling = 0;
    s_mode      = 0;
    s_sub       = GL_FALSE;

    context->CurrentColor        = s_saved.color;
    context->UpdateCurrentColor  = s_saved.updcolor;
    context->backend.fixed_color = s_saved.fixed;
    context->NormalBufferPointer = s_saved.nbp;
    context->NormalBuffer[0]     = s_saved.n0;
    context->NormalBuffer[s_saved.nbp] = s_saved.ncur;
    context->VertexBufferPointer = s_saved.vbp;
    context->CurTexU0            = s_saved.u0;
    context->CurTexV0            = s_saved.v0;
    context->CurTexQ0            = s_saved.q0;
    context->CurTexU1            = s_saved.u1;
    context->CurTexV1            = s_saved.v1;
    context->CurrentTexS         = s_saved.s;
    context->CurrentTexT         = s_saved.t;
    context->CurrentTexQ         = s_saved.q;
    context->CurrentTexQValid    = s_saved.qvalid;
    context->VBRealW             = s_saved.realw;
    context->UsedArrayElement    = s_saved.uae;
    context->CurrentPrimitive    = s_saved.prim;
    context->CurrentDraw         = s_saved.draw;
    context->CurrentError        = s_saved.error;
}

void mglv3d_DlCallBatch(GLcontext context, GLuint list, GLuint index)
{
    if (list == 0 || list >= s_nlist || !s_list[list].inuse || index >= s_list[list].count)
        return;
    dl_ReplayBatch(context, &s_list[list].batch[index]);
}
