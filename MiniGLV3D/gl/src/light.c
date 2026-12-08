/*
 * (C) 2025-2026 Dennis van der Boon
 *
 * This file is part of the MiniGLV3D library project
 * See the file Licence.txt for more details
 */

/*
 * GL 1.1 fixed-function lighting: the state half.
 *
 * New in MiniGLV3D -- base MiniGL has no lighting at all, so there is no
 * original to fork here. The split between this file and the shader is the
 * design's main decision and worth stating once:
 *
 *   - THIS FILE owns the state and the FOLD. Everything that depends only on
 *     what glLight, glMaterial and glLightModel were called with is computed
 *     once, when it is set, and stored. That is the light x material products,
 *     which GL multiplies per vertex but which cannot change between vertices.
 *
 *   - THE PER-DRAW PATH (draw.c) owns only what depends on the matrix: the
 *     modelview and its inverse-transpose for the normals, written with the
 *     folded values into the lit shader's uniform tail. (The light position is
 *     carried into eye space here, once, at glLightfv(GL_POSITION) time.)
 *
 *   - THE QPU VERTEX SHADER owns the per-vertex arithmetic: the dot product, the
 *     clamp at zero, and the accumulation.
 *
 * So a lit frame that changes no lighting state does no folding at all, and a
 * lit frame that changes no matrix rewrites no uniform block either.
 *
 * TWO PLACES THIS FILE IS DELIBERATELY MORE COMPLETE THAN THE SHADER, because
 * the alternative is worse:
 *
 *   - Spot and attenuation parameters are stored and answered by glGetLightfv
 *     even though nothing consumes them yet. A parameter dropped on the way in
 *     cannot be answered later.
 *
 *   - All eight lights exist. The demo that drove this work uses exactly one,
 *     but the state is the cheap half and a second light later is then a shader
 *     variant and nothing else.
 *
 * GL_LIGHT_MODEL_TWO_SIDE: there is no front/back varying select at this
 * vertex stage, so a back-facing vertex cannot be given a different material
 * IN ONE DRAW. draw.c therefore emits a lit two-sided draw in two culled
 * passes -- front faces with the front material, back faces with the back
 * material and the normal matrix negated -- and this file keeps GL's two
 * materials (Material, BackMaterial).
 */

#include "sysinc.h"
#include <math.h>
#include <stdlib.h>

/*
 * GL's real values for the face tokens. GL_FRONT, GL_BACK and GL_FRONT_AND_BACK
 * are POSITIONAL members of gl.h's enum in this driver, so an application built
 * against this header passes a small number while one built against standard GL
 * headers passes these. Both are accepted, exactly as draw.c accepts both
 * spellings of GL_SPHERE_MAP. The positional members stop at 240, so the two
 * numberings cannot collide and no ordering between the tests matters.
 */
#define MGL_FRONT_SPEC          0x0404
#define MGL_BACK_SPEC           0x0405
#define MGL_FRONT_AND_BACK_SPEC 0x0408

/*
 * GL_LIGHTi -> 0..7, or -1 for anything else.
 *
 * Both spellings again, and here the positional one needs a word: GL_LIGHT0 is
 * 0x4000 and there is no positional alias, because lighting never existed in
 * this header before. So only the real values are legal, and the range test is
 * the whole validation.
 */
static int light_Index(GLenum light)
{
	if (light >= GL_LIGHT0 && light < (GLenum)(GL_LIGHT0 + MGL_MAX_LIGHTS))
		return (int)(light - GL_LIGHT0);

	return -1;
}

/*
 * A legal face token: GL_FRONT, GL_BACK or GL_FRONT_AND_BACK, in either
 * spelling. light_FaceMask below says which of GL's two materials it names.
 *
 * Returns GL_TRUE for any legal face token, GL_FALSE for a bad one.
 */
static GLboolean light_IsFace(GLenum face)
{
	return (face == GL_FRONT || face == GL_BACK || face == GL_FRONT_AND_BACK
	     || face == MGL_FRONT_SPEC || face == MGL_BACK_SPEC
	     || face == MGL_FRONT_AND_BACK_SPEC) ? GL_TRUE : GL_FALSE;
}

/* Which materials a legal face token names: bit 0 front, bit 1 back. */
int light_FaceMask(GLenum face)
{
	if (face == GL_FRONT || face == MGL_FRONT_SPEC)
		return 1;
	if (face == GL_BACK || face == MGL_BACK_SPEC)
		return 2;
	return 3;
}

static void light_Copy4(GLfloat *dst, const GLfloat *src)
{
	dst[0] = src[0];
	dst[1] = src[1];
	dst[2] = src[2];
	dst[3] = src[3];
}

/*
 * The fold. Recomputed whenever any lighting state changes, which is why the
 * per-draw path can write the uniform tail with no arithmetic beyond the
 * normal matrix (the modelview's inverse-transpose).
 *
 * LitBase collects every term that does not depend on a normal:
 *
 *     emission + light_model_ambient * material_ambient
 *              + SUM over ENABLED lights of light_ambient * material_ambient
 *
 * which is GL's lit-colour equation with the diffuse and specular sums removed.
 * Its alpha is the material's DIFFUSE alpha -- not the ambient alpha and not a
 * sum -- because that is the alpha GL gives a lit vertex.
 *
 * LitDiffuse[i] is light i's diffuse times the material diffuse. It is indexed
 * by LIGHT NUMBER, not by uniform-tail slot: the compaction into slots happens
 * when the tail is written, so that a disabled light between two enabled ones
 * costs a tail slot in neither, while this array stays readable by light number.
 *
 * No clamping happens here. GL clamps the FINAL vertex colour to [0,1], and
 * clamping the products early would darken a scene whose individual terms
 * legitimately exceed 1 while their sum does not.
 */
void light_Fold(GLcontext context)
{
	const MGLMaterial *m = &context->Material;
	/* GL_COLOR_MATERIAL replaces the named material component with the vertex
	 * colour. Every term it touches stays LINEAR in that colour, so each one
	 * folds to K0 + K1 * C: the tracked component is taken as ZERO in K0 and
	 * its light-side factor becomes K1. With colour material off every K1 is
	 * zero and K0 is exactly what this function always computed. */
	GLboolean on = context->ColorMaterial_State;
	GLenum    md = context->ColorMaterialMode;
	GLboolean tE = (GLboolean)(on && md == GL_EMISSION);
	GLboolean tA = (GLboolean)(on && (md == GL_AMBIENT || md == GL_AMBIENT_AND_DIFFUSE));
	GLboolean tD = (GLboolean)(on && (md == GL_DIFFUSE || md == GL_AMBIENT_AND_DIFFUSE));
	GLboolean tS = (GLboolean)(on && md == GL_SPECULAR);
	int i, c;

	for (c = 0; c < 3; c++)
	{
		context->LitBase[c]  = (tE ? 0.0f : m->Emission[c])
		                     + context->LightModelAmbient[c] * (tA ? 0.0f : m->Ambient[c]);
		context->LitBaseC[c] = (tE ? 1.0f : 0.0f)
		                     + (tA ? context->LightModelAmbient[c] : 0.0f);
	}
	/* GL gives a lit vertex the material DIFFUSE alpha, so tracking diffuse
	 * makes the vertex colour's own alpha the answer. */
	context->LitBase[3]  = tD ? 0.0f : m->Diffuse[3];
	context->LitBaseC[3] = tD ? 1.0f : 0.0f;

	for (i = 0; i < MGL_MAX_LIGHTS; i++)
	{
		const MGLLight *L = &context->Light[i];

		if ((context->LightMask & (1U << i)) == 0)
		{
			/* A disabled light contributes nothing, and its folded diffuse
			 * is zeroed rather than left stale: the tail writer reads this
			 * array by light number and a light re-enabled later must not
			 * pick up a product folded against an older material. */
			for (c = 0; c < 3; c++)
			{
				context->LitDiffuse[i][c]   = 0.0f;
				context->LitSpecular[i][c]  = 0.0f;
				context->LitDiffuseC[i][c]  = 0.0f;
				context->LitSpecularC[i][c] = 0.0f;
			}
			continue;
		}

		for (c = 0; c < 3; c++)
		{
			context->LitBase[c]        += L->Ambient[c] * (tA ? 0.0f : m->Ambient[c]);
			context->LitBaseC[c]       += tA ? L->Ambient[c] : 0.0f;
			context->LitDiffuse[i][c]   = L->Diffuse[c]  * (tD ? 0.0f : m->Diffuse[c]);
			context->LitDiffuseC[i][c]  = tD ? L->Diffuse[c]  : 0.0f;
			context->LitSpecular[i][c]  = L->Specular[c] * (tS ? 0.0f : m->Specular[c]);
			context->LitSpecularC[i][c] = tS ? L->Specular[c] : 0.0f;
		}
	}
}

/*
 * GL 1.1 defaults, called once per context. Two of these are the kind of detail
 * that renders a whole scene black if it is assumed instead of read:
 *
 *   - LIGHT 0 IS SPECIAL. Its default diffuse and specular are (1,1,1,1); every
 *     other light's are (0,0,0,1). So a light the application enables without
 *     configuring lights nothing unless it happens to be light 0, and an
 *     implementation that gave all eight lights light 0's defaults would light
 *     scenes that GL leaves dark.
 *
 *   - The default POSITION is (0,0,1,0): w == 0, so the default light is
 *     DIRECTIONAL, shining down -z. Defaulting it to (0,0,1,1) instead would
 *     make it a point light one unit from the eye.
 */
void light_SetDefaults(GLcontext context)
{
	int i;

	context->Lighting_State = GL_FALSE;
	context->LightMask      = 0;
	context->LightSerial    = 0;

	for (i = 0; i < MGL_MAX_LIGHTS; i++)
	{
		MGLLight *L = &context->Light[i];

		L->Ambient[0] = 0.0f; L->Ambient[1] = 0.0f;
		L->Ambient[2] = 0.0f; L->Ambient[3] = 1.0f;

		if (i == 0)
		{
			L->Diffuse[0]  = 1.0f; L->Diffuse[1]  = 1.0f;
			L->Diffuse[2]  = 1.0f; L->Diffuse[3]  = 1.0f;
			L->Specular[0] = 1.0f; L->Specular[1] = 1.0f;
			L->Specular[2] = 1.0f; L->Specular[3] = 1.0f;
		}
		else
		{
			L->Diffuse[0]  = 0.0f; L->Diffuse[1]  = 0.0f;
			L->Diffuse[2]  = 0.0f; L->Diffuse[3]  = 1.0f;
			L->Specular[0] = 0.0f; L->Specular[1] = 0.0f;
			L->Specular[2] = 0.0f; L->Specular[3] = 1.0f;
		}

		L->Position[0] = 0.0f; L->Position[1] = 0.0f;
		L->Position[2] = 1.0f; L->Position[3] = 0.0f;

		L->SpotDirection[0] =  0.0f;
		L->SpotDirection[1] =  0.0f;
		L->SpotDirection[2] = -1.0f;
		L->SpotExponent     =  0.0f;
		L->SpotCutoff       =  180.0f;

		L->ConstantAttenuation  = 1.0f;
		L->LinearAttenuation    = 0.0f;
		L->QuadraticAttenuation = 0.0f;
	}

	context->Material.Ambient[0]  = 0.2f; context->Material.Ambient[1]  = 0.2f;
	context->Material.Ambient[2]  = 0.2f; context->Material.Ambient[3]  = 1.0f;
	context->Material.Diffuse[0]  = 0.8f; context->Material.Diffuse[1]  = 0.8f;
	context->Material.Diffuse[2]  = 0.8f; context->Material.Diffuse[3]  = 1.0f;
	context->Material.Specular[0] = 0.0f; context->Material.Specular[1] = 0.0f;
	context->Material.Specular[2] = 0.0f; context->Material.Specular[3] = 1.0f;
	context->Material.Emission[0] = 0.0f; context->Material.Emission[1] = 0.0f;
	context->Material.Emission[2] = 0.0f; context->Material.Emission[3] = 1.0f;
	context->Material.Shininess   = 0.0f;
	context->BackMaterial         = context->Material;   /* GL: both start equal */
	context->LitBackPass          = GL_FALSE;

	context->LightModelAmbient[0] = 0.2f;
	context->LightModelAmbient[1] = 0.2f;
	context->LightModelAmbient[2] = 0.2f;
	context->LightModelAmbient[3] = 1.0f;
	context->LightModelTwoSide    = GL_FALSE;
	context->LightModelLocalViewer = GL_FALSE;

	/* GL 1.1's own defaults: off, GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE.
	 * The mode matters even while disabled, because an application may call
	 * glColorMaterial once and enable it later. */
	context->ColorMaterial_State = GL_FALSE;
	context->ColorMaterialFace   = GL_FRONT_AND_BACK;
	context->ColorMaterialMode   = GL_AMBIENT_AND_DIFFUSE;

	light_Fold(context);
}

void GLLightfv(GLcontext context, GLenum light, GLenum pname, const GLfloat *params)
{
	int      n = light_Index(light);
	MGLLight *L;

	if (n < 0 || params == NULL)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	L = &context->Light[n];
	context->LightSerial++;

	switch (pname)
	{
		case GL_AMBIENT:
			light_Copy4(L->Ambient, params);
			break;
		case GL_DIFFUSE:
			light_Copy4(L->Diffuse, params);
			break;
		case GL_SPECULAR:
			light_Copy4(L->Specular, params);
			break;

		/*
		 * GL_POSITION is transformed by the MODELVIEW MATRIX IN FORCE NOW and
		 * stored in EYE coordinates. This is GL, not an optimisation: the light
		 * does not follow the modelview afterwards, so an application that sets
		 * its light under the camera transform and then rotates an object gets a
		 * light fixed in the world, which is what every scene expects.
		 *
		 * The 4th component is transformed too, not forced. A directional light
		 * has w == 0, and a 4x4 modelview applied to (x,y,z,0) correctly ignores
		 * the translation column -- so one expression serves both light types
		 * and the type survives the transform.
		 */
		case GL_POSITION:
		{
			#define a(x) (CurrentMV->v[OF_##x])

			L->Position[0] = a(11)*params[0] + a(12)*params[1]
			               + a(13)*params[2] + a(14)*params[3];
			L->Position[1] = a(21)*params[0] + a(22)*params[1]
			               + a(23)*params[2] + a(24)*params[3];
			L->Position[2] = a(31)*params[0] + a(32)*params[1]
			               + a(33)*params[2] + a(34)*params[3];
			L->Position[3] = a(41)*params[0] + a(42)*params[1]
			               + a(43)*params[2] + a(44)*params[3];

			#undef a
			break;
		}

		/*
		 * The spot direction is a DIRECTION, so it takes the upper 3x3 of the
		 * modelview and not the translation -- the same distinction the w == 0
		 * case of GL_POSITION above handles arithmetically.
		 */
		case GL_SPOT_DIRECTION:
		{
			#define a(x) (CurrentMV->v[OF_##x])

			L->SpotDirection[0] = a(11)*params[0] + a(12)*params[1] + a(13)*params[2];
			L->SpotDirection[1] = a(21)*params[0] + a(22)*params[1] + a(23)*params[2];
			L->SpotDirection[2] = a(31)*params[0] + a(32)*params[1] + a(33)*params[2];

			#undef a
			break;
		}

		case GL_SPOT_EXPONENT:
		case GL_SPOT_CUTOFF:
		case GL_CONSTANT_ATTENUATION:
		case GL_LINEAR_ATTENUATION:
		case GL_QUADRATIC_ATTENUATION:
			GLLightf(context, light, pname, params[0]);
			return;                 /* GLLightf folds and bumps the serial */

		default:
			GLFlagError(context, 1, GL_INVALID_ENUM);
			return;
	}

	light_Fold(context);
}

void GLLightf(GLcontext context, GLenum light, GLenum pname, GLfloat param)
{
	int      n = light_Index(light);
	MGLLight *L;

	if (n < 0)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	L = &context->Light[n];
	context->LightSerial++;

	switch (pname)
	{
		/* Stored, never read -- no spot or attenuation term exists in the lit
		 * shader yet. Stored anyway so glGetLightfv answers truthfully; see
		 * this file's header comment. */
		/* GL 1.1 2.13.2: out of range is GL_INVALID_VALUE, nothing stored
		 * (the CPU lighting uses these values; a negative exponent made its
		 * power infinite and the colour NaN). */
		case GL_SPOT_EXPONENT:
			if (!(param >= 0.0f && param <= 128.0f))
			{
				GLFlagError(context, 1, GL_INVALID_VALUE);
				return;
			}
			L->SpotExponent = param;
			break;
		case GL_SPOT_CUTOFF:
			if (!((param >= 0.0f && param <= 90.0f) || param == 180.0f))
			{
				GLFlagError(context, 1, GL_INVALID_VALUE);
				return;
			}
			L->SpotCutoff = param;
			break;
		case GL_CONSTANT_ATTENUATION:
		case GL_LINEAR_ATTENUATION:
		case GL_QUADRATIC_ATTENUATION:
			if (!(param >= 0.0f))
			{
				GLFlagError(context, 1, GL_INVALID_VALUE);
				return;
			}
			if (pname == GL_CONSTANT_ATTENUATION)     L->ConstantAttenuation  = param;
			else if (pname == GL_LINEAR_ATTENUATION)  L->LinearAttenuation    = param;
			else                                      L->QuadraticAttenuation = param;
			break;

		default:
			/* GL_AMBIENT and the rest are 4-component parameters; GL says the
			 * scalar entry point on one of those is GL_INVALID_ENUM. */
			GLFlagError(context, 1, GL_INVALID_ENUM);
			return;
	}

	light_Fold(context);
}

/*
 * GL_COLOR_MATERIAL's parameter. The face is stored so glGet can answer
 * GL_COLOR_MATERIAL_FACE, and read only by draw.c's two-sided emit, which
 * tracks the colour on the faces whose material it names.
 *
 * GL_SHININESS is deliberately not accepted: GL names five modes for this call
 * and shininess is not one of them, a scalar having no vertex colour to track.
 */
void GLColorMaterial(GLcontext context, GLenum face, GLenum mode)
{
	if (light_IsFace(face) == GL_FALSE)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	switch (mode)
	{
		case GL_EMISSION:
		case GL_AMBIENT:
		case GL_DIFFUSE:
		case GL_SPECULAR:
		case GL_AMBIENT_AND_DIFFUSE:
			break;

		default:
			GLFlagError(context, 1, GL_INVALID_ENUM);
			return;
	}

	context->ColorMaterialFace = face;
	context->ColorMaterialMode = mode;
	context->LightSerial++;
	light_Fold(context);
}

void GLMaterialfv(GLcontext context, GLenum face, GLenum pname, const GLfloat *params)
{
	if (light_IsFace(face) == GL_FALSE || params == NULL)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	if (pname == GL_SHININESS)
	{
		GLMaterialf(context, face, pname, params[0]);
		return;                     /* GLMaterialf folds and bumps the serial */
	}
	if (pname != GL_AMBIENT && pname != GL_DIFFUSE && pname != GL_SPECULAR
	    && pname != GL_EMISSION && pname != GL_AMBIENT_AND_DIFFUSE)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	context->LightSerial++;

	/* GL's two materials: GL_FRONT, GL_BACK, or both. The back one is read
	 * only by a lit draw under GL_LIGHT_MODEL_TWO_SIDE (draw.c). */
	{
		int mask = light_FaceMask(face);
		int f;

		for (f = 1; f <= 2; f++)
		{
			MGLMaterial *m = (f == 1) ? &context->Material : &context->BackMaterial;

			if ((mask & f) == 0)
				continue;
			switch (pname)
			{
				case GL_AMBIENT:  light_Copy4(m->Ambient, params);  break;
				case GL_DIFFUSE:  light_Copy4(m->Diffuse, params);  break;
				case GL_SPECULAR: light_Copy4(m->Specular, params); break;
				case GL_EMISSION: light_Copy4(m->Emission, params); break;
				/* One call setting both, which is what GL_COLOR_MATERIAL's
				 * default mode also names. */
				default:
					light_Copy4(m->Ambient, params);
					light_Copy4(m->Diffuse, params);
					break;
			}
		}
	}

	light_Fold(context);
}

void GLMaterialf(GLcontext context, GLenum face, GLenum pname, GLfloat param)
{
	if (light_IsFace(face) == GL_FALSE)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	if (pname != GL_SHININESS)
	{
		/* Everything else on the material is a 4-component parameter. */
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	/*
	 * Clamped to GL's [0,128] because a
	 * value outside it is GL_INVALID_VALUE, and flagging that is more useful
	 * than storing a number the shader would later have to defend against.
	 */
	if (param < 0.0f || param > 128.0f)
	{
		GLFlagError(context, 1, GL_INVALID_VALUE);
		return;
	}

	context->LightSerial++;
	if (light_FaceMask(face) & 1)
		context->Material.Shininess = param;
	if (light_FaceMask(face) & 2)
		context->BackMaterial.Shininess = param;
	light_Fold(context);
}

void GLLightModelfv(GLcontext context, GLenum pname, const GLfloat *params)
{
	if (params == NULL)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	switch (pname)
	{
		case GL_LIGHT_MODEL_AMBIENT:
			context->LightSerial++;
			light_Copy4(context->LightModelAmbient, params);
			light_Fold(context);
			break;

		case GL_LIGHT_MODEL_TWO_SIDE:
		case GL_LIGHT_MODEL_LOCAL_VIEWER:
			GLLightModelf(context, pname, params[0]);
			break;

		default:
			GLFlagError(context, 1, GL_INVALID_ENUM);
			break;
	}
}

void GLLightModelf(GLcontext context, GLenum pname, GLfloat param)
{
	switch (pname)
	{
		/* GL_LIGHT_MODEL_TWO_SIDE is read by draw.c's two-pass emit; the
		 * local-viewer distinction is stored only. Accepting both keeps an
		 * ordinary glLightModeli call from setting a sticky GL_INVALID_ENUM. */
		case GL_LIGHT_MODEL_TWO_SIDE:
			context->LightModelTwoSide = (param != 0.0f) ? GL_TRUE : GL_FALSE;
			break;
		case GL_LIGHT_MODEL_LOCAL_VIEWER:
			context->LightModelLocalViewer = (param != 0.0f) ? GL_TRUE : GL_FALSE;
			break;

		default:
			GLFlagError(context, 1, GL_INVALID_ENUM);
			break;
	}
}

/*
 * The queries. GL_POSITION answers in EYE coordinates, which is what is stored
 * and what GL specifies glGetLightfv returns -- it does NOT undo the modelview
 * transform to hand back the application's own numbers.
 */
void GLGetLightfv(GLcontext context, GLenum light, GLenum pname, GLfloat *params)
{
	int            n = light_Index(light);
	const MGLLight *L;

	if (n < 0 || params == NULL)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	L = &context->Light[n];

	switch (pname)
	{
		case GL_AMBIENT:    light_Copy4(params, L->Ambient);  break;
		case GL_DIFFUSE:    light_Copy4(params, L->Diffuse);  break;
		case GL_SPECULAR:   light_Copy4(params, L->Specular); break;
		case GL_POSITION:   light_Copy4(params, L->Position); break;

		case GL_SPOT_DIRECTION:
			params[0] = L->SpotDirection[0];
			params[1] = L->SpotDirection[1];
			params[2] = L->SpotDirection[2];
			break;

		case GL_SPOT_EXPONENT:           params[0] = L->SpotExponent;        break;
		case GL_SPOT_CUTOFF:             params[0] = L->SpotCutoff;          break;
		case GL_CONSTANT_ATTENUATION:    params[0] = L->ConstantAttenuation; break;
		case GL_LINEAR_ATTENUATION:      params[0] = L->LinearAttenuation;   break;
		case GL_QUADRATIC_ATTENUATION:   params[0] = L->QuadraticAttenuation; break;

		default:
			GLFlagError(context, 1, GL_INVALID_ENUM);
			break;
	}
}

void GLGetMaterialfv(GLcontext context, GLenum face, GLenum pname, GLfloat *params)
{
	if (light_IsFace(face) == GL_FALSE || params == NULL)
	{
		GLFlagError(context, 1, GL_INVALID_ENUM);
		return;
	}

	/* GL_BACK answers the back material; GL_FRONT_AND_BACK is not a legal
	 * query face in GL, and is answered from the front one as before. */
	{
		const MGLMaterial *m = (light_FaceMask(face) == 2) ? &context->BackMaterial : &context->Material;

	switch (pname)
	{
		case GL_AMBIENT:   light_Copy4(params, m->Ambient);  break;
		case GL_DIFFUSE:   light_Copy4(params, m->Diffuse);  break;
		case GL_SPECULAR:  light_Copy4(params, m->Specular); break;
		case GL_EMISSION:  light_Copy4(params, m->Emission); break;
		case GL_SHININESS: params[0] = m->Shininess;         break;

		default:
			GLFlagError(context, 1, GL_INVALID_ENUM);
			break;
	}
	}
}

/*
 * LIGHTING ON THE CPU, for the draws the lit shaders cannot express.
 *
 * The lit vertex shaders are full (170 and 175 of 256 instructions) and model
 * one light: the first enabled one, directional or point, without attenuation
 * or spot, with the eye normal always normalised. A draw needing more is lit
 * here instead, per vertex, by GL 1.1 section 2.13.1, and drawn by the unlit
 * smooth path with the result as its vertex colours:
 *
 *   c = e + a_cs * a_cm
 *     + sum over the enabled lights of att * spot *
 *       (a_cl * a_cm + (n . VP) d_cl * d_cm + f (n . h)^s s_cl * s_cm)
 *
 * clamped to [0,1], alpha the material's diffuse alpha. light_CpuBegin and
 * light_CpuEnd bracket ONE draw call (GLEnd, the array draws, a list replay):
 * Begin saves the vertex colours, writes the lit ones, turns GL_LIGHTING off
 * for that draw (and the shade model smooth for a two-sided or wireframe
 * one); End puts all three back. The
 * vertex buffer can be a display list's own vertices, which is why the colours
 * are restored rather than left lit.
 *
 * Two-sided: the back colours (back material, normal negated) are computed as
 * well and parked after the saved ones; draw.c's two-sided wrapper swaps them
 * in for its back-face pass.
 *
 * GL_FLAT stays flat: each primitive in its provoking vertex's lit colour
 * (GL 1.1 2.13.7), through draw.c's unlit flat paths -- except two-sided and
 * wireframe draws, which are drawn smooth (see light_CpuBegin).
 */
extern int g_mglv3d_vb_gather;
/* draw.c (31.0): set while an array draw's gather gave every vertex its own
 * normal; immediate mode counts NormalBufferPointer instead. */
extern int g_mglv3d_vb_normals;
extern GLboolean m_Invert4(const GLfloat *m, GLfloat *out);

/* One enabled light, prepared once per draw. */
typedef struct
{
	GLfloat pos[3];       /* eye space: a direction (unit) or a point */
	GLboolean point;
	GLboolean hconst;     /* directional, viewer at infinity: h is constant */
	GLfloat h[3];         /* then the unit half vector */
	GLfloat sdir[3];      /* unit spot direction, eye space */
	GLfloat spotcos;      /* cos(cutoff); -2 = no spot */
	GLfloat spotexp;
	GLfloat k0, k1, k2;
	const MGLLight *L;
} light_Prep;

/* GL's initial current normal (0,0,1), for a slot-0 normal never set */
static const MGLNormal s_light_defnormal = { 0.0f, 0.0f, 1.0f, 0.0f };

extern int d_DrawIsMultitex(GLcontext context);   /* draw.c */

/* Any specular term at all: an enabled light with a specular colour, and a
 * material (or GL_COLOR_MATERIAL tracking GL_SPECULAR) that has one. */
static int light_HasSpecular(GLcontext context)
{
	const MGLMaterial *f = &context->Material, *b = &context->BackMaterial;
	int i, mat;

	mat = (f->Specular[0] != 0.0f || f->Specular[1] != 0.0f || f->Specular[2] != 0.0f)
	   || (context->LightModelTwoSide
	       && (b->Specular[0] != 0.0f || b->Specular[1] != 0.0f || b->Specular[2] != 0.0f))
	   || (context->ColorMaterial_State && context->ColorMaterialMode == GL_SPECULAR);
	if (!mat)
		return 0;
	for (i = 0; i < MGL_MAX_LIGHTS; i++)
		if ((context->LightMask & (1U << i))
		    && (context->Light[i].Specular[0] != 0.0f || context->Light[i].Specular[1] != 0.0f
		        || context->Light[i].Specular[2] != 0.0f))
			return 1;
	return 0;
}

/* Does this draw need lighting the shaders do not do? GL_LIGHTING is on.
 *
 * The multi-light shaders (draw.c, d_LitTier: 2, 4 or 8 lights) light point
 * and directional lights with attenuation, so several lights, or one with
 * attenuation, stay on the GPU -- for the shapes they exist for (not colour
 * material, not multitexture; a real-w draw is not seen here and would fall
 * to the one-light shader: EXPERIMENT ONLY) and without a spot light or a
 * local viewer. GL_NORMALIZE off under a non-orthogonal modelview stays on
 * the CPU for any light count: every lit shader normalises. */
int light_NeedsCpu(GLcontext context)
{
	GLuint m = context->LightMask & 0xFF;
	const MGLLight *L;
	int i, multi;

	if (m == 0)
		return 0;               /* LitBase alone: the shader's answer is exact */

	/* Without GL_NORMALIZE GL leaves the eye normal as long as the modelview
	 * makes it, and the shader normalises it. The same answer only while the
	 * modelview's 3x3 keeps lengths: an orthogonal 3x3, rows of unit length
	 * AND at right angles (unit rows alone let a shear through: rows (1,0,0),
	 * (0.6,0.8,0), (0,0,1) make unit normals 0.79 to 1.58 long). */
	/* GL_RESCALE_NORMAL counts as GL_NORMALIZE throughout: for the unit
	 * normals it is meant for, the two give the same normal. */
	if (!context->Normalize_State && !context->RescaleNormal_State)
	{
		#define a(x) (CurrentMV->v[OF_##x])
		GLfloat r1 = a(11)*a(11) + a(12)*a(12) + a(13)*a(13);
		GLfloat r2 = a(21)*a(21) + a(22)*a(22) + a(23)*a(23);
		GLfloat r3 = a(31)*a(31) + a(32)*a(32) + a(33)*a(33);
		GLfloat d12 = a(11)*a(21) + a(12)*a(22) + a(13)*a(23);
		GLfloat d13 = a(11)*a(31) + a(12)*a(32) + a(13)*a(33);
		GLfloat d23 = a(21)*a(31) + a(22)*a(32) + a(23)*a(33);
		#undef a
		if (fabs(r1 - 1.0f) > 1e-3f || fabs(r2 - 1.0f) > 1e-3f || fabs(r3 - 1.0f) > 1e-3f
		    || fabs(d12) > 1e-3f || fabs(d13) > 1e-3f || fabs(d23) > 1e-3f)
			return 1;
	}

	for (i = 0; i < MGL_MAX_LIGHTS; i++)
		if ((m & (1U << i)) && context->Light[i].SpotCutoff != 180.0f)
			return 1;           /* no shader has a spot term */

	for (i = 0; !(m & (1U << i)); i++)
		;
	L = &context->Light[i];
	multi = (m & (m - 1)) != 0
	     || (L->Position[3] != 0.0f
	         && (L->ConstantAttenuation != 1.0f || L->LinearAttenuation != 0.0f
	             || L->QuadraticAttenuation != 0.0f));
	if (multi)
		return (context->LightModelLocalViewer || context->ColorMaterial_State
		        || d_DrawIsMultitex(context)) ? 1 : 0;

	if (context->LightModelLocalViewer && light_HasSpecular(context))
		return 1;               /* the shader's viewer is at infinity (it only moves specular) */
	return 0;
}

static GLfloat light_Pow(GLfloat x, GLfloat e)
{
	if (e == 0.0f)
		return 1.0f;
	if (x <= 0.0f)
		return 0.0f;
	return (GLfloat)exp((double)e * log((double)x));
}

/*
 * (n . h)^shininess by table: exp and log per vertex and light are what the
 * CPU path would otherwise spend its time on (the 68881's transcendentals are
 * emulated on a PiStorm). 1024 steps with linear interpolation are within
 * 0.002 of the power even at shininess 128, where the curve is steepest --
 * under half of the 1/255 a colour channel keeps. A few tables are kept, keyed
 * by the exponent, as a scene alternates materials. A hit on the slot due to
 * be replaced next moves that slot on, so the front and the back table of one
 * draw never evict each other. Library-global: the shell runs one context's
 * calls at a time while several live.
 */
#define LT_POW_N    1024
#define LT_POW_SETS 8           /* least recently used replaced */
static GLfloat s_powtab[LT_POW_SETS][LT_POW_N + 3];   /* [N + 2]: the exponent */
static GLfloat s_powkey[LT_POW_SETS] = { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };
static ULONG   s_powused[LT_POW_SETS];
static ULONG   s_powclock = 0;

static const GLfloat *light_PowTable(GLfloat e)
{
	GLfloat *t;
	int i, k, old = 0;

	s_powclock++;
	for (i = 0; i < LT_POW_SETS; i++)
	{
		if (s_powkey[i] == e)
		{
			s_powused[i] = s_powclock;
			return s_powtab[i];
		}
		if (s_powused[i] < s_powused[old])
			old = i;
	}
	t = s_powtab[old];
	for (k = 0; k <= LT_POW_N; k++)
		t[k] = light_Pow((GLfloat)k / (GLfloat)LT_POW_N, e);
	t[LT_POW_N + 1] = t[LT_POW_N];
	t[LT_POW_N + 2] = e;
	s_powkey[old]  = e;
	s_powused[old] = s_powclock;
	return t;
}

static GLfloat light_PowLookup(const GLfloat *t, GLfloat x)
{
	GLfloat f;
	int i;

	if (!(x > 0.0f))
		return t[0];            /* NaN too */
	if (x > 1.0f)
	{
		/* An unnormalised normal: GL's (n.h)^s exceeds 1. Kept finite: at a
		 * high shininess it overflows, and an infinite power times a zero
		 * specular colour is NaN, which the channel's clamp made black. Any
		 * specular past 1 clamps the same, capped or not. */
		f = light_Pow(x, t[LT_POW_N + 2]);
		return (f < 1e18f) ? f : 1e18f;
	}
	if (x == 1.0f)
		return t[LT_POW_N];
	f = x * (GLfloat)LT_POW_N;
	i = (int)f;
	return t[i] + (t[i + 1] - t[i]) * (f - (GLfloat)i);
}

static GLfloat light_Clamp(GLfloat x)
{
	return (x > 0.0f) ? ((x < 1.0f) ? x : 1.0f) : 0.0f;   /* NaN to 0 */
}

/* One vertex, one face. P is the eye position (read only when a light or the
 * viewer needs it), N the eye normal (already negated for a back face), mat
 * the face's material, pt its specular power table, vc the vertex colour and
 * cm whether GL_COLOR_MATERIAL tracks into this face. */
static void light_Shade(GLcontext context, const light_Prep *lp, int nl,
                        const GLfloat *P, const GLfloat *N,
                        const MGLMaterial *mat, const GLfloat *pt,
                        const MGLColor *vc, GLboolean cm, MGLColor *out)
{
	GLenum md = context->ColorMaterialMode;
	GLfloat ma[3], mdf[4], ms[3], me[3];
	GLfloat c[3];
	GLfloat ve[3];
	GLboolean spec;
	int i, k;

	for (k = 0; k < 3; k++)
	{
		ma[k]  = mat->Ambient[k];
		mdf[k] = mat->Diffuse[k];
		ms[k]  = mat->Specular[k];
		me[k]  = mat->Emission[k];
	}
	mdf[3] = mat->Diffuse[3];
	if (cm)
	{
		GLfloat v4[4];
		v4[0] = vc->r; v4[1] = vc->g; v4[2] = vc->b; v4[3] = vc->a;
		for (k = 0; k < 3; k++)
		{
			if (md == GL_AMBIENT || md == GL_AMBIENT_AND_DIFFUSE) ma[k]  = v4[k];
			if (md == GL_DIFFUSE || md == GL_AMBIENT_AND_DIFFUSE) mdf[k] = v4[k];
			if (md == GL_SPECULAR)                                ms[k]  = v4[k];
			if (md == GL_EMISSION)                                me[k]  = v4[k];
		}
		if (md == GL_DIFFUSE || md == GL_AMBIENT_AND_DIFFUSE)
			mdf[3] = v4[3];
	}
	spec = (ms[0] != 0.0f || ms[1] != 0.0f || ms[2] != 0.0f) ? GL_TRUE : GL_FALSE;

	for (k = 0; k < 3; k++)
		c[k] = me[k] + context->LightModelAmbient[k] * ma[k];

	/* The viewer: at infinity along +z, or (local viewer) at the eye. */
	ve[0] = 0.0f; ve[1] = 0.0f; ve[2] = 1.0f;
	if (context->LightModelLocalViewer)
	{
		GLfloat l = (GLfloat)sqrt((double)(P[0]*P[0] + P[1]*P[1] + P[2]*P[2]));
		if (l > 0.0f)
		{
			ve[0] = -P[0] / l; ve[1] = -P[1] / l; ve[2] = -P[2] / l;
		}
	}

	for (i = 0; i < nl; i++)
	{
		const light_Prep *p = &lp[i];
		const MGLLight *L = p->L;
		GLfloat vp[3], att = 1.0f, spot = 1.0f, ndl, ndh, f;

		if (p->point)
		{
			GLfloat d;
			vp[0] = p->pos[0] - P[0];
			vp[1] = p->pos[1] - P[1];
			vp[2] = p->pos[2] - P[2];
			d = (GLfloat)sqrt((double)(vp[0]*vp[0] + vp[1]*vp[1] + vp[2]*vp[2]));
			if (d > 0.0f)
			{
				f = 1.0f / d;
				vp[0] *= f; vp[1] *= f; vp[2] *= f;
			}
			f = p->k0 + p->k1 * d + p->k2 * d * d;
			att = (f > 0.0f) ? 1.0f / f : 1.0f;
		}
		else
		{
			vp[0] = p->pos[0]; vp[1] = p->pos[1]; vp[2] = p->pos[2];
		}

		if (p->spotcos > -1.5f)
		{
			GLfloat sc = -(vp[0]*p->sdir[0] + vp[1]*p->sdir[1] + vp[2]*p->sdir[2]);
			spot = (sc < p->spotcos) ? 0.0f : light_Pow(sc, p->spotexp);
		}
		f = att * spot;
		if (f == 0.0f)
			continue;

		ndl = N[0]*vp[0] + N[1]*vp[1] + N[2]*vp[2];
		if (ndl < 0.0f)
			ndl = 0.0f;
		ndh = 0.0f;
		if (ndl > 0.0f && spec)
		{
			if (p->hconst)
				ndh = N[0]*p->h[0] + N[1]*p->h[1] + N[2]*p->h[2];
			else
			{
				GLfloat h[3], hl;
				h[0] = vp[0] + ve[0]; h[1] = vp[1] + ve[1]; h[2] = vp[2] + ve[2];
				hl = (GLfloat)sqrt((double)(h[0]*h[0] + h[1]*h[1] + h[2]*h[2]));
				ndh = (hl > 0.0f) ? (N[0]*h[0] + N[1]*h[1] + N[2]*h[2]) / hl : 0.0f;
			}
			ndh = light_PowLookup(pt, ndh);
		}

		for (k = 0; k < 3; k++)
			c[k] += f * (L->Ambient[k] * ma[k] + ndl * L->Diffuse[k] * mdf[k]
			             + ndh * L->Specular[k] * ms[k]);
	}

	out->r = light_Clamp(c[0]);
	out->g = light_Clamp(c[1]);
	out->b = light_Clamp(c[2]);
	out->a = light_Clamp(mdf[3]);
}

int light_CpuBegin(GLcontext context)
{
	light_Prep lp[MGL_MAX_LIGHTS];
	GLfloat inv[16], it[9];
	const GLfloat *ptf, *ptb = NULL;
	int n, need, nl, i, k, two, cmmask;
	GLboolean cmf, cmb, needp;

	n = (int)context->VertexBufferPointer;
	if (n <= 0 || !light_NeedsCpu(context))
		return 0;
	/* Multitextured draws keep the shader: with lighting off they would take
	 * the multitexture shaders that read no vertex colour (unlit), while the
	 * lit one draws at least the first light, as before. */
	if (d_DrawIsMultitex(context))
		return 0;

	two  = context->LightModelTwoSide ? 1 : 0;
	need = two ? 2 * n : n;
	if (need > context->CpuLitCap)
	{
		MGLColor *buf = (MGLColor *)malloc((size_t)need * sizeof(MGLColor));
		if (buf == NULL)
			return 0;           /* drawn by the shader: wrong, but drawn */
		if (context->CpuLitSave)
			free(context->CpuLitSave);
		context->CpuLitSave = buf;
		context->CpuLitCap  = need;
	}

	/* The normal matrix: the inverse-transpose of the modelview's 3x3, row by
	 * row (draw.c's lit tail builds the same one). */
	if (m_Invert4(CurrentMV->v, inv))
	{
		#define b(x) (inv[OF_##x])
		it[0] = b(11); it[1] = b(21); it[2] = b(31);
		it[3] = b(12); it[4] = b(22); it[5] = b(32);
		it[6] = b(13); it[7] = b(23); it[8] = b(33);
		#undef b
	}
	else
	{
		for (k = 0; k < 9; k++)
			it[k] = (k % 4 == 0) ? 1.0f : 0.0f;
	}

	/* The enabled lights. GL_POSITION and GL_SPOT_DIRECTION are stored in
	 * eye space already (GLLightfv applies the modelview of the time). The
	 * eye position of a vertex is needed only for a point light, a spot cone
	 * or a local viewer. */
	needp = context->LightModelLocalViewer;
	nl = 0;
	for (i = 0; i < MGL_MAX_LIGHTS; i++)
	{
		const MGLLight *L = &context->Light[i];
		light_Prep *p;

		if (!(context->LightMask & (1U << i)))
			continue;
		p = &lp[nl++];
		p->L = L;
		p->hconst = GL_FALSE;
		if (L->Position[3] != 0.0f)
		{
			p->point  = GL_TRUE;
			p->pos[0] = L->Position[0] / L->Position[3];
			p->pos[1] = L->Position[1] / L->Position[3];
			p->pos[2] = L->Position[2] / L->Position[3];
			p->k0 = L->ConstantAttenuation;
			p->k1 = L->LinearAttenuation;
			p->k2 = L->QuadraticAttenuation;
			needp = GL_TRUE;
		}
		else
		{
			GLfloat l = (GLfloat)sqrt((double)(L->Position[0]*L->Position[0]
			            + L->Position[1]*L->Position[1] + L->Position[2]*L->Position[2]));
			p->point = GL_FALSE;
			if (l == 0.0f) l = 1.0f;
			p->pos[0] = L->Position[0] / l;
			p->pos[1] = L->Position[1] / l;
			p->pos[2] = L->Position[2] / l;
			p->k0 = 1.0f; p->k1 = 0.0f; p->k2 = 0.0f;
			if (!context->LightModelLocalViewer)
			{
				/* Light and viewer both at infinity: one half vector for
				 * every vertex. */
				GLfloat hl;
				p->h[0] = p->pos[0]; p->h[1] = p->pos[1]; p->h[2] = p->pos[2] + 1.0f;
				hl = (GLfloat)sqrt((double)(p->h[0]*p->h[0] + p->h[1]*p->h[1] + p->h[2]*p->h[2]));
				if (hl > 0.0f)
				{
					p->h[0] /= hl; p->h[1] /= hl; p->h[2] /= hl;
				}
				p->hconst = GL_TRUE;
			}
		}
		p->spotcos = -2.0f;
		p->spotexp = L->SpotExponent;
		if (L->SpotCutoff != 180.0f)
		{
			GLfloat l = (GLfloat)sqrt((double)(L->SpotDirection[0]*L->SpotDirection[0]
			            + L->SpotDirection[1]*L->SpotDirection[1]
			            + L->SpotDirection[2]*L->SpotDirection[2]));
			if (l == 0.0f) l = 1.0f;
			p->sdir[0] = L->SpotDirection[0] / l;
			p->sdir[1] = L->SpotDirection[1] / l;
			p->sdir[2] = L->SpotDirection[2] / l;
			p->spotcos = (GLfloat)cos((double)L->SpotCutoff * 3.14159265358979 / 180.0);
			needp = GL_TRUE;
		}
	}

	cmmask = light_FaceMask(context->ColorMaterialFace);
	cmf = (context->ColorMaterial_State && (cmmask & 1)) ? GL_TRUE : GL_FALSE;
	cmb = (context->ColorMaterial_State && (cmmask & 2)) ? GL_TRUE : GL_FALSE;
	ptf = light_PowTable(context->Material.Shininess);
	if (two)
		ptb = light_PowTable(context->BackMaterial.Shininess);

	/*
	 * THE FAST CASE: every light directional, no spot, the viewer at infinity
	 * -- GLTron's world and trails, two lights, two-sided, the trails with
	 * GL_COLOR_MATERIAL. As in light_Fold, every channel is K0 + K1 * C (C the
	 * vertex colour, K1 zero without colour material), and both K are sums of
	 * per-light constants weighted by n.l and (n.h)^s. So the constants are
	 * folded per draw and face, and a vertex costs its normal, the dot products
	 * (shared by both faces: the back face's are the negated ones) and a
	 * multiply-add per term. The 68881 arithmetic is what CPU lighting costs on
	 * a PiStorm (about 1 us per vertex and face through light_Shade).
	 */
	if (!needp)
	{
		typedef struct
		{
			GLfloat b0[3], b1[3];                  /* base: K0 and K1 parts */
			GLfloat d0[MGL_MAX_LIGHTS][3], d1[MGL_MAX_LIGHTS][3];
			GLfloat s0[MGL_MAX_LIGHTS][3], s1[MGL_MAX_LIGHTS][3];
			GLfloat a0, a1;                        /* alpha = a0 + a1 * C.a */
			GLboolean spec;
		} face_Fold;
		face_Fold ff[2];
		GLenum md = context->ColorMaterialMode;
		int f;

		for (f = 0; f < (two ? 2 : 1); f++)
		{
			const MGLMaterial *m = (f == 0) ? &context->Material : &context->BackMaterial;
			GLboolean on = (f == 0) ? cmf : cmb;
			GLboolean tE = (GLboolean)(on && md == GL_EMISSION);
			GLboolean tA = (GLboolean)(on && (md == GL_AMBIENT || md == GL_AMBIENT_AND_DIFFUSE));
			GLboolean tD = (GLboolean)(on && (md == GL_DIFFUSE || md == GL_AMBIENT_AND_DIFFUSE));
			GLboolean tS = (GLboolean)(on && md == GL_SPECULAR);
			face_Fold *q = &ff[f];

			q->spec = GL_FALSE;
			for (k = 0; k < 3; k++)
			{
				GLfloat amb = context->LightModelAmbient[k];
				for (i = 0; i < nl; i++)
					amb += lp[i].L->Ambient[k];
				q->b0[k] = (tE ? 0.0f : m->Emission[k]) + (tA ? 0.0f : amb * m->Ambient[k]);
				q->b1[k] = (tE ? 1.0f : 0.0f) + (tA ? amb : 0.0f);
				for (i = 0; i < nl; i++)
				{
					const MGLLight *L = lp[i].L;
					q->d0[i][k] = tD ? 0.0f : L->Diffuse[k] * m->Diffuse[k];
					q->d1[i][k] = tD ? L->Diffuse[k] : 0.0f;
					q->s0[i][k] = tS ? 0.0f : L->Specular[k] * m->Specular[k];
					q->s1[i][k] = tS ? L->Specular[k] : 0.0f;
					if (q->s0[i][k] != 0.0f || q->s1[i][k] != 0.0f)
						q->spec = GL_TRUE;
				}
			}
			q->a0 = tD ? 0.0f : m->Diffuse[3];
			q->a1 = tD ? 1.0f : 0.0f;
		}

		for (i = 0; i < n; i++)
		{
			MGLVertex *v = &context->VertexBuffer[i];
			const MGLNormal *no;
			GLfloat N[3], d[MGL_MAX_LIGHTS], hd[MGL_MAX_LIGHTS], l;
			int nbp, j;

			nbp = (context->NormalBufferPointer > 0 || g_mglv3d_vb_normals) ? (int)v->normal : 0;
			no  = &context->NormalBuffer[nbp];
			if (nbp == 0 && no->x == 0.0f && no->y == 0.0f && no->z == 0.0f)
				no = &s_light_defnormal;   /* GL's initial normal, as d_PackNormal3 */
			N[0] = it[0]*no->x + it[1]*no->y + it[2]*no->z;
			N[1] = it[3]*no->x + it[4]*no->y + it[5]*no->z;
			N[2] = it[6]*no->x + it[7]*no->y + it[8]*no->z;
			if (context->Normalize_State || context->RescaleNormal_State)
			{
				l = (GLfloat)sqrt((double)(N[0]*N[0] + N[1]*N[1] + N[2]*N[2]));
				if (l > 0.0f)
				{
					l = 1.0f / l;
					N[0] *= l; N[1] *= l; N[2] *= l;
				}
			}
			for (j = 0; j < nl; j++)
			{
				d[j]  = N[0]*lp[j].pos[0] + N[1]*lp[j].pos[1] + N[2]*lp[j].pos[2];
				hd[j] = (ff[0].spec || (two && ff[1].spec))
				        ? N[0]*lp[j].h[0] + N[1]*lp[j].h[1] + N[2]*lp[j].h[2] : 0.0f;
			}
			context->CpuLitSave[i] = v->color;

			for (f = (two ? 1 : 0); f >= 0; f--)
			{
				const face_Fold *q = &ff[f];
				const MGLColor *vc = &context->CpuLitSave[i];
				GLfloat k0[3], k1[3], sg = (f == 0) ? 1.0f : -1.0f;
				MGLColor *o = (f == 0) ? &v->color : &context->CpuLitSave[n + i];

				k0[0] = q->b0[0]; k0[1] = q->b0[1]; k0[2] = q->b0[2];
				k1[0] = q->b1[0]; k1[1] = q->b1[1]; k1[2] = q->b1[2];
				for (j = 0; j < nl; j++)
				{
					GLfloat dd = sg * d[j], s;

					if (dd <= 0.0f)
						continue;
					k0[0] += dd * q->d0[j][0]; k0[1] += dd * q->d0[j][1]; k0[2] += dd * q->d0[j][2];
					k1[0] += dd * q->d1[j][0]; k1[1] += dd * q->d1[j][1]; k1[2] += dd * q->d1[j][2];
					if (q->spec)
					{
						s = light_PowLookup((f == 0) ? ptf : ptb, sg * hd[j]);
						k0[0] += s * q->s0[j][0]; k0[1] += s * q->s0[j][1]; k0[2] += s * q->s0[j][2];
						k1[0] += s * q->s1[j][0]; k1[1] += s * q->s1[j][1]; k1[2] += s * q->s1[j][2];
					}
				}
				o->r = light_Clamp(k0[0] + k1[0] * vc->r);
				o->g = light_Clamp(k0[1] + k1[1] * vc->g);
				o->b = light_Clamp(k0[2] + k1[2] * vc->b);
				o->a = light_Clamp(q->a0 + q->a1 * vc->a);
			}
		}
		goto done;
	}

	for (i = 0; i < n; i++)
	{
		MGLVertex *v = &context->VertexBuffer[i];
		const MGLNormal *no;
		GLfloat P[3], N[3], w, l;
		int nbp;

		if (needp)
		{
			#define a(x) (CurrentMV->v[OF_##x])
			P[0] = a(11)*v->v.x + a(12)*v->v.y + a(13)*v->v.z + a(14)*v->v.w;
			P[1] = a(21)*v->v.x + a(22)*v->v.y + a(23)*v->v.z + a(24)*v->v.w;
			P[2] = a(31)*v->v.x + a(32)*v->v.y + a(33)*v->v.z + a(34)*v->v.w;
			w    = a(41)*v->v.x + a(42)*v->v.y + a(43)*v->v.z + a(44)*v->v.w;
			#undef a
			if (w != 0.0f && w != 1.0f)
			{
				w = 1.0f / w;
				P[0] *= w; P[1] *= w; P[2] *= w;
			}
		}
		else
		{
			P[0] = 0.0f; P[1] = 0.0f; P[2] = 0.0f;
		}

		/* The vertex's own normal, as draw.c's texgen reads it. */
		nbp = (context->NormalBufferPointer > 0 || g_mglv3d_vb_normals) ? (int)v->normal : 0;
		no  = &context->NormalBuffer[nbp];
		if (nbp == 0 && no->x == 0.0f && no->y == 0.0f && no->z == 0.0f)
			no = &s_light_defnormal;       /* GL's initial normal, as d_PackNormal3 */
		N[0] = it[0]*no->x + it[1]*no->y + it[2]*no->z;
		N[1] = it[3]*no->x + it[4]*no->y + it[5]*no->z;
		N[2] = it[6]*no->x + it[7]*no->y + it[8]*no->z;
		if (context->Normalize_State || context->RescaleNormal_State)
		{
			l = (GLfloat)sqrt((double)(N[0]*N[0] + N[1]*N[1] + N[2]*N[2]));
			if (l > 0.0f)
			{
				l = 1.0f / l;
				N[0] *= l; N[1] *= l; N[2] *= l;
			}
		}

		context->CpuLitSave[i] = v->color;
		if (two)
		{
			GLfloat NB[3];
			NB[0] = -N[0]; NB[1] = -N[1]; NB[2] = -N[2];
			light_Shade(context, lp, nl, P, NB, &context->BackMaterial, ptb, &v->color, cmb,
			            &context->CpuLitSave[n + i]);
		}
		light_Shade(context, lp, nl, P, N, &context->Material, ptf, &v->color, cmf, &v->color);
	}

done:
	context->CpuLitN        = n;
	context->CpuLitBack     = two ? &context->CpuLitSave[n] : NULL;
	/* The program's shade model stays: under GL_FLAT the unlit flat path
	 * (draw.c, d_FlatDraw/d_FlatLocked/d_FlatHw) gives each primitive its
	 * provoking vertex's colour, which is its CPU-lit one here, as GL's flat
	 * lighting says. Forcing GL_SMOOTH drew Gouraud where one light drew
	 * facets. Two exceptions draw smooth, as before: a two-sided draw (the
	 * two-sided wrapper swaps the back colours into the vertices, but the
	 * flat paths that draw a run in one colour take it once, from the front
	 * ones) and a wireframe (its edges take the current colour under
	 * GL_FLAT). */
	context->CpuLitShade    = context->ShadeModel;
	if (two || (context->CurPolygonMode != GL_FILL && context->CurPolygonMode == context->CurPolygonModeBack))
		context->ShadeModel = GL_SMOOTH;
	context->Lighting_State = GL_FALSE;
	return 1;
}

void light_CpuEnd(GLcontext context)
{
	int i;

	for (i = 0; i < context->CpuLitN; i++)
		context->VertexBuffer[i].color = context->CpuLitSave[i];
	context->Lighting_State = GL_TRUE;
	context->ShadeModel     = context->CpuLitShade;
	context->CpuLitBack     = NULL;
	context->CpuLitN        = 0;
}
