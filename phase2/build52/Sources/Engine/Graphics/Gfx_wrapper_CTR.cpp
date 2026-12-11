/*
 * Gfx_wrapper_CTR.cpp -- Serious Sam New 3DS (PLATFORM_3DS), Phase 2.
 *
 * The citro3d GFX backend (GAT_CTR) behind the engine's Gfx wrapper
 * seam: all 46 wrapper function pointers, the texture object table and
 * upload path, matrix composition, vertex staging and draw submission.
 * Included by Gfx_wrapper.cpp (PLATFORM_3DS only), mirroring how
 * Gfx_wrapper_OpenGL.cpp / Gfx_wrapper_Direct3D.cpp plug in. Driver
 * glue (citro3d init, frames, clears) lives in Gfx_CTR.cpp.
 *
 * Design (full record: phase2/renderer-design.md):
 *  - Wrapper state globals (GFX_*) remain the single source of truth,
 *    maintained with the same cache behaviour as the OGL backend.
 *    citro3d state is EMITTED FROM those globals at draw time, so the
 *    ctr_* state functions are cheap flag writes, exactly like-for-like
 *    with ogl_* semantics.
 *  - Matrices are composed on CPU (MVP = projection x view) and folded
 *    into PICA200 conventions at upload: framebuffer tilt
 *    (x' = y, y' = -x) and the depth-range remap (z' = a*z + b*w,
 *    a = (far-near)/2, b = (near+far)/2 - 1), which maps GL NDC z
 *    [-1,+1] into PICA's clip range [-1,0] (near -> -1, far -> 0).
 *    Depth is inverted in the BUFFER (post-clip), hence the flipped
 *    depth-compare table below and the far clear of 0. Build 8 note:
 *    through Build 7 the remap constants were sign-flipped and
 *    produced clip z/w = +1 at the near plane -- outside PICA's clip
 *    volume, so all geometry was hardware-clipped (see
 *    crash-analysis-build7.md). The clip fold and the buffer
 *    inversion are separate conventions; only the clip fold was
 *    wrong.
 *  - Textures: engine uploads packed RGBA32 + full mip chain; we
 *    convert (Build 3: everything to GPU_RGBA8), Morton-swizzle each
 *    level into heap staging and C3D_TexLoadImage it -- never a CPU
 *    write into texture memory (JK Build 4 crash lesson: VRAM texture
 *    memory is CPU-read-only under the CIA RSF).
 *  - Vertex data is expanded into an interleaved staging ring in
 *    linear memory at draw time (positions float3 / texcoords float4 /
 *    colours float4) because the GPU reads it asynchronously.
 */

#ifdef PLATFORM_3DS

#include <Engine/Graphics/Gfx_CTR.h>
#include <Engine/Graphics/Witness_CTR.h>   // SAM3DS B31 (patch 38): witness stamps
#include <Engine/Graphics/TexPrep_CTR.h>   // SAM3DS B29 (patch 36)
#include <Engine/Base/ParallelPreload.h>   // SAM3DS B29: Sam3DSParCoreGranted
#include <Engine/Base/Console.h>      // CPrintF (not pulled in by this TU)
#include <Engine/Base/Memory.h>       // SAM3DS patch 21: Sam3DSTexTag/Untag
#include <Engine/Base/Translation.h>  // TRANS
#include <limits>                    // IEEE-754 vertex range check
#include <c3d/uniforms.h>             // C3D_FVUnif store (patch 15 UNIFLOG)

/* ------------------------------------------------------------------ */
/* backend-local state                                                 */
/* ------------------------------------------------------------------ */

// matrices in row-major math convention: clip_i = sum_j M[i][j] * v_j
static FLOAT CTR_afProj[16];       // projection (ortho/frustum)
static FLOAT CTR_afView[16];       // view (modelview)
// Cache the CPU math, not GPU state: overlays can overwrite the uniforms.
static C3D_Mtx CTR_mtxMvp;
static FLOAT CTR_afMvpDepth[2];
static BOOL CTR_bMvpDirty = TRUE;
// per-unit texture matrix. MUST default to IDENTITY -- that is GL's
// texture-matrix default, and the engine relies on it: outside terrain
// rendering NOTHING ever calls gfxSetTextureMatrix, so whatever sits
// here is what every menu/world draw samples through. Through Build 9
// this array kept its static ZERO initialisation, so the shader's
// projective divide (sam_vshader: rcp(texmtx*tc).w) degenerated every
// textured draw's UVs to a constant/NaN and no texture ever appeared
// on screen -- while untextured draws (which never sample) rendered
// fine, and the TESTQUAD probe (which writes identity directly) worked.
// Patch 16 (Build 10): CTR_InitMatrixState() below identities all
// units at context creation (crash-analysis-build9.md).
static FLOAT CTR_afTexMtx[GFX_MAXTEXUNITS][16]; // per-unit texture matrix
// Cache the CPU packing only. The live citro3d uniform may be overwritten
// by an overlay/probe and must still be compared at each draw.
static C3D_Mtx CTR_mtxTexUnit0;
static BOOL CTR_bTexMatrixDirty = TRUE;
static BOOL  CTR_bProjSet = FALSE;

// bound arrays (set by the array pointers, consumed by DrawElements)
static GFXVertex4  *CTR_pvtxArray = NULL;
static GFXNormal   *CTR_pnorArray = NULL;
static GFXTexCoord *CTR_aptexArray[GFX_MAXTEXUNITS] = { NULL, NULL, NULL, NULL };
static BOOL         CTR_abTex4[GFX_MAXTEXUNITS]     = { FALSE, FALSE, FALSE, FALSE };
static GFXColor    *CTR_pcolArray = NULL;
static FLOAT        CTR_afConstColor[4] = { 1, 1, 1, 1 };  // r,g,b,a

static GfxPolyMode  CTR_ePolyMode = GFX_FILL;
static BOOL         CTR_bDepthBias = FALSE;   // recorded, not emitted (no HW polygon offset)
static DOUBLE       CTR_adClipPlane[4] = { 0, 0, 0, 0 }; // recorded, not emitted (no HW clip planes)
static FLOAT        CTR_fLODBias = 0.0f;      // applied to textures at bind

static void CTR_MtxIdentity( FLOAT *pf)
{
  memset( pf, 0, 16*sizeof(FLOAT));
  pf[0] = pf[5] = pf[10] = pf[15] = 1.0f;
}

// patch 16 (Build 10): establish the backend's matrix defaults at
// context creation (called from InitDriver_CTR's state-reset block in
// Gfx_CTR.cpp, the same place the GFX_* globals get their
// InitContext_OGL defaults). Today that is exactly one thing: the
// per-unit texture matrices start at IDENTITY, matching GL -- see the
// CTR_afTexMtx declaration comment for the Builds 3-9 failure this
// fixes. (Proj/view need no default: the engine sets both before any
// draw, and UNIFLOG proved the composed MVP sane on hardware.)
void CTR_InitMatrixState(void)
{
  CTR_bMvpDirty = TRUE;
  CTR_bTexMatrixDirty = TRUE;
  for( INDEX iUnit=0; iUnit<GFX_MAXTEXUNITS; iUnit++) {
    CTR_MtxIdentity( CTR_afTexMtx[iUnit]);
  }
}

// pfOut = pfA x pfB (apply pfB first, then pfA), row-major math convention
static void CTR_MtxMultiply( FLOAT *pfOut, const FLOAT *pfA, const FLOAT *pfB)
{
  FLOAT af[16];
  for( INDEX i=0; i<4; i++) {
    for( INDEX j=0; j<4; j++) {
      af[i*4+j] = pfA[i*4+0]*pfB[0*4+j] + pfA[i*4+1]*pfB[1*4+j]
                + pfA[i*4+2]*pfB[2*4+j] + pfA[i*4+3]*pfB[3*4+j];
    }
  }
  memcpy( pfOut, af, sizeof(af));
}

// GL column-major float[16] -> row-major math convention
static void CTR_MtxFromGL( FLOAT *pfOut, const FLOAT *pfGL)
{
  for( INDEX i=0; i<4; i++)
    for( INDEX j=0; j<4; j++)
      pfOut[i*4+j] = pfGL[j*4+i];
}

// upload a row-major math matrix into a C3D_Mtx via NAMED fields only
// (C3D_FVec stores components reversed in memory; raw float copies
// scramble the matrix -- the JK layer's hard-won rule).
static void CTR_MtxToC3D( C3D_Mtx *pOut, const FLOAT *pf)
{
  for( INDEX i=0; i<4; i++) {
    pOut->r[i].x = pf[i*4+0];
    pOut->r[i].y = pf[i*4+1];
    pOut->r[i].z = pf[i*4+2];
    pOut->r[i].w = pf[i*4+3];
  }
}

// CPU-only derivation; the caller still checks citro3d's live uniform store.
static const C3D_Mtx &CTR_DeriveMvp(void)
{
  const FLOAT afDepth[2] = { GFX_fMinDepthRange, GFX_fMaxDepthRange };
  if (!CTR_bMvpDirty
      && memcmp(CTR_afMvpDepth, afDepth, sizeof(afDepth))==0) {
    return CTR_mtxMvp;
  }
  FLOAT afMVP[16];
  CTR_MtxMultiply( afMVP, CTR_afProj, CTR_afView);

  // PICA folds (see header): tilt rows, then z-row remap from depth range.
  // Build 8 (patch 14, crash-analysis-build7.md): the remap constants
  // were SIGN-FLIPPED through Build 7 -- they delivered the inverted
  // DEPTH-BUFFER value (1.0 at near) where a CLIP coordinate was
  // required. PICA200 clips z to [-w, 0] (citro3d Mtx_PerspTilt maps
  // near -> -1, far -> 0; the JK layer's hardware-proven lesson), so
  // every vertex the backend ever submitted landed at clip z/w = +1.0
  // (GL near) and was hardware-clipped; only the GX clears (which
  // bypass clipping) ever reached the screen -- the stable green of
  // Build 7. Correct map: GL NDC [-1,+1] -> PICA clip [-1,0], i.e.
  // z' = ((z_ndc - 1)/2) * w. The depth-buffer inversion itself is
  // real and UNCHANGED: it lives in the flipped compare table and the
  // far clear of 0, which operate post-clip and stay as they are.
  const FLOAT fA =  (GFX_fMaxDepthRange - GFX_fMinDepthRange) * 0.5f;
  const FLOAT fB =  (GFX_fMinDepthRange + GFX_fMaxDepthRange) * 0.5f - 1.0f;
  FLOAT afFold[16];
  for( INDEX j=0; j<4; j++) {
    afFold[0*4+j] =  afMVP[1*4+j];                    // x' =  y
    afFold[1*4+j] = -afMVP[0*4+j];                    // y' = -x
    afFold[2*4+j] =  fA*afMVP[2*4+j] + fB*afMVP[3*4+j];
    afFold[3*4+j] =  afMVP[3*4+j];
  }
  CTR_MtxToC3D(&CTR_mtxMvp, afFold);
  memcpy(CTR_afMvpDepth, afDepth, sizeof(afDepth));
  CTR_bMvpDirty = FALSE;
  return CTR_mtxMvp;
}

static void CTR_UploadMatrices(void)
{
  /* SAM3DS B46 (patch 53, FPS item 2): skip a uniform upload whose
   * value already sits in citro3d's uniform store. Every draw used
   * to re-upload both matrices (8 vec4 writes + dirty flags + GPU
   * command words) though most consecutive draws share them. The
   * comparison is against C3D_FVUnif itself -- the store the next
   * draw flushes from -- so any other writer (bottom UI, clears)
   * is accounted for automatically. */
  const C3D_Mtx &mtxMvp = CTR_DeriveMvp();
  if( memcmp( &C3D_FVUnif[GPU_VERTEX_SHADER][CTR_iLocMVP], mtxMvp.r, sizeof(mtxMvp.r))!=0) {
    C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocMVP, &mtxMvp);
  }

  // Texture matrix for unit 0 (identity when the engine never set one).
  if (CTR_bTexMatrixDirty) {
    CTR_MtxToC3D(&CTR_mtxTexUnit0,CTR_afTexMtx[0]);
    CTR_bTexMatrixDirty=FALSE;
  }
  if( memcmp( &C3D_FVUnif[GPU_VERTEX_SHADER][CTR_iLocTexMtx], CTR_mtxTexUnit0.r, sizeof(CTR_mtxTexUnit0.r))!=0) {
    C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocTexMtx, &CTR_mtxTexUnit0);
  }

  // patch 15 UNIFLOG (Build 9): for the first 8 uploads, read the MVP
  // back out of citro3d's own uniform store (C3D_FVUnif -- what the
  // library will flush to the GPU at the next draw) and log its four
  // rows via NAMED FVec fields as milli-integers. This is the exact
  // counterpart of CLIPLOG's CPU-side fold for the same draw: if the
  // two disagree, the uniform WRITE path (location / store / flush)
  // is broken; if they agree and the screen is still wrong, the fault
  // is downstream of the uniforms. C3D_FVec stores components reversed
  // in memory (w,z,y,x) -- named-field access is the only safe read,
  // the same rule CTR_MtxToC3D writes by.
  static INDEX ctUnifLog = 0;
  if( ctUnifLog<8) {
    ctUnifLog++;
    const C3D_FVec *pvMVP = &C3D_FVUnif[GPU_VERTEX_SHADER][CTR_iLocMVP];
    CPrintF( TRANS("SAM3DS B21 UNIFLOG mvp[0]=(%d,%d,%d,%d) mvp[1]=(%d,%d,%d,%d) mvp[2]=(%d,%d,%d,%d) mvp[3]=(%d,%d,%d,%d) (milli)\n"),
             (int)(pvMVP[0].x*1000), (int)(pvMVP[0].y*1000), (int)(pvMVP[0].z*1000), (int)(pvMVP[0].w*1000),
             (int)(pvMVP[1].x*1000), (int)(pvMVP[1].y*1000), (int)(pvMVP[1].z*1000), (int)(pvMVP[1].w*1000),
             (int)(pvMVP[2].x*1000), (int)(pvMVP[2].y*1000), (int)(pvMVP[2].z*1000), (int)(pvMVP[2].w*1000),
             (int)(pvMVP[3].x*1000), (int)(pvMVP[3].y*1000), (int)(pvMVP[3].z*1000), (int)(pvMVP[3].w*1000));
    // patch 16 (Build 10): the same read-back for the texture matrix.
    // Build 10's fix (identity default, crash-analysis-build9.md) is
    // proven on hardware iff these rows read as the identity matrix
    // (1000 on the diagonal) for the menu's draws -- through Build 9
    // this store held the ZERO matrix for every draw.
    const C3D_FVec *pvTM = &C3D_FVUnif[GPU_VERTEX_SHADER][CTR_iLocTexMtx];
    CPrintF( TRANS("SAM3DS B21 TEXMTXLOG texmtx[0]=(%d,%d,%d,%d) texmtx[1]=(%d,%d,%d,%d) texmtx[2]=(%d,%d,%d,%d) texmtx[3]=(%d,%d,%d,%d) (milli)\n"),
             (int)(pvTM[0].x*1000), (int)(pvTM[0].y*1000), (int)(pvTM[0].z*1000), (int)(pvTM[0].w*1000),
             (int)(pvTM[1].x*1000), (int)(pvTM[1].y*1000), (int)(pvTM[1].z*1000), (int)(pvTM[1].w*1000),
             (int)(pvTM[2].x*1000), (int)(pvTM[2].y*1000), (int)(pvTM[2].z*1000), (int)(pvTM[2].w*1000),
             (int)(pvTM[3].x*1000), (int)(pvTM[3].y*1000), (int)(pvTM[3].z*1000), (int)(pvTM[3].w*1000));
  }
}

/* ------------------------------------------------------------------ */
/* state functions (mirror the OGL backend's cache behaviour; the      */
/* actual citro3d state is emitted at draw time from these globals)    */
/* ------------------------------------------------------------------ */

static void ctr_EnableDepthWrite(void)
{
  if( GFX_bDepthWrite) return;
  GFX_bDepthWrite = TRUE;
}
static void ctr_DisableDepthWrite(void)
{
  if( !GFX_bDepthWrite) return;
  GFX_bDepthWrite = FALSE;
}
static void ctr_EnableDepthBias(void)  { CTR_bDepthBias = TRUE;  }  // recorded only
static void ctr_DisableDepthBias(void) { CTR_bDepthBias = FALSE; }  // recorded only
static void ctr_EnableDepthTest(void)
{
  if( GFX_bDepthTest) return;
  GFX_bDepthTest = TRUE;
}
static void ctr_DisableDepthTest(void)
{
  if( !GFX_bDepthTest) return;
  GFX_bDepthTest = FALSE;
}
static void ctr_EnableAlphaTest(void)
{
  if( GFX_bAlphaTest) return;
  GFX_bAlphaTest = TRUE;
}
static void ctr_DisableAlphaTest(void)
{
  if( !GFX_bAlphaTest) return;
  GFX_bAlphaTest = FALSE;
}
static void ctr_EnableBlend(void)
{
  if( GFX_bBlending) return;
  GFX_bBlending = TRUE;
}
static void ctr_DisableBlend(void)
{
  if( !GFX_bBlending) return;
  GFX_bBlending = FALSE;
}
static void ctr_EnableDither(void)
{
  if( GFX_bDithering) return;
  GFX_bDithering = TRUE;
}
static void ctr_DisableDither(void)
{
  if( !GFX_bDithering) return;
  GFX_bDithering = FALSE;
}
static void ctr_EnableTexture(void)
{
  if( GFX_abTexture[GFX_iActiveTexUnit]) return;
  GFX_abTexture[GFX_iActiveTexUnit] = TRUE;
}
static void ctr_DisableTexture(void)
{
  if( !GFX_abTexture[GFX_iActiveTexUnit]) return;
  GFX_abTexture[GFX_iActiveTexUnit] = FALSE;
}
static void ctr_EnableClipping(void)
{
  if( GFX_bClipping) return;
  GFX_bClipping = TRUE;
}
static void ctr_DisableClipping(void)
{
  if( !GFX_bClipping) return;
  GFX_bClipping = FALSE;
}
static void ctr_EnableClipPlane(void)
{
  if( GFX_bClipPlane) return;
  GFX_bClipPlane = TRUE;   // plane itself recorded in ctr_ClipPlane; not emitted
}
static void ctr_DisableClipPlane(void)
{
  if( !GFX_bClipPlane) return;
  GFX_bClipPlane = FALSE;
}
static void ctr_EnableTruform(void)
{
  // no tessellation on PICA for this backend; state only
  GFX_bTruform = TRUE;
}
static void ctr_DisableTruform(void)
{
  GFX_bTruform = FALSE;
}

static void ctr_BlendFunc( GfxBlend eSrc, GfxBlend eDst)
{
  if( eSrc==GFX_eBlendSrc && eDst==GFX_eBlendDst && gap_bOptimizeStateChanges) return;
  GFX_eBlendSrc = eSrc;
  GFX_eBlendDst = eDst;
}

static void ctr_DepthFunc( GfxComp eFunc)
{
  if( eFunc==GFX_eDepthFunc && gap_bOptimizeStateChanges) return;
  GFX_eDepthFunc = eFunc;
}

static void ctr_DepthRange( FLOAT fMin, FLOAT fMax)
{
  if( GFX_fMinDepthRange==fMin && GFX_fMaxDepthRange==fMax && gap_bOptimizeStateChanges) return;
  GFX_fMinDepthRange = fMin;
  GFX_fMaxDepthRange = fMax;
}

static void ctr_SetColorMask( ULONG ulColorMask)
{
  _ulCurrentColorMask = ulColorMask;   // emitted at draw time
}

static void ctr_CullFace( GfxFace eFace)
{
  if( eFace==GFX_eCullFace && gap_bOptimizeStateChanges) return;
  GFX_eCullFace = eFace;
}

static void ctr_FrontFace( GfxFace eFace)
{
  const BOOL bCCW = (eFace==GFX_CCW);
  if( bCCW==GFX_bFrontFace && gap_bOptimizeStateChanges) return;
  GFX_bFrontFace = bCCW;
}

static void ctr_ClipPlane( const DOUBLE *pdPlane)
{
  if( pdPlane!=NULL) memcpy( CTR_adClipPlane, pdPlane, sizeof(CTR_adClipPlane));
  // recorded only: PICA200 has no user clip planes (disposition in design doc)
}

static void ctr_PolygonMode( GfxPolyMode ePolyMode)
{
  CTR_ePolyMode = ePolyMode;   // LINE/POINT degrade to FILL for now (design doc)
}

/* ------------------------------------------------------------------ */
/* matrices                                                            */
/* ------------------------------------------------------------------ */

/* SAM3DS B39: projection-kind flag for the HUD2D census --
 * TRUE while the ortho (2D) projection is the last one set. */
static BOOL CTR_bProjOrtho = FALSE;

static void ctr_SetOrtho( const FLOAT fLeft, const FLOAT fRight, const FLOAT fTop,
                          const FLOAT fBottom, const FLOAT fNear, const FLOAT fFar,
                          const BOOL bSubPixelAdjust)
{
  CTR_bProjOrtho = TRUE;
  (void)bSubPixelAdjust;   // the OGL backend ignores it too
  // cached? (same GFX_fLast* convention as ogl_SetOrtho)
  if( GFX_fLastL==fLeft  && GFX_fLastT==fTop    && GFX_fLastN==fNear
   && GFX_fLastR==fRight && GFX_fLastB==fBottom && GFX_fLastF==fFar && gap_bOptimizeStateChanges) return;
  GFX_fLastL = fLeft;   GFX_fLastT = fTop;     GFX_fLastN = fNear;
  GFX_fLastR = fRight;  GFX_fLastB = fBottom;  GFX_fLastF = fFar;

  // glOrtho(fLeft, fRight, fBottom, fTop, fNear, fFar), row-major math
  const FLOAT fSx =  2.0f/(fRight-fLeft);
  const FLOAT fSy =  2.0f/(fTop-fBottom);
  const FLOAT fSz = -2.0f/(fFar-fNear);
  CTR_MtxIdentity( CTR_afProj);
  CTR_afProj[0]  = fSx;  CTR_afProj[3]  = -(fRight+fLeft)/(fRight-fLeft);
  CTR_afProj[5]  = fSy;  CTR_afProj[7]  = -(fTop+fBottom)/(fTop-fBottom);
  CTR_afProj[10] = fSz;  CTR_afProj[11] = -(fFar+fNear)/(fFar-fNear);
  CTR_bProjSet = TRUE;
  CTR_bMvpDirty = TRUE;
}

static void ctr_SetFrustum( const FLOAT fLeft, const FLOAT fRight,
                            const FLOAT fTop,  const FLOAT fBottom,
                            const FLOAT fNear, const FLOAT fFar)
{
  CTR_bProjOrtho = FALSE;
  // cached? (frustum stores negated values -- the tree's convention)
  if( GFX_fLastL==-fLeft  && GFX_fLastT==-fTop    && GFX_fLastN==-fNear
   && GFX_fLastR==-fRight && GFX_fLastB==-fBottom && GFX_fLastF==-fFar && gap_bOptimizeStateChanges) return;
  GFX_fLastL = -fLeft;   GFX_fLastT = -fTop;     GFX_fLastN = -fNear;
  GFX_fLastR = -fRight;  GFX_fLastB = -fBottom;  GFX_fLastF = -fFar;

  // glFrustum(fLeft, fRight, fBottom, fTop, fNear, fFar), row-major math
  const FLOAT fA = (fRight+fLeft)/(fRight-fLeft);
  const FLOAT fB = (fTop+fBottom)/(fTop-fBottom);
  const FLOAT fC = -(fFar+fNear)/(fFar-fNear);
  const FLOAT fD = -2.0f*fFar*fNear/(fFar-fNear);
  memset( CTR_afProj, 0, sizeof(CTR_afProj));
  CTR_afProj[0]  = 2.0f*fNear/(fRight-fLeft);
  CTR_afProj[2]  = fA;
  CTR_afProj[5]  = 2.0f*fNear/(fTop-fBottom);
  CTR_afProj[6]  = fB;
  CTR_afProj[10] = fC;
  CTR_afProj[11] = fD;
  CTR_afProj[14] = -1.0f;
  CTR_bProjSet = TRUE;
  CTR_bMvpDirty = TRUE;

  // patch 17 (lane B, marker d3): one-shot frustum numbers for the
  // first perspective setups, so the log proves the frustum the world
  // path actually runs with (fC/fD are the GL z row; the depth fold in
  // CTR_UploadMatrices composes on top of these).
  static INDEX ctFrustumLog = 0;
  if( ctFrustumLog<4) {
    ctFrustumLog++;
    CPrintF( TRANS("SAM3DS B21 FRUSTUM fA=%d fB=%d fC=%d fD=%d near=%d far=%d (milli)\n"),
             (int)(fA*1000), (int)(fB*1000), (int)(fC*1000), (int)(fD*1000),
             (int)(fNear*1000), (int)(fFar*1000));
  }
}

static void ctr_SetViewMatrix( const FLOAT *pfMatrix)
{
  // cached? (only identity matrix) -- mirrors ogl_SetViewMatrix
  if( pfMatrix==NULL && GFX_bViewMatrix==NONE && gap_bOptimizeStateChanges) return;
  GFX_bViewMatrix = (pfMatrix!=NULL);
  if( pfMatrix!=NULL) CTR_MtxFromGL( CTR_afView, pfMatrix);
  else CTR_MtxIdentity( CTR_afView);
  CTR_bMvpDirty = TRUE;
}

static void ctr_SetTextureMatrix( const FLOAT *pfMatrix)
{
  if( pfMatrix!=NULL) CTR_MtxFromGL( CTR_afTexMtx[GFX_iActiveTexUnit], pfMatrix);
  else CTR_MtxIdentity( CTR_afTexMtx[GFX_iActiveTexUnit]);
  if (GFX_iActiveTexUnit==0) CTR_bTexMatrixDirty=TRUE;
}


/* ------------------------------------------------------------------ */
/* SAM3DS B39 diagnostics: WRAPAB + HUDAB marker gates (inert -- one   */
/* fopen per process -- without their marker files).                   */
/*                                                                     */
/* WRAPAB (sdmc:/sam3ds/wrapab.txt): B38 convicted the brush wrap BY   */
/* BRACKET (patch 45, Defect 2): world draws stage UVs spanning        */
/* +/-170 texture units, legitimate only under REPEAT, while VISCHK    */
/* proves the same full-size textures pixel-correct at [0,1]. WRAPAB   */
/* logs every ctr_SetTextureWrapping transition per unit (below) and, */
/* in MimicTexParams_CTR, brush-like binds with _tpGlobal vs           */
/* td_tpLocal vs the C3D_Tex object's OWN wrap decoded from tex.param */
/* -- then FORCES GPU_REPEAT on the bound object at every bind (the   */
/* one-line A/B specified by the B38 lane). The force deliberately     */
/* leaves td_tpLocal bookkeeping as the engine produced it, so the     */
/* log shows the un-forced state, not the A/B's.                       */
/*                                                                     */
/* HUDAB (sdmc:/sam3ds/hudab.txt): the HUD green blocks are [0,1]-UV   */
/* 2D draws; wrap cannot explain them. HUDAB censuses in-game binds    */
/* and uploads of small textures and checksums the M5 deferred         */
/* uploads' mip-tail source bytes at deferral vs completion (the       */
/* td_pulFrames use-after-free held since B38: a mismatch convicts     */
/* it with evidence instead of inference).                             */
/* ------------------------------------------------------------------ */
static BOOL CTR_bWrapABChecked = FALSE;
static BOOL CTR_bWrapABArmed = FALSE;
static BOOL CTR_bHudABChecked = FALSE;
static BOOL CTR_bHudABArmed = FALSE;

static BOOL CTR_WrapABMarkerPresent(void)
{
  if( CTR_bWrapABChecked) return CTR_bWrapABArmed;
  CTR_bWrapABChecked = TRUE;
  FILE *pf = fopen( "sdmc:/sam3ds/wrapab.txt", "rb");
  if( pf!=NULL) { fclose( pf); CTR_bWrapABArmed = TRUE; }
  return CTR_bWrapABArmed;
}

static BOOL CTR_HudABMarkerPresent(void)
{
  if( CTR_bHudABChecked) return CTR_bHudABArmed;
  CTR_bHudABChecked = TRUE;
  FILE *pf = fopen( "sdmc:/sam3ds/hudab.txt", "rb");
  if( pf!=NULL) { fclose( pf); CTR_bHudABArmed = TRUE; }
  return CTR_bHudABArmed;
}

/* SAM3DS B40: extern seams for the engine-side censuses. SHDCHK
 * (DrawPort_RenderScene.cpp) gates on the hudab marker through
 * the first; the SHDCENS emit-time census (patch 47) arms on
 * its own marker through the second. */
BOOL CTR_HudABMarkerPresentExt(void) { return CTR_HudABMarkerPresent(); }

static BOOL CTR_bShdCensChecked = FALSE;
static BOOL CTR_bShdCensArmed = FALSE;
static BOOL CTR_ShdCensMarkerPresent(void)
{
  if( CTR_bShdCensChecked) return CTR_bShdCensArmed;
  CTR_bShdCensChecked = TRUE;
  FILE *pf = fopen( "sdmc:/sam3ds/shdcens.txt", "rb");
  if( pf!=NULL) { fclose( pf); CTR_bShdCensArmed = TRUE; }
  return CTR_bShdCensArmed;
}
BOOL CTR_ShdCensMarkerPresentExt(void) { return CTR_ShdCensMarkerPresent(); }

/* WRAPSET transition log state (per texture unit) */
static INDEX CTR_aiWrapSetLastU[4] = { -1, -1, -1, -1 };
static INDEX CTR_aiWrapSetLastV[4] = { -1, -1, -1, -1 };
static INDEX CTR_ctWrapSetPrints = 0;

/* ------------------------------------------------------------------ */
/* texture wrapping / modulation (pointer functions; the texture      */
/* table itself is further down)                                       */
/* ------------------------------------------------------------------ */

static void ctr_SetTextureWrapping( enum GfxWrap eWrapU, enum GfxWrap eWrapV)
{
  // SAM3DS B39 WRAPAB: log transitions of the global wrap state
  if( CTR_WrapABMarkerPresent()) {
    const INDEX iUnit = GFX_iActiveTexUnit;
    if( iUnit>=0 && iUnit<4
        && (CTR_aiWrapSetLastU[iUnit]!=(INDEX)eWrapU
         || CTR_aiWrapSetLastV[iUnit]!=(INDEX)eWrapV)) {
      CTR_aiWrapSetLastU[iUnit] = (INDEX)eWrapU;
      CTR_aiWrapSetLastV[iUnit] = (INDEX)eWrapV;
      if( CTR_ctWrapSetPrints<300) {
        CTR_ctWrapSetPrints++;
        CPrintF( TRANS("SAM3DS B39 WRAPSET unit=%d U=%d V=%d\n"),
                 (int)iUnit, (int)eWrapU, (int)eWrapV);
      }
    }
  }
  _tpGlobal[GFX_iActiveTexUnit].tp_eWrapU = eWrapU;
  _tpGlobal[GFX_iActiveTexUnit].tp_eWrapV = eWrapV;
}

static void ctr_SetTextureModulation( INDEX iScale)
{
  GFX_iTexModulation[GFX_iActiveTexUnit] = iScale;
}

/* ------------------------------------------------------------------ */
/* vertex arrays                                                       */
/* ------------------------------------------------------------------ */

static BOOL CTR_bTexArrSet[GFX_MAXTEXUNITS] = { FALSE, FALSE, FALSE, FALSE };
static BOOL CTR_bNorArrSet = FALSE;

static void ctr_SetVertexArray( GFXVertex4 *pvtx, INDEX ctVtx)
{
  GFX_ctVertices = ctVtx;
  CTR_pvtxArray = pvtx;
  // mirrors ogl_SetVertexArray: texcoord/color/normal arrays are
  // disabled until re-set
  for( INDEX iUnit=0; iUnit<GFX_MAXTEXUNITS; iUnit++) CTR_bTexArrSet[iUnit] = FALSE;
  CTR_bNorArrSet = FALSE;
  GFX_bColorArray = FALSE;
}

static void ctr_SetNormalArray( GFXNormal *pnor)
{
  CTR_pnorArray = pnor;      // accepted; the shader does not consume
  CTR_bNorArrSet = TRUE;     // normals (SE1 lights on the CPU)
}

static void ctr_SetTexCoordArray( GFXTexCoord *ptex, BOOL b4)
{
  CTR_aptexArray[GFX_iActiveTexUnit] = ptex;
  CTR_abTex4[GFX_iActiveTexUnit] = b4;
  CTR_bTexArrSet[GFX_iActiveTexUnit] = TRUE;
}

static void ctr_EnableColorArray(void)
{
  if( GFX_bColorArray && gap_bOptimizeStateChanges) return;
  GFX_bColorArray = TRUE;
}
static void ctr_DisableColorArray(void)
{
  if( !GFX_bColorArray && gap_bOptimizeStateChanges) return;
  GFX_bColorArray = FALSE;
}

static void ctr_SetColorArray( GFXColor *pcol)
{
  ctr_EnableColorArray();
  CTR_pcolArray = pcol;
}

static void ctr_SetConstantColor( COLOR col)
{
  ctr_DisableColorArray();
  const GFXColor gfxcol(col);
  CTR_afConstColor[0] = gfxcol.ub.r/255.0f;
  CTR_afConstColor[1] = gfxcol.ub.g/255.0f;
  CTR_afConstColor[2] = gfxcol.ub.b/255.0f;
  CTR_afConstColor[3] = gfxcol.ub.a/255.0f;
}

// A constant from the scene pipeline replaces a uniform array. Match
// the array shader input's multiply exactly, not the other API's divide.
void CTR_SetSceneConstantColor(COLOR col)
{
  ctr_DisableColorArray();
  const GFXColor c(col);
  const FLOAT scale=1.0f/255.0f;
  CTR_afConstColor[0]=c.ub.r*scale;
  CTR_afConstColor[1]=c.ub.g*scale;
  CTR_afConstColor[2]=c.ub.b*scale;
  CTR_afConstColor[3]=c.ub.a*scale;
}

static void ctr_Finish(void)
{
  // glFinish waits for the GPU; citro3d's frame sync is the equivalent
  // (this citro3d exposes no bare flush call).
  // SAM3DS B36 (patch 43, W1): GAT note -- this is a FULL GPU
  // completion wait on the engine thread, the same wait class
  // the M2 falsifier prices at frame begin. It is registered
  // here for the next GAT refactor (a bounded variant like
  // CTR_StageSyncBounded) rather than changed blind: its
  // callers (screenshot/readback paths) genuinely need the
  // completed frame, and no park has ever been charged to this
  // site. Do not "fix" it without a falsifier reading.
  if( CTR_bC3DInit) C3D_FrameSync();
}

static void ctr_LockArrays(void)
{
  // no-op: staging copies the arrays at draw time, so there is nothing
  // to lock (and _bCVAReallyLocked stays FALSE, keeping gfxUnlockArrays
  // a no-op as well).
}

/* ------------------------------------------------------------------ */
/* vertex staging ring (linear memory; rewound at frame begin)         */
/* ------------------------------------------------------------------ */

struct CTRVtx {
  FLOAT x, y, z;        // position
  FLOAT s, t, r, q;     // texcoord (expanded to 4 floats)
  FLOAT cr, cg, cb, ca; // colour (expanded to floats)
};

static UBYTE *CTR_pubStage = NULL;
static size_t CTR_slStageSize = 0;
static size_t CTR_slStageOff = 0;
static BOOL   CTR_bStageWarned = FALSE;
#include <Engine/Base/ErrorReporting.h>
#include <stdint.h>
// Bounds for contiguous staging cache maintenance.
struct StageFlushRange4 {
  uintptr_t first=0, last=0;
  bool Add(uintptr_t origin, uintptr_t size, uintptr_t lo, uintptr_t hi,
           uintptr_t budget) {
    if (!origin || lo<origin || hi<=lo || hi-origin>size) return false;
    if ((last && lo<last) || hi-(first ? first : lo)>budget) return false;
    if (!first) first=lo;
    last=hi;
    return true;
  }
  bool Pending() const { return last!=0; }
  uintptr_t Size() const { return last-first; }
  void Clear() { first=last=0; }
};

// Flush CPU staging writes before Citro3D hands each command list
// to GX. The frame/rewind fences still own ring lifetime. The
// batching cap is one MiB, within the preallocated staging ring.
static bool stageBatch=true, stageModeKnown=false, stageCoherencyFailed=false;
static StageFlushRange4 stagePending;
static void *stageOwner=nullptr;
static unsigned stageDraws=0, stageFlushes=0, stageBatched=0;
static unsigned stageResets=0, stageFallback=0;
static u64 stageBytes=0;

static void CTR_StageCoherencyError(const char *reason, Result r)
{
  // Do not recurse through shutdown on an uncleareable range, or
  // let a returned FatalError dispatch stale vertex/index data.
  stageCoherencyFailed=true;
  stagePending.Clear();
  FatalError("Stage cache maintenance failed (%s): %08x",reason,(unsigned)r);
}

static void CTR_StageFlush(u32 lo,u32 hi)
{
  if (hi<=lo || stageCoherencyFailed) return;
  Result r=svcFlushProcessDataCache(CUR_PROCESS_HANDLE,lo,hi-lo);
  if (R_FAILED(r)) {
    ++stageFallback;
    r=GSPGPU_FlushDataCache((void*)lo,hi-lo);
    if (R_FAILED(r)) { CTR_StageCoherencyError("cache flush",r); return; }
  }
  ++stageFlushes;
  stageBytes+=hi-lo;
}

static void CTR_StageFlushPending()
{
  if (!stagePending.Pending()) return;
  const u32 lo=(u32)stagePending.first,hi=(u32)stagePending.last;
  stagePending.Clear();
  CTR_StageFlush(lo,hi);
  ++stageBatched;
}

extern "C" Result __real_GX_ProcessCommandList(u32*,u32,u8);
extern "C" Result __wrap_GX_ProcessCommandList(u32* cmd,u32 size,u8 flags)
{
  if (stagePending.Pending()) {
    if (stageOwner!=getThreadLocalStorage()) {
      CTR_StageCoherencyError("foreign command-list owner",0);
      return -1;
    }
    CTR_StageFlushPending();
  }
  if (stageCoherencyFailed) return -1;
  return __real_GX_ProcessCommandList(cmd,size,flags);
}

static void CTR_StageQueue(u32 lo,u32 hi)
{
  constexpr uintptr_t budget=1024*1024;
  if (stageCoherencyFailed) return;
  void *const owner=getThreadLocalStorage();
  if (stageOwner!=owner) {
    if (stagePending.Pending()) {
      CTR_StageCoherencyError("foreign staging writer",0);
      return;
    }
    stageOwner=owner;
  }
  if (stagePending.Add((uintptr_t)CTR_pubStage,CTR_slStageSize,lo,hi,budget)) return;
  // Preserve the legacy immediate path for exceptional layouts.
  CTR_StageFlushPending();
  if (!stagePending.Add((uintptr_t)CTR_pubStage,CTR_slStageSize,lo,hi,budget))
    CTR_StageFlush(lo,hi);
}

// patch 17: rewind telemetry state (the note function is defined
// after CTR_StageAlloc)
static INDEX  CTR_ctStageRewinds = 0;
static size_t CTR_slStageTotal = 0;
static void CTR_StageNoteRewind(void);

/* Build 19 (lane lock; hardware-verdict-build18.md Q4): the rewind
 * path's C3D_FrameSync() was the session's only unbounded wait and
 * the convicted parking spot of Build 18's hard lock.
 * CTR_StageSyncBounded() replaced it at BOTH rewind call sites
 * with a bounded poll of citro3d's vblank frame counters.
 *
 * SAM3DS B25 (patch 32, class 78 round 2 -- the cross-port audit):
 * that poll waited on the WRONG CONDITION, and the audit convicted
 * it. citro3d's frame counters are bumped by the VBlank0/VBlank1
 * GSP callbacks and by nothing else (renderqueue.c, installed
 * source): a counter change proves a display refresh ticked. It
 * proves NOTHING about GPU execution of the command lists that
 * fetch vertex bytes from this ring (BufInfo_Add hands the GPU the
 * ring's own addresses; the fetch happens when the list EXECUTES,
 * arbitrarily later -- the exact lifetime fact the JK audit
 * convicted in Jedi Knight's layer, cheatsheet-quake3ds-audit.md).
 * A mid-frame rewind therefore reused ring memory that (a) pending,
 * not-yet-submitted cmdbuf commands already pointed at, and (b)
 * FrameSplit-submitted in-flight lists had not finished fetching
 * -- the JK staging-lifetime class, entered through the rewind
 * door instead of the per-draw door. The frame-begin rewind is NOT
 * in this class: C3D_FrameBegin pairs its vblank sync with
 * gxCmdQueueWait(-1) (renderqueue.c C3Di_WaitAndClearQueue), a
 * true queue drain, before CTR_ResetStaging may run. Full audit
 * table: phase2/patches/32-build25.md.
 *
 * The B25 fence (CTR_StageSyncBounded, same name/call sites):
 *   1. C3D_FrameSplit(0) submits every pending cmdbuf command --
 *      after this, ALL lists that can reference the ring are in
 *      the GX queue (a split is a no-op when nothing is pending).
 *   2. gxCmdQueueWait(queue, 500 ms) -- libctru's own bounded
 *      queue-drain wait (gxqueue.c: waits while the queue is
 *      running; entries complete on the GPU's command-finish
 *      interrupts). TRUE = every submitted list has EXECUTED:
 *      the rewind is proven safe.
 *   3. On timeout the rewind is FORCED: the B24 recovery (force
 *      frame cycle) runs, the rewind proceeds as B24's always
 *      did, and the event is counted and logged as forced --
 *      never worse than B24, and the log now separates fenced
 *      rewinds from forced ones.
 * The 500 ms budget is unchanged from B19/B24. */
static INDEX  CTR_ctStageSyncs = 0;        // rewind fences entered (lifetime)
static INDEX  CTR_ctStageSyncTimeouts = 0; // fences that hit the deadline
static INDEX  CTR_ctStageFences = 0;       // fences that proved GPU completion
static INDEX  CTR_ctStageFenceForced = 0;  // rewinds that proceeded unfenced
static ULONG  CTR_ulStageSyncLastMs = 0;   // duration of the last fence, ms
static BOOL   CTR_bStageSyncInFlight = FALSE; // TRUE while a fence is waiting
static u64    CTR_ullStageSyncEnterTick = 0;  // svcGetSystemTick() at last fence entry
#define CTR_RING_SYNC_TIMEOUT_MS 500

/* The citro3d context's GX command queue is its FIRST member --
 * the same direct read Gfx_CTR.cpp's CTR_GxQueueDepth performs
 * (measured on the shipped B23 ELF). -1/-1 while the context's
 * queue entries pointer is NULL (citro3d not up). */
extern gxCmdQueue_s __C3D_Context;
static void CTR_RingQueueDepth( int *piNum, int *piMax)
{
  if( __C3D_Context.entries==NULL) { *piNum = -1; *piMax = -1; return; }
  *piNum = (int)__C3D_Context.numEntries;
  *piMax = (int)__C3D_Context.maxEntries;
}

static void CTR_StageSyncBounded(void)
{
  Sam3DSWitnessStamp( SAM3DS_WP_FENCE_IN);   // SAM3DS B31: witness
  // SAM3DS B26 (patch 33, verdict build25 section 9.1(b)): poll
  // the watchdog from the fence ENTRY -- this function provably
  // executes inside flood tails (three enters printed in B25's),
  // so a stall episode OPEN can be written from here even when
  // the budget-check poll's OPEN is lost with the tail. Runs
  // BEFORE the wait below; same thresholds, shared episode state.
  CTR_WatchdogFenceEntry();
  CTR_ctStageSyncs++;
  const INDEX ctSync = CTR_ctStageSyncs;
  // cmdbuf fill, read exactly as CTR_GxBudgetCheck reads it
  // (Gfx_CTR.cpp): gpuCmdBufOffset/gpuCmdBufSize are libctru's
  // public globals (3ds/gpu/gpu.h, pulled in via Gfx_CTR.h's
  // <3ds.h>). -1 when no command buffer is currently bound.
  const SLONG slCmdOff  = (gpuCmdBufSize>0) ? (SLONG)gpuCmdBufOffset : -1;
  const SLONG slCmdSize = (gpuCmdBufSize>0) ? (SLONG)gpuCmdBufSize   : -1;
  int iGxNum, iGxMax;
  CTR_RingQueueDepth( &iGxNum, &iGxMax);
  // (1) PRE-FENCE ENTRY MARKER (throttled like the rewind note:
  // first 8 + every 64th). A frozen log tail shows "RINGFENCE #N
  // enter" with no rewind line after it -- the waiter is named in
  // the log instead of inferred from its absence.
  if( ctSync<=8 || (ctSync % 64)==0) {
    CPrintF( TRANS("SAM3DS B25 RINGFENCE #%d enter t=%d off=%d total=%d rewinds=%d cmdbuf=%d/%d gxq=%d/%d\n"),
             (int)ctSync, (int)osGetTime(),
             (int)CTR_slStageOff, (int)CTR_slStageTotal,
             (int)CTR_ctStageRewinds, (int)slCmdOff, (int)slCmdSize,
             iGxNum, iGxMax);
  }
  CTR_bStageSyncInFlight = TRUE;
  CTR_ullStageSyncEnterTick = svcGetSystemTick();
  const u64 ullStart = CTR_ullStageSyncEnterTick;
  // (2) THE FENCE: submit everything pending, then wait for the
  // queue to drain. Skipped only when the queue doesn't exist yet
  // (nothing submitted can reference the ring then either).
  BOOL bFenced = TRUE;
  if( __C3D_Context.entries!=NULL) {
    if( CTR_bInFrame) C3D_FrameSplit( 0);
    bFenced = gxCmdQueueWait( &__C3D_Context,
      (s64)(SYSCLOCK_ARM11/1000) * CTR_RING_SYNC_TIMEOUT_MS);
  }
  CTR_ulStageSyncLastMs =
    (ULONG)(((svcGetSystemTick()-ullStart)*1000ULL)/SYSCLOCK_ARM11);
  CTR_bStageSyncInFlight = FALSE;
  if( bFenced) {
    CTR_ctStageFences++;
    CTR_FrameEventNote( CTR_FEVT_STAGEFENCE, 1,
                        (INDEX)CTR_ulStageSyncLastMs);
    Sam3DSWitnessStamp( SAM3DS_WP_FENCE_OUT);   // SAM3DS B31: witness
    return;
  }
  // (3) TIMEOUT: name it loudly, then recover with the frame cycle
  // the codebase already trusts -- CTR_GxBudgetCheck's force
  // FrameEnd+Begin pattern (Gfx_CTR.cpp). The rewind proceeds
  // unfenced, exactly as every B24 rewind did; the forced count
  // and this line are what B24 could not say. No recursion risk:
  // neither FrameEnd nor Begin/ResetStaging allocates from the
  // ring.
  CTR_ctStageSyncTimeouts++;
  CTR_ctStageFenceForced++;
  CTR_RingQueueDepth( &iGxNum, &iGxMax);
  CPrintF( TRANS("SAM3DS B25 RINGFENCE TIMEOUT #%d t=%d after %dms off=%d total=%d rewinds=%d cmdbuf=%d/%d gxq=%d/%d forced=%d -- forcing frame cycle, rewind UNFENCED\n"),
           (int)ctSync, (int)osGetTime(), (int)CTR_ulStageSyncLastMs,
           (int)CTR_slStageOff, (int)CTR_slStageTotal,
           (int)CTR_ctStageRewinds, (int)slCmdOff, (int)slCmdSize,
           iGxNum, iGxMax, (int)CTR_ctStageFenceForced);
  CTR_FrameEventNote( CTR_FEVT_STAGEFENCE, 0,
                      (INDEX)CTR_ulStageSyncLastMs);
  if( CTR_bInFrame) {
    C3D_FrameEnd( 0);
    CTR_bInFrame = FALSE;
    // Build 19 (convergence hardening, flagged in lane-lock-notes.md):
    // the re-open goes through the NONBLOCK variant, NOT
    // CTR_BeginFrame() -- CTR_OpenFrame's SYNCDRAW begin waits on
    // the queue this fence just failed to drain. If the NONBLOCK
    // begin fails the frame stays closed and the next engine
    // CTR_BeginFrame() re-opens it; the rewind proceeds either way
    // (ResetStaging already ran via FrameEnd's path / will run at
    // the next successful open).
    CTR_ReopenFrameNonBlock();
  }
  Sam3DSWitnessStamp( SAM3DS_WP_FENCE_OUT);   // SAM3DS B31: witness
}

/* Build 19 (lane lock): ring/sync state accessors for the heartbeat
 * (the heartbeat itself lives in CTR_EndFrame, Gfx_CTR.cpp --
 * convergence wires these in; exact declarations for Gfx_CTR.h are
 * in phase2/build19/lane-lock-notes.md). Plain getters, no side
 * effects, safe to call from any frame phase. */
INDEX CTR_StageRewindCount(void)     { return CTR_ctStageRewinds; }
size_t CTR_StageOffsetNow(void)      { return CTR_slStageOff; }
size_t CTR_StageTotalStaged(void)    { return CTR_slStageTotal; }
INDEX CTR_StageSyncCount(void)       { return CTR_ctStageSyncs; }
INDEX CTR_StageSyncTimeoutCount(void) { return CTR_ctStageSyncTimeouts; }
ULONG CTR_StageSyncLastMs(void)      { return CTR_ulStageSyncLastMs; }
BOOL  CTR_StageSyncInFlight(void)    { return CTR_bStageSyncInFlight; }
u64   CTR_StageSyncEnterTick(void)   { return CTR_ullStageSyncEnterTick; }
/* SAM3DS B25 (patch 32): fence outcome split (see the fence block
 * comment above CTR_StageSyncBounded). */
INDEX CTR_StageFenceCount(void)       { return CTR_ctStageFences; }
INDEX CTR_StageFenceForcedCount(void) { return CTR_ctStageFenceForced; }

#define CTR_STAGE_BYTES      (8*1024*1024)
#define CTR_STAGE_BYTES_MIN  (2*1024*1024)

/* SAM3DS B38 diagnostic BIGRING: with the marker file
 * sdmc:/sam3ds/bigring.txt present, the staging ring is allocated
 * as large as linear memory allows (64 MB, then 24 MB) instead of
 * 8 MB, so a heavy frame's draws never wrap the ring mid-frame.
 * A/B against the standard ring convicts or acquits the whole
 * mid-frame-rewind / staged-data-recycling family without any
 * queue waits (the per-draw drain variant of this test broke the
 * process on a libctru panic guard and is retired). The landed
 * size is printed once so a fallback cannot confound the run. */
static BOOL CTR_bBigRingChecked = FALSE;
static BOOL CTR_bBigRingArmed = FALSE;
static BOOL CTR_BigRingMarkerPresent(void)
{
  if( CTR_bBigRingChecked) return CTR_bBigRingArmed;
  CTR_bBigRingChecked = TRUE;
  FILE *pf = fopen( "sdmc:/sam3ds/bigring.txt", "rb");
  if( pf!=NULL) { fclose( pf); CTR_bBigRingArmed = TRUE; }
  return CTR_bBigRingArmed;
}

// Only valid inside this command stream between known foreign state writes.
// Keep textures out: a live texture's sampler/lifetime can change on the spot.
static u32 CTR_uEffectKey = ~0U;
static unsigned CTR_uTevMode = ~0U;
#ifndef SAM_TEXCACHE_MODE
#define SAM_TEXCACHE_MODE 0
#endif
static const C3D_Tex *CTR_pLastTexture0=nullptr;
static C3D_Tex CTR_lastTexture0;
#include "../OneWordGpu.h"
extern "C" void __real_GPUCMD_Add(u32,const u32*,u32);
extern "C" void __wrap_GPUCMD_Add(u32 header,const u32* params,u32 count)
{
   if(SamEmitOneGpuWord(gpuCmdBuf,gpuCmdBufSize,gpuCmdBufOffset,header,params,count))return;
   __real_GPUCMD_Add(header,params,count);
}

static size_t CTR_slBoundDrawPage=~size_t(0),CTR_slDrawPagePadding=0;
#ifndef SAM_PAGE_MODE
#define SAM_PAGE_MODE 0
#endif
static void CTR_ForeignTexBind(int unit,C3D_Tex *tex)
{
  if(unit==0)CTR_pLastTexture0=nullptr;
  C3D_TexBind(unit,tex);
}
#if SAM_TEXCACHE_MODE == 2
struct SamDSubmitRow {
  unsigned no,arm,draws,verts,idx,bound,skipped,words, bad;
  u64 first,stage,emit,submit,total;
};
static bool samDSubmitWindow=false,samDSubmitArm=false;
static unsigned samDSubmitAge=0;
static SamDSubmitRow samDSubmit={};
static u64 samDSubmitPrev=0;
void SamPoseLabStart(){samDSubmitWindow=true;samDSubmitAge=0;samDSubmitPrev=0;}
unsigned SamDrawBenchAge(){return samDSubmitAge;}
static void SamDrawBenchClose()
{
  if(!samDSubmitWindow)return;
  const unsigned frame=++samDSubmitAge;
  const auto now=svcGetSystemTick();
  if(frame>2 && frame<=480 && samDSubmit.draws) {
    const auto &r=samDSubmit;
    CPrintF("SAM3DS DB12 %u,%u,%u,%u,%u,%u,%u,%u,%u,%llu,%llu,%llu,%llu,%llu\n",
      frame-1,(unsigned)samDSubmitArm,r.draws,r.verts,r.idx,r.bound,r.skipped,r.words,r.bad,
      (unsigned long long)r.first,(unsigned long long)r.stage,(unsigned long long)r.emit,
      (unsigned long long)r.submit,(unsigned long long)(now-samDSubmitPrev));
  }
  samDSubmitPrev=now;samDSubmit={};
  samDSubmitArm=((0x6u>>((frame/24u)&3u))&1u)!=0;
}
#endif

void CTR_InvalidateDrawState(void)
{
  CTR_uEffectKey = ~0U;
  CTR_uTevMode = ~0U;
  CTR_pLastTexture0=nullptr;
  CTR_slBoundDrawPage=~size_t(0);
}

static void CTR_DrawVolumeFrameEnd(void);
void CTR_ResetStaging(void)
{
  if (stagePending.Pending()) {
    ++stageResets;
    CTR_StageFlushPending();
  }
  CTR_InvalidateDrawState(); // each successful citro3d frame begin/reopen
  CTR_DrawVolumeFrameEnd();   // SAM3DS B45: per-frame volume receipt
#if SAM_TEXCACHE_MODE == 2
  SamDrawBenchClose();
#endif
  CTR_slDrawPagePadding=0;
  CTR_slStageOff = 0;
}

static void *CTR_StageAlloc( size_t slBytes)
{
  if( CTR_pubStage==NULL) {
    const BOOL bBig = CTR_BigRingMarkerPresent();
    static const size_t aslBig[] = { 64*1024*1024, 24*1024*1024, CTR_STAGE_BYTES, 0 };
    static const size_t aslStd[] = { CTR_STAGE_BYTES, 0 };
    const size_t *pslTry = bBig ? aslBig : aslStd;
    for( INDEX iTry=0; pslTry[iTry]!=0 && CTR_pubStage==NULL; iTry++) {
      CTR_pubStage = (UBYTE*)linearAlloc( pslTry[iTry]);
      if( CTR_pubStage!=NULL) CTR_slStageSize = pslTry[iTry];
    }
    if( CTR_pubStage==NULL) {
      CTR_pubStage = (UBYTE*)linearAlloc( CTR_STAGE_BYTES_MIN);
      if( CTR_pubStage!=NULL) CTR_slStageSize = CTR_STAGE_BYTES_MIN;
    }
    if( CTR_pubStage!=NULL) {
      CPrintF( TRANS("SAM3DS B38 STAGE size=%d bigring=%d\n"),
               (int)CTR_slStageSize, (int)bBig);
    } else {
      if( !CTR_bStageWarned) {
        CTR_bStageWarned = TRUE;
        CPrintF( TRANS("SAM3DS CTR: vertex staging allocation failed!\n"));
      }
      return NULL;
    }
  }
  slBytes = (slBytes + 15) & ~size_t(15);
  if( CTR_slStageOff + slBytes > CTR_slStageSize) {
    // ring full mid-frame: sync with the GPU, then rewind (rare; the
    // menu never comes close -- see design doc). Build 19: the sync
    // is CTR_StageSyncBounded(), not the unbounded C3D_FrameSync()
    // that hard-locked Build 18 (hardware-verdict-build18.md Q4).
    CTR_StageSyncBounded();
    CTR_StageNoteRewind();
    CTR_slStageOff = 0;
    if( slBytes > CTR_slStageSize) return NULL;   // single draw too big
  }
  void *pv = CTR_pubStage + CTR_slStageOff;
  CTR_slStageOff += slBytes;
  CTR_slStageTotal += slBytes;
  return pv;
}

// patch 17 (Build 11, lane-b-level-audit.md SS2/SSd): rewind telemetry +
// combined-footprint reservation. A draw stages vertices THEN indices
// from this ring; if the INDEX alloc rewinds, it lands on the vertices
// staged microseconds earlier and the draw submits garbage (the world
// path's big batches make this a certainty, not a risk). Callers that
// stage a vertex+index pair reserve the COMBINED footprint first, so
// any rewind happens BEFORE the pair starts, never between its halves
// (the counters themselves are declared with the ring state above).
static void CTR_StageNoteRewind(void)
{
  CTR_slBoundDrawPage=~size_t(0);
  Sam3DSWitnessStamp( SAM3DS_WP_REWIND);   // SAM3DS B31: witness
  CTR_ctStageRewinds++;
  if( CTR_ctStageRewinds<=8 || (CTR_ctStageRewinds % 64)==0) {
    CPrintF( TRANS("SAM3DS B21 RING rewind #%d t=%d staged=%d total=%d\n"),
             (int)CTR_ctStageRewinds, (int)osGetTime(),
             (int)CTR_slStageOff, (int)CTR_slStageTotal);
  }
  // SAM3DS B25 (patch 32): every rewind joins the frame-event ring
  // (the note runs AFTER the fence above it in the callers, so the
  // ring shows fence-then-rewind order at a flood's tail).
  CTR_FrameEventNote( CTR_FEVT_RINGREWIND, (INDEX)CTR_slStageTotal, 0);
}

// make room for slBytes WITHOUT a rewind landing mid-sequence: if the
// combined footprint does not fit in the ring's remaining space, sync
// and rewind NOW (before the caller stages anything).
static void CTR_StageEnsure( size_t slBytes)
{
  if( CTR_pubStage==NULL) { (void)CTR_StageAlloc( 16); }  // force ring creation
  if( CTR_pubStage==NULL) return;
  slBytes = (slBytes + 15) & ~size_t(15);
  if( CTR_slStageOff + slBytes > CTR_slStageSize) {
    // Build 19: bounded sync, as in CTR_StageAlloc above.
    CTR_StageSyncBounded();
    CTR_StageNoteRewind();
    CTR_slStageOff = 0;
  }
}

/* SAM3DS B44 (patch 51, item 4): GPU VERTEX WINDOW. citro3d's
 * BufInfo base is the fixed physical 0x18000000, and the PICA's
 * attribute-buffer and index-buffer offsets are 28 bits wide, so
 * every vertex/index buffer must sit below physical 0x28000000.
 * Textures and framebuffers have full addresses; only vertex and
 * index fetches have this window. The CIA's 178 MB grant puts the
 * APPLICATION region at 0x20000000..~0x2B200000, and B44 grows the
 * linear heap by ~30 MB, so a staging ring allocated lazily (at the
 * first draw, AFTER ~40 MB of gfx-init textures) could land past
 * the window and every draw would fetch garbage or hang the GPU.
 * Allocate the ring at driver init, before any texture, so it sits
 * at the bottom of the linear heap (libctru's linear pool is
 * first-fit from the start), and print the physical range of the
 * ring and of the linear heap as a receipt. */
void CTR_StagePrealloc(void)
{
  if (!stageModeKnown) {
    stageModeKnown=true;
    extern int _sam3ds_iSecondEncounter;
    const char *path=_sam3ds_iSecondEncounter
      ? "sdmc:/sam3ds-tse/eagerstage.txt" : "sdmc:/sam3ds/eagerstage.txt";
    if (FILE *disable=fopen(path,"rb")) {
      fclose(disable);
      stageBatch=false;
    }
    CPrintF("SAM3DS B51 STAGECOHERENCE batched=%u\n",(unsigned)stageBatch);
  }
  (void)CTR_StageAlloc( 16);
  CTR_slStageOff = 0;
  extern u32 __ctru_linear_heap, __ctru_linear_heap_size;
  const u32 paLin0 = osConvertVirtToPhys( (const void*)__ctru_linear_heap);
  const u32 paLin1 = paLin0 + __ctru_linear_heap_size;
  const u32 paRing0 = (CTR_pubStage!=NULL) ? osConvertVirtToPhys( CTR_pubStage) : 0;
  const u32 paRing1 = paRing0 + (u32)CTR_slStageSize;
  CPrintF( TRANS("SAM3DS B44 VTXWIN linear=%08x-%08x ring=%08x-%08x window_end=28000000 ring_ok=%d linear_ok=%d\n"),
           (unsigned)paLin0, (unsigned)paLin1, (unsigned)paRing0, (unsigned)paRing1,
           (int)(paRing0!=0 && paRing1<=0x28000000u), (int)(paLin1<=0x28000000u));
}

/* ------------------------------------------------------------------ */
/* draw-time state emission (from the wrapper globals)                 */
/* ------------------------------------------------------------------ */

struct CTRTexObj {
  ULONG   ulName;         // engine texture name (0 = free slot)
  C3D_Tex tex;            // citro3d texture (valid when bAllocated)
  BOOL    bAllocated;
  PIX     pixW, pixH;     // level-0 dims as uploaded (unpadded)
  PIX     pixAllocW, pixAllocH; // allocated (POT-padded) dims
  ULONG   ulFormat;       // CTR_TF_* code last uploaded
  INDEX   iLevels;        // allocated mip levels
  // SAM3DS B40 (patch 47, SHDCENS): last-upload stamp for the
  // emit-time census -- realloc count (shape-change delete+
  // reinit events), the level count the last upload walked,
  // and the C3D_Tex data pointer that upload left behind. A
  // draw whose bound object shows a different data pointer or
  // level count than its last upload stamp is a named suspect,
  // not a vibe.
  INDEX   ctReallocs;
  INDEX   iLastUpLevels;
  void   *pDataAtUpload;
  // Build 18 (patch 24; night-shift/first-frame-texture-verdict.md
  // section 4): level-0 source texels captured at upload time from the
  // pre-swizzle linear staging buffer -- texel (0,0) and the centre
  // texel, as (r,g,b). The WORLDCLIP print reads these back at bind
  // so a world texture's uploaded CONTENT is in the log for the first
  // time (Build 17's caps left names 201-402 with no size/CRC/content
  // evidence at all). Capture only; rendering behaviour unchanged.
  UBYTE   ubSrc00[3];
  UBYTE   ubSrcCC[3];
  BOOL    bHasSrcTexels;
  // Build 19 (texture-engine investigation section 4, seam 3):
  // FNV-1a checksum of the level-0 SOURCE bytes (pulTexture as
  // handed to UploadTexture_CTR), stored beside the texel capture
  // above -- last-upload-wins, exactly like the texel pair, which
  // is the property the bracket is designed to expose.
  ULONG   ulSrcChk;
  BOOL    bHasSrcChk;
  // Build 19 mip clamp: TRUE once a MIPCLAMP line was printed for
  // this texture (the clamp itself is applied on every mismatch).
  BOOL    bMipClampLogged;
  // SAM3DS B24 (patch 31, class 42 discriminator): the texture's
  // natural maxLevel as uploaded (post any MIPCLAMP), restored
  // when the sam_iTexMaxLevel0 A/B arm is off; the arm itself only
  // ever rewrites this sampler field -- no re-upload (the JK clamp
  // pattern).
  UBYTE   ubNaturalMaxLevel;
  // SAM3DS B24 DEEPCHK: for the first ~48 deep-chained textures,
  // the level-0 source average colour and the staged deepest
  // level's centre texel are captured at upload; at the texture's
  // first bind, the deepest level's centre texel is read back out
  // of texture memory and printed beside them. srcavg is what a
  // correctly sampled deepest level converges to; stageddeep is
  // what we wrote; readback is what is actually there.
  UBYTE   ubSrcAvg[3];
  UBYTE   ubDeepStaged[3];
  INDEX   iDeepLevel;
  BOOL    bDeepChkPending;
  // SAM3DS B35 (patch 42, intick spec section 3.4): TRUE once
  // this object has completed its first UploadTexture_CTR --
  // the first-use definition the in-tick upload ledger counts.
  // Zeroed at creation (CTR_CreateTexEntry memsets the object).
  BOOL    bTkFirstCounted;
  // SAM3DS B36 (patch 43, M5): the first-bind backstop's state.
  // bFirstUploadDone: a full-chain upload has completed.

};
#define CTR_MAXTEXTURES 8192 /* SAM3DS B39 root fix: was 1024; live population ~1156+ (file textures + per-polygon shadow maps + probes) exhausted it in-game, so late-generated HUD/shadow objects failed ctr_GenerateTexture, stayed handle 0, and drew untextured. CTRTexObj is ~100 B, so 8192 slots cost ~0.8 MB BSS against the 178 MB mode. */
static CTRTexObj  CTR_aTex[CTR_MAXTEXTURES];
// Positive hints only. The record's live name is checked on every hit,
// so deletion, slot reuse, mode changes and collisions cannot alias it.
static const unsigned CTR_ctTexHints = 16384;
static u16 CTR_aiTexHintSlot[CTR_ctTexHints];
static_assert(CTR_MAXTEXTURES<65535, "hint uses 1-based 16-bit indices");

static INDEX CTR_iFirstPossibleFree = 0;
static ULONG      CTR_ulNextTexName = 1;
static CTRTexObj *CTR_apBoundTex[GFX_MAXTEXUNITS] = { NULL, NULL, NULL, NULL };

/* SAM3DS B24 (patch 31, class 42 discriminator): the maxLevel=0
 * A/B arm (shell variable in SeriousSam.cpp) and the DEEPCHK
 * readback. The arm is sampler state only -- applying it walks the
 * registry and rewrites each allocated texture's maxLevel between
 * its natural value and 0; nothing is re-uploaded. Checked at bind
 * (CTR_EmitState), so flipping the console variable mid-session
 * takes effect on the next draw. */
extern INDEX sam_iTexMaxLevel0;
static unsigned CTR_MortonIndex( unsigned x, unsigned y);   // defined with the swizzle below
static INDEX CTR_iTexArmApplied = -1;   // arm value currently applied (-1 = never)
static INDEX CTR_ctDeepChk = 0;         // DEEPCHK captures so far (cap 48)
/* SAM3DS B35 (patch 42, samplerchk-spec section 3.1): the
 * SAMPLERCHK arm/run flags. The arm is set in CTR_EmitState at
 * the DEEPCHK first-bind site (first bind with iLevels >= 3
 * after game-on); the probe runs once at the next EndFrame. */
static BOOL CTR_bSamplerChkArmed = FALSE;
static BOOL CTR_VisChkMarkerPresent(void);
static BOOL CTR_bSamplerChkRan = FALSE;

static void CTR_ApplyTexArmIfChanged(void)
{
  /* SAM3DS B40 (patch 47): the marker sdmc:/sam3ds/maxlevel0.txt
   * arms the same A/B without a console (the gate harness has
   * no console route). EXP-5: if forcing every texture to
   * level 0 heals the SHD flattening, the fault lives in the
   * mip tails; if it changes nothing, level-0 sampling itself
   * is the fault and the tails are acquitted. */
  static BOOL bMax0Checked = FALSE;
  static BOOL bMax0Armed = FALSE;
  if( !bMax0Checked) {
    bMax0Checked = TRUE;
    FILE *pf = fopen( "sdmc:/sam3ds/maxlevel0.txt", "rb");
    if( pf!=NULL) { fclose( pf); bMax0Armed = TRUE; }
  }
  const INDEX iArm = (sam_iTexMaxLevel0 != 0 || bMax0Armed) ? 1 : 0;
  if( iArm == CTR_iTexArmApplied) return;
  INDEX ctApplied = 0;
  for( INDEX i=0; i<CTR_MAXTEXTURES; i++) {
    CTRTexObj *ptx = &CTR_aTex[i];
    if( ptx->ulName!=0 && ptx->bAllocated) {
      ptx->tex.maxLevel = iArm ? (u8)0 : ptx->ubNaturalMaxLevel;
      ctApplied++;
    }
  }
  CTR_iTexArmApplied = iArm;
  CPrintF( TRANS("SAM3DS B24 TEXARM arm=%d applied to %d textures (sampler clamp only, no re-upload)\n"),
           (int)iArm, (int)ctApplied);
}

/* DEEPCHK readback at first bind: read the deepest level's centre
 * texel out of texture memory and print it beside the upload-time
 * captures. Texture memory here is CPU-written (C3D_TexLoadImage
 * is a synchronous CPU memcpy into linear memory) and never
 * GPU-written, so a CPU read is cache-coherent as-is -- no cache
 * maintenance is needed or wanted (an invalidate on a write-back
 * cache could discard the very lines being verified). */
static void CTR_DeepChkReadback( CTRTexObj *ptx)
{
  ptx->bDeepChkPending = FALSE;
  const INDEX iDeep = ptx->iDeepLevel;
  if( iDeep<0 || ptx->tex.data==NULL) return;
  size_t slOffset = 0;
  for( INDEX l=0; l<iDeep; l++) {
    slOffset += C3D_TexCalcLevelSize( ptx->tex.size, l);
  }
  PIX pixDW = Max( (PIX)8, (PIX)(ptx->pixAllocW >> iDeep));
  PIX pixDH = Max( (PIX)8, (PIX)(ptx->pixAllocH >> iDeep));
  const PIX pixCX = pixDW/2, pixCY = pixDH/2;
  const size_t slT = slOffset
    + ((size_t)(pixCY/8) * (pixDW/8) + (pixCX/8)) * 256
    + (size_t)CTR_MortonIndex( pixCX%8, pixCY%8) * 4;
  const UBYTE *pubT = (const UBYTE*)ptx->tex.data + slT;
  CPrintF( TRANS("SAM3DS B24 DEEPCHK name=%u dims=%dx%d levels=%d srcavg=(%d,%d,%d) stageddeep=(%d,%d,%d) readback=(%d,%d,%d) chk=%08x\n"),
           (unsigned)ptx->ulName, (int)ptx->pixW, (int)ptx->pixH,
           (int)ptx->iLevels,
           (int)ptx->ubSrcAvg[0], (int)ptx->ubSrcAvg[1], (int)ptx->ubSrcAvg[2],
           (int)ptx->ubDeepStaged[0], (int)ptx->ubDeepStaged[1], (int)ptx->ubDeepStaged[2],
           (int)pubT[3], (int)pubT[2], (int)pubT[1],
           (unsigned)ptx->ulSrcChk);
}

static GPU_BLENDFACTOR CTR_BlendFactor( GfxBlend eBlend)
{
  switch( eBlend) {
    case GFX_ONE:           return GPU_ONE;
    case GFX_ZERO:          return GPU_ZERO;
    case GFX_SRC_COLOR:     return GPU_SRC_COLOR;
    case GFX_INV_SRC_COLOR: return GPU_ONE_MINUS_SRC_COLOR;
    case GFX_DST_COLOR:     return GPU_DST_COLOR;
    case GFX_INV_DST_COLOR: return GPU_ONE_MINUS_DST_COLOR;
    case GFX_SRC_ALPHA:     return GPU_SRC_ALPHA;
    case GFX_INV_SRC_ALPHA: return GPU_ONE_MINUS_SRC_ALPHA;
    default:                return GPU_ONE;
  }
}

static GPU_TESTFUNC CTR_DepthFuncFlipped( GfxComp eFunc)
{
  // depth is inverted vs GL by the z-row fold (see header)
  switch( eFunc) {
    case GFX_NEVER:         return GPU_NEVER;
    case GFX_LESS:          return GPU_GREATER;
    case GFX_LESS_EQUAL:    return GPU_GEQUAL;
    case GFX_EQUAL:         return GPU_EQUAL;
    case GFX_NOT_EQUAL:     return GPU_NOTEQUAL;
    case GFX_GREATER_EQUAL: return GPU_LEQUAL;
    case GFX_GREATER:       return GPU_LESS;
    case GFX_ALWAYS:        return GPU_ALWAYS;
    default:                return GPU_GEQUAL;
  }
}

// patch 17 (Build 11): WORLDCLIP state -- armed once by the first
// RenderScene call (DrawPort_RenderScene.cpp, via CTR_ArmWorldClip),
// the next 8 draws print their first vertex's clip position under the
// WORLDCLIP tag, so a level load's perspective draws are provable from
// the log (z/w must sit in (-1000, 0) milli). Build 19: the state
// block moved ABOVE CTR_EmitState so EmitState can gate its own
// bind-identity discriminator print on the same 8 world draws.
static BOOL  CTR_bWorldClipArmed = FALSE;
static INDEX CTR_ctWorldClip = 0;
void CTR_ArmWorldClip(void)
{
  if( CTR_bWorldClipArmed) return;
  CTR_bWorldClipArmed = TRUE;
  CTR_ctWorldClip = 0;
  CPrintF( TRANS("SAM3DS B21 WORLDCLIP armed (first RenderScene)\n"));
}
/* SAM3DS B39: read-only accessor for other TUs (the DrawPort
 * HUDRECT census tags prints with the in-game phase). */
BOOL CTR_WorldClipActive(void)
{
  return CTR_bWorldClipArmed;
}
/* SAM3DS B39 BINDLOG shared sequence counter (defined here,
 * extern'd at the two print sites). */
INDEX CTR_iBindLogSeq = 0;
/* SAM3DS B39 EMITSNAP storage + accessor (written by
 * CTR_EmitState on every emit; read by engine-side censuses
 * after a flush to learn what the GPU was actually given). */
static INDEX CTR_iEmitSnapName  = -1;
static INDEX CTR_iEmitSnapTexd  = 0;
static INDEX CTR_iEmitSnapTexEn = 0;
static INDEX CTR_iEmitSnapBlend = 0;
static INDEX CTR_iEmitSnapSrc   = 0;
static INDEX CTR_iEmitSnapDst   = 0;
static INDEX CTR_iEmitSnapMod   = 0;
void CTR_GetEmitSnapshot( INDEX *piName, INDEX *piTexd, INDEX *piTexEn,
                          INDEX *piBlend, INDEX *piSrc, INDEX *piDst,
                          INDEX *piMod)
{
  *piName  = CTR_iEmitSnapName;
  *piTexd  = CTR_iEmitSnapTexd;
  *piTexEn = CTR_iEmitSnapTexEn;
  *piBlend = CTR_iEmitSnapBlend;
  *piSrc   = CTR_iEmitSnapSrc;
  *piDst   = CTR_iEmitSnapDst;
  *piMod   = CTR_iEmitSnapMod;
}

/* SAM3DS B38 diagnostic VISCHK: world-bind capture hook (defined
 * with the probe, after the SAMPLERCHK block). */
static void CTR_VisChkNoteWorldBind( CTRTexObj *ptx);
/* SAM3DS B38 diagnostic VISCHK v2: per-draw brush-texture capture
 * (defined with the probe). Called from ctr_DrawElements with the
 * draw's vertex count so a genuine brush batch's texture -- big
 * batch, full mip chain -- can be told apart from the small-batch
 * binds (fonts, HUD) the v1 EmitState hook caught first. */
static void CTR_VisChkNoteDrawBind( CTRTexObj *ptx, INDEX ctVtx, const CTRVtx *pvStage);
/* SAM3DS B38 diagnostic DRAIN: when the marker file
 * sdmc:/sam3ds/drain.txt exists, every world-armed draw is followed
 * by a full C3D_FrameSync() -- the submission pipeline is drained
 * before the next draw stages, so no staged vertex block or command
 * can be recycled while a prior draw could still fetch it. The
 * A/B against the undrained run convicts or acquits the whole
 * temporal/submission-recycling family in one gate run. */
static BOOL CTR_bDrainChecked = FALSE;
static BOOL CTR_bDrainArmed = FALSE;
static INDEX CTR_ctDrainSyncs = 0;
static BOOL CTR_DrainMarkerPresent(void)
{
  if( CTR_bDrainChecked) return CTR_bDrainArmed;
  CTR_bDrainChecked = TRUE;
  FILE *pf = fopen( "sdmc:/sam3ds/drain.txt", "rb");
  if( pf!=NULL) { fclose( pf); CTR_bDrainArmed = TRUE; }
  return CTR_bDrainArmed;
}

static void CTR_EmitState(void)
{
  // SAM3DS B24 (patch 31): apply a flipped maxLevel A/B arm to all
  // allocated textures before anything binds (sampler state only).
  CTR_ApplyTexArmIfChanged();
  // Build 19 fetch discriminator (verdict Build 19 item 2(b)): for
  // the first 8 world draws, print the bind identity EmitState is
  // about to use -- engine name, C3D_Tex data pointer, allocated
  // dims, the texture's lodParam word and allocated level count.
  // One line per draw, capped by the same 8-draw WORLDCLIP budget
  // (counted here, since EmitState runs once per draw, before the
  // WORLDCLIP print in ctr_DrawElements).
  {
    static INDEX ctEmitBindLogged = 0;
    if( CTR_bWorldClipArmed && ctEmitBindLogged<8) {
      CTRTexObj *ptxEmit = CTR_apBoundTex[0];
      if( ptxEmit!=NULL && ptxEmit->bAllocated) {
        ctEmitBindLogged++;
        CPrintF( TRANS("SAM3DS B21 EMITSTATE tex=%u data=%p alloc=%dx%d lodparam=%08x maxlevel=%d levels=%d texmod=%d blend=%d/%d\n"),
                 (unsigned)ptxEmit->ulName, (void*)ptxEmit->tex.data,
                 (int)ptxEmit->pixAllocW, (int)ptxEmit->pixAllocH,
                 (unsigned)ptxEmit->tex.lodParam, (int)ptxEmit->tex.maxLevel,
                 (int)ptxEmit->iLevels, (int)GFX_iTexModulation[0],
                 (int)GFX_eBlendSrc, (int)GFX_eBlendDst);
      }
    }
  }
  // culling (this citro3d has no CW cull modes: with CW front faces,
  // culling the FRONT faces is exactly culling the CCW-BACK faces)
  GPU_CULLMODE eCull = GPU_CULL_NONE;
  if( GFX_eCullFace==GFX_FRONT)     eCull = GFX_bFrontFace ? GPU_CULL_FRONT_CCW : GPU_CULL_BACK_CCW;
  else if( GFX_eCullFace==GFX_BACK) eCull = GFX_bFrontFace ? GPU_CULL_BACK_CCW  : GPU_CULL_FRONT_CCW;
  // Depth test and the shared color/depth write mask.
  ULONG ulMask = 0;
  if( (_ulCurrentColorMask&CT_RMASK)==CT_RMASK) ulMask |= GPU_WRITE_RED;
  if( (_ulCurrentColorMask&CT_GMASK)==CT_GMASK) ulMask |= GPU_WRITE_GREEN;
  if( (_ulCurrentColorMask&CT_BMASK)==CT_BMASK) ulMask |= GPU_WRITE_BLUE;
  if( (_ulCurrentColorMask&CT_AMASK)==CT_AMASK) ulMask |= GPU_WRITE_ALPHA;
  const bool bDepth = GFX_bDepthTest!=FALSE;
  const bool bAlpha = GFX_bAlphaTest!=FALSE;
  if( bDepth && GFX_bDepthWrite) ulMask |= GPU_WRITE_DEPTH;
  const GPU_TESTFUNC eDepth=CTR_DepthFuncFlipped(GFX_eDepthFunc);
  const GPU_BLENDFACTOR eSrc=GFX_bBlending ? CTR_BlendFactor(GFX_eBlendSrc) : GPU_ONE;
  const GPU_BLENDFACTOR eDst=GFX_bBlending ? CTR_BlendFactor(GFX_eBlendDst) : GPU_ZERO;
  // Key the full requested state. Any effect setter dirties the SDK's same
  // effect block. Updating all four on a key change keeps setter order intact.
  static_assert(GPU_CULL_BACK_CCW<=3 && GPU_GEQUAL<=7 && GPU_WRITE_ALL<=31
                && GPU_SRC_ALPHA_SATURATE<=15,"effect cache key layout");
  const u32 uEffectKey=(u32)eCull | ((u32)eDepth<<2) | ((u32)bDepth<<5)
    | ((u32)ulMask<<6) | ((u32)bAlpha<<11) | ((u32)eSrc<<12) | ((u32)eDst<<16);
  if (uEffectKey!=CTR_uEffectKey) {
    C3D_CullFace(eCull);
    C3D_DepthTest(bDepth,eDepth,(GPU_WRITEMASK)ulMask);
    // Engine's fixed GEQUAL 0.5 alpha threshold.
    C3D_AlphaTest(bAlpha,bAlpha?GPU_GEQUAL:GPU_ALWAYS,bAlpha?128:0);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,eSrc,eDst,eSrc,eDst);
    CTR_uEffectKey=uEffectKey;
  }

  // TEV stage 0: texture0 x primary colour (modulate), or colour alone.
  CTRTexObj *ptx = CTR_apBoundTex[0];
  const BOOL bTextured = GFX_abTexture[0] && ptx!=NULL && ptx->bAllocated;
  /* SAM3DS B39 EMITSNAP: record the state this emit actually
   * programmed (bound name, textured decision, texture-enable
   * flag, blend switch + factors) for the engine-side censuses
   * (SHDCHK-EMIT in RSRenderSHD, HUDSNAP in FlushRenderingQueue)
   * to read back after their flush. */
  CTR_iEmitSnapName    = (ptx!=NULL) ? (INDEX)ptx->ulName : -1;
  CTR_iEmitSnapTexd    = bTextured?1:0;
  CTR_iEmitSnapTexEn   = GFX_abTexture[0]?1:0;
  CTR_iEmitSnapBlend   = GFX_bBlending?1:0;
  CTR_iEmitSnapSrc     = (INDEX)GFX_eBlendSrc;
  CTR_iEmitSnapDst     = (INDEX)GFX_eBlendDst;
  CTR_iEmitSnapMod     = (INDEX)GFX_iTexModulation[0];
  if( bTextured) {
    static_assert(sizeof(C3D_Tex)==24,"Audit texture descriptor layout for this SDK");
    const C3D_Tex *const tex=&ptx->tex;
#if SAM_TEXCACHE_MODE == 2
    const bool cache=false;
#elif SAM_TEXCACHE_MODE == 1
    const bool cache=true;
#else
    const bool cache=false;
#endif
    const bool same=cache && CTR_pLastTexture0==tex && memcmp(&CTR_lastTexture0,tex,sizeof(*tex))==0;
    if(!cache || !same) {
      C3D_TexBind(0,&ptx->tex);
      CTR_lastTexture0=*tex;
      CTR_pLastTexture0=tex;
#if SAM_TEXCACHE_MODE == 2
      if(samDSubmitWindow)++samDSubmit.bound;
#endif
    }
#if SAM_TEXCACHE_MODE == 2
    else ++samDSubmit.skipped;
#endif
    // SAM3DS B24 (patch 31): DEEPCHK readback at this texture's
    // first bind after its upload (see CTR_DeepChkReadback).
    if( ptx->bDeepChkPending) CTR_DeepChkReadback( ptx);
    // SAM3DS B35 (patch 42, samplerchk-spec section 3.1): arm
    // SAMPLERCHK at this same first-bind site -- the first bind
    // of a texture with >= 3 levels after game-on.
    // CTR_bWorldClipArmed (set by the first RenderScene, the
    // B19 WORLDCLIP arm) is this backend's game-on edge: menu
    // binds precede it and do not arm, so the synthetics enter
    // texture memory amid the world population, as the spec
    // requires. The probe itself runs at the next EndFrame.
    // SAM3DS B37 (patch 44, carried): the menu window is a
    // second arming habitat -- a settled queue the run reaches
    // BEFORE game-on. B35/B36 armed only post-game-on
    // (CTR_bWorldClipArmed), and B36's queue never settled
    // there (NOREAD at pend=3). The predicate (menu mark +
    // 300 frames + pend==0 at this bind) lives in Gfx_CTR.cpp;
    // the readback's settle gate is unchanged. One-shot
    // semantics unchanged: a menu-window shot consumes the
    // run's single readback.
    if( !CTR_bSamplerChkRan && !CTR_bSamplerChkArmed
        && ptx->iLevels>=3
        && (CTR_bWorldClipArmed || CTR_SamplerChkMenuWindow())
        && CTR_VisChkMarkerPresent()) {
      CTR_bSamplerChkArmed = TRUE;
    }
    // SAM3DS B38 diagnostic VISCHK: capture the first big world
    // texture bound after game-on (the probe strip's row C).
    CTR_VisChkNoteWorldBind( ptx);
  }
  const unsigned uTevMode=!bTextured?0:(GFX_iTexModulation[0]==2?2:1);
  if (uTevMode!=CTR_uTevMode) {
    C3D_TexEnv env;
    C3D_TexEnvInit(&env);
    if (uTevMode==0) {
      C3D_TexEnvSrc(&env,C3D_Both,GPU_PRIMARY_COLOR,GPU_PRIMARY_COLOR,GPU_PRIMARY_COLOR);
      C3D_TexEnvFunc(&env,C3D_Both,GPU_REPLACE);
    } else {
      C3D_TexEnvSrc(&env,C3D_Both,GPU_TEXTURE0,GPU_PRIMARY_COLOR,GPU_PRIMARY_COLOR);
      C3D_TexEnvFunc(&env,C3D_Both,GPU_MODULATE);
      if (uTevMode==2) C3D_TexEnvScale(&env,C3D_RGB,GPU_TEVSCALE_2);
    }
    C3D_SetTexEnv(0,&env);
    CTR_uTevMode=uTevMode;
  }
}

/* ------------------------------------------------------------------ */
/* the draw                                                            */
/* ------------------------------------------------------------------ */

/* SAM3DS B45 (patch 52): draw-volume receipts. CTR_iDrawFrameNo is
 * the wrapper's own frame stamp (bumped from CTR_ResetStaging, which
 * runs once per presented frame). Per frame: draws, vertices the
 * engine handed over, vertices actually staged. A frame that stages
 * over 1 MB prints one B45 HEAVY line (first 24, then every 64th):
 * that is where the explosion starts and what it is made of. The
 * single largest draw of such a frame is printed with it. */
static INDEX CTR_ctBadIdxDraws = 0;
static INDEX CTR_ctBadPosDraws = 0;
static INDEX CTR_iDrawFrameNo  = 0;
static INDEX CTR_ctFrameDraws  = 0;
static INDEX CTR_ctFrameVtxAll = 0;
static INDEX CTR_ctFrameVtxStaged = 0;
static INDEX CTR_ctFrameIdx    = 0;
static INDEX CTR_ctFrameBigVtx = 0, CTR_ctFrameBigIdx = 0, CTR_ctFrameBigAll = 0;
static ULONG CTR_ulFrameBigTex = 0;
static INDEX CTR_ctHeavyFrames = 0;
static void CTR_NoteDrawVolume( INDEX ctAll, INDEX ctStaged, INDEX ctIdx)
{
  CTR_ctFrameDraws++;
  CTR_ctFrameVtxAll += ctAll;
  CTR_ctFrameVtxStaged += ctStaged;
  CTR_ctFrameIdx += ctIdx;
  if( ctStaged > CTR_ctFrameBigVtx) {
    CTR_ctFrameBigVtx = ctStaged; CTR_ctFrameBigIdx = ctIdx; CTR_ctFrameBigAll = ctAll;
    CTRTexObj *ptxB = CTR_apBoundTex[0];
    CTR_ulFrameBigTex = (ptxB!=NULL) ? ptxB->ulName : 0;
  }
}
static void CTR_DrawVolumeFrameEnd(void)
{
  const SLONG slStaged = (SLONG)CTR_ctFrameVtxStaged * 44;
  if( slStaged > 1024*1024) {
    CTR_ctHeavyFrames++;
    if( CTR_ctHeavyFrames<=24 || (CTR_ctHeavyFrames%64)==0) {
      CPrintF( TRANS("SAM3DS B45 HEAVY #%d frame=%d draws=%d vtx_handed=%d vtx_staged=%d idx=%d big=%d/%d/%d tex=%u badidx=%d badpos=%d\n"),
               (int)CTR_ctHeavyFrames, (int)CTR_iDrawFrameNo, (int)CTR_ctFrameDraws,
               (int)CTR_ctFrameVtxAll, (int)CTR_ctFrameVtxStaged, (int)CTR_ctFrameIdx,
               (int)CTR_ctFrameBigVtx, (int)CTR_ctFrameBigAll, (int)CTR_ctFrameBigIdx,
               (unsigned)CTR_ulFrameBigTex,
               (int)CTR_ctBadIdxDraws, (int)CTR_ctBadPosDraws);
    }
  }
  CTR_iDrawFrameNo++;
  if (CTR_iDrawFrameNo%300==0) {
    CPrintF("SAM3DS B51 STAGECOHERENCE frame=%d mode=%u draws=%u flush=%u batched=%u bytes=%llu reset=%u fallback=%u\n",
      (int)CTR_iDrawFrameNo,(unsigned)stageBatch,stageDraws,stageFlushes,stageBatched,
      (unsigned long long)stageBytes,stageResets,stageFallback);
    stageDraws=stageFlushes=stageBatched=stageResets=stageFallback=0;
    stageBytes=0;
  }
  CTR_ctFrameDraws = 0; CTR_ctFrameVtxAll = 0; CTR_ctFrameVtxStaged = 0; CTR_ctFrameIdx = 0;
  CTR_ctFrameBigVtx = 0; CTR_ctFrameBigIdx = 0; CTR_ctFrameBigAll = 0; CTR_ulFrameBigTex = 0;
}

/* A binary32 value is strictly within (-1e7f, 1e7f) iff the magnitude
 * bits are below 0x4b189680. For a 31-bit magnitude the high bit of
 * (magnitude - limit) is therefore 1 iff valid. Both signs of zero,
 * the exact boundary, infinity and every NaN keep B45's verdict.
 * memcpy gives an alias-safe bit cast that devkitARM inlines.
 */
static inline u32 CTR_CoordLimitDelta(FLOAT f)
{
  static_assert(sizeof(FLOAT)==sizeof(u32) && std::numeric_limits<FLOAT>::is_iec559,
                "CTR vertex validation requires IEEE binary32");
  u32 bits;
  memcpy(&bits, &f, sizeof(bits));
  return (bits & 0x7fffffffU) - 0x4b189680U;
}

// Legacy engine structs are packed even when their arrays are word-aligned.
static inline FLOAT CTR_StageReadAligned(const void *p, unsigned offset)
{
  const UBYTE *bytes=(const UBYTE*)__builtin_assume_aligned(p,4);
  FLOAT f;
  memcpy(&f,bytes+offset,sizeof(f));
  return f;
}
static inline bool CTR_CanStageAligned(void)
{
  static_assert(sizeof(GFXVertex4)%4==0 && offsetof(GFXVertex4,x)==0
    && offsetof(GFXVertex4,y)==4 && offsetof(GFXVertex4,z)==8, "packed xyz layout");
  static_assert(sizeof(GFXTexCoord)==8 && sizeof(GFXTexCoord4)==16
    && offsetof(GFXTexCoord4,s)==0 && offsetof(GFXTexCoord4,t)==4
    && offsetof(GFXTexCoord4,r)==8 && offsetof(GFXTexCoord4,q)==12, "packed UV layouts");
  const u32 uTex=CTR_bTexArrSet[0] ? (u32)CTR_aptexArray[0] : 0;
  return (((u32)CTR_pvtxArray | uTex)&3)==0;
}
struct CTRColorLookup {
  FLOAT f[256]{};
  constexpr CTRColorLookup() {
    for (unsigned i=0;i<256;i++) f[i]=(FLOAT)i*(1.0f/255.0f);
  }
};
static constexpr CTRColorLookup CTR_colorLookup;
static inline BOOL CTR_ColorRoundNearest(void)
{
  u32 uFpscr;
  __asm__ __volatile__("vmrs %0,fpscr" : "=r"(uFpscr));
  return (uFpscr&(3u<<22))==0;
}
template <bool bAligned>
static __attribute__((noinline)) bool CTR_StageVertices(CTRVtx *pvStage, INDEX iMin, INDEX ctVtx)
{
  const GFXTexCoord  *ptex2 = CTR_bTexArrSet[0] ? CTR_aptexArray[0] : NULL;
  const GFXTexCoord4 *ptex4 = (const GFXTexCoord4*)ptex2;
  const BOOL bTex4 = CTR_abTex4[0];
  const BOOL bColArr = GFX_bColorArray && CTR_pcolArray!=NULL;
  const BOOL bUseColorLookup=bColArr && CTR_ColorRoundNearest();
  u32 uPosMask = 0x80000000U;
  for( INDEX iS=0; iS<ctVtx; iS++) {
    const INDEX i = iMin + iS;   // B45: source index (staged slot iS)
    CTRVtx &dv = pvStage[iS];
    const void *pv = &CTR_pvtxArray[i];
    const FLOAT fX=bAligned ? CTR_StageReadAligned(pv,0) : CTR_pvtxArray[i].x;
    const FLOAT fY=bAligned ? CTR_StageReadAligned(pv,4) : CTR_pvtxArray[i].y;
    const FLOAT fZ=bAligned ? CTR_StageReadAligned(pv,8) : CTR_pvtxArray[i].z;
    dv.x = fX; dv.y = fY; dv.z = fZ;
    // AND accumulates one pass/fail bit without a branch per coordinate.
    uPosMask &= CTR_CoordLimitDelta(fX) & CTR_CoordLimitDelta(fY) & CTR_CoordLimitDelta(fZ);
    if( ptex2!=NULL && bAligned) {
      const void *pt = bTex4 ? (const void*)&ptex4[i] : (const void*)&ptex2[i];
      dv.s = CTR_StageReadAligned(pt,0); dv.t = CTR_StageReadAligned(pt,4);
      if( bTex4) { dv.r = CTR_StageReadAligned(pt,8); dv.q = CTR_StageReadAligned(pt,12); }
      else       { dv.r = 0.0f; dv.q = 1.0f; }
    } else if( ptex2!=NULL) {
      if( bTex4) { dv.s = ptex4[i].s; dv.t = ptex4[i].t; dv.r = ptex4[i].r; dv.q = ptex4[i].q; }
      else       { dv.s = ptex2[i].uv.u; dv.t = ptex2[i].uv.v; dv.r = 0.0f; dv.q = 1.0f; }
    } else { dv.s = 0.0f; dv.t = 0.0f; dv.r = 0.0f; dv.q = 1.0f; }
    if( bColArr) {
      const GFXColor &sc = CTR_pcolArray[i];
      /* SAM3DS B36 (patch 43, F1): multiplies by 1/255, not
       * divides -- four float divides per vertex was the walk
       * research's cheapest named waste (this loop is the
       * per-vertex staging every brush polygon pays). */
      if (bUseColorLookup) {
        dv.cr=CTR_colorLookup.f[sc.ub.r]; dv.cg=CTR_colorLookup.f[sc.ub.g];
        dv.cb=CTR_colorLookup.f[sc.ub.b]; dv.ca=CTR_colorLookup.f[sc.ub.a];
      } else {
        dv.cr=sc.ub.r*(1.0f/255.0f); dv.cg=sc.ub.g*(1.0f/255.0f);
        dv.cb=sc.ub.b*(1.0f/255.0f); dv.ca=sc.ub.a*(1.0f/255.0f);
      }
    } else {
      dv.cr = CTR_afConstColor[0]; dv.cg = CTR_afConstColor[1];
      dv.cb = CTR_afConstColor[2]; dv.ca = CTR_afConstColor[3];
    }
  }
  return uPosMask==0;
}

#include "PairedIndicesPass5.h"
static_assert(sizeof(INDEX_T)==sizeof(uint16_t),"3DS texture staging needs 16-bit indices");

// 176 = lcm(16-byte ring alignment, 44-byte CTRVtx stride).
// Keep the normal allocation/fence path. Page padding is optional, only
// when BOTH aligned allocations fit after the normal reservation.
static bool CTR_PadStageForDrawPage(size_t slVB, size_t slIB)
{
  static_assert(sizeof(CTRVtx)==44 && sizeof(INDEX_T)==2,"paged staging format");
  if (!CTR_pubStage || CTR_slStageOff>CTR_slStageSize
      || slVB>CTR_slStageSize || slIB>CTR_slStageSize) return false;
  const size_t slRem=CTR_slStageOff%176;
  const size_t slPad=slRem?176-slRem:0;
  const size_t slNeed=slPad + ((slVB+15)&~size_t(15)) + ((slIB+15)&~size_t(15));
  const size_t slPadBudget=Min(CTR_slStageSize/128,size_t(64*1024));
  if (slNeed>CTR_slStageSize-CTR_slStageOff || CTR_slDrawPagePadding+slPad>slPadBudget) return false;
  CTR_slStageOff+=slPad;
  CTR_slStageTotal+=slPad;
  CTR_slDrawPagePadding+=slPad;
  return true;
}

// Conservatively never introduce 0xffff on the shared path. Crossing the
// page limit starts a page at this draw.
static INDEX CTR_DrawPageIndex(size_t slVtx, size_t slBound, INDEX ctVtx)
{
  if (slVtx<slBound || ctVtx<1 || ctVtx>65535) return 0;
  const size_t slDelta=slVtx-slBound;
  if (slDelta%sizeof(CTRVtx)!=0) return 0;
  const size_t slIndex=slDelta/sizeof(CTRVtx);
  return slIndex<=size_t(65535-ctVtx) ? (INDEX)slIndex : 0;
}

static void ctr_DrawElements( INDEX ctElem, INDEX_T *pidx)
{
  if( !CTR_bC3DInit || !CTR_bInFrame) return;
  if( CTR_pvtxArray==NULL || GFX_ctVertices<=0 || ctElem<=0) return;
  _pGfx->gl_ctTotalTriangles += ctElem/3;   // for profiling (as OGL)


#if SAM_TEXCACHE_MODE == 2
  const bool ds=samDSubmitWindow && samDSubmitAge<=480;
  const u64 d0=ds?svcGetSystemTick():0;
#endif
  // patch 17 (lane B, B3): the GX budget check used to sit between
  // staging and submit, where its force-cycle could split a staged
  // batch; it now runs BEFORE any staging.
  CTR_GxBudgetCheck( "draw");

  const INDEX ctVtxAll = GFX_ctVertices;
  // patch 17 (lane B, B2): index count is known up front -- reserve
  // the COMBINED vertex+index footprint so a ring rewind can never
  // land between the two staging allocs and overwrite live vertices.
  const INDEX ctIdx = (pidx==NULL) ? (ctVtxAll/4)*6 : ctElem;
  // SAM3DS B44: a zero-count draw is never submitted (a quad path
  // with fewer than 4 vertices would give ctIdx 0).
  if( ctIdx<=0) return;
  /* SAM3DS B45 (patch 52, item 1): STAGE ONLY THE USED RANGE.
   * B44 on hardware: once the intro reached the player, per-frame
   * vertex staging went from ~70 KB to 8-14 MB (the 8 MB ring
   * rewound every frame), draws per frame went from ~40 to ~450,
   * the picture "exploded", and the GPU stopped completing frames.
   * This wrapper used to copy ALL GFX_ctVertices for every indexed
   * draw, even when the indices touch a small slice (the model
   * renderer locks a whole model's array and draws it surface by
   * surface), so N surfaces cost N whole copies. Scan the indices
   * once: stage only [iMin..iMax] and rebase. The same scan
   * VALIDATES them: an index at or past the array end makes the
   * GPU fetch whatever follows in the ring (stretched "exploding"
   * triangles, and the kind of input that can wedge the PICA), so
   * such a draw is dropped and logged (B45 BADIDX). */
  INDEX iMin = 0, iMax = ctVtxAll-1;
  if( pidx!=NULL) {
    const SamIndexBounds bounds=SamIndexRangeFast(pidx,(unsigned)ctIdx);
    const INDEX iLo=(INDEX)bounds.lo, iHi=(INDEX)bounds.hi;
    if( iHi>=ctVtxAll) {
      CTR_ctBadIdxDraws++;
      if( CTR_ctBadIdxDraws<=16 || (CTR_ctBadIdxDraws%256)==0) {
        CTRTexObj *ptxB = CTR_apBoundTex[0];
        CPrintF( TRANS("SAM3DS B45 BADIDX #%d vtx=%d idx=%d min=%d max=%d tex=%u dims=%dx%d frame=%d\n"),
                 (int)CTR_ctBadIdxDraws, (int)ctVtxAll, (int)ctIdx, (int)iLo, (int)iHi,
                 (unsigned)(ptxB!=NULL ? ptxB->ulName : 0),
                 (int)(ptxB!=NULL ? ptxB->pixW : 0), (int)(ptxB!=NULL ? ptxB->pixH : 0),
                 (int)CTR_iDrawFrameNo);
      }
      return;
    }
    iMin = iLo; iMax = iHi;
  }
  const INDEX ctVtx = iMax - iMin + 1;
  CTR_NoteDrawVolume( ctVtxAll, ctVtx, ctIdx);
  const size_t slDrawVB=sizeof(CTRVtx)*ctVtx,slDrawIB=sizeof(INDEX_T)*ctIdx;
  const size_t slPair=((slDrawVB+15)&~size_t(15))+((slDrawIB+15)&~size_t(15));
  CTR_StageEnsure(slPair);
  if(!CTR_pubStage || slPair>CTR_slStageSize)return;
#if SAM_PAGE_MODE == 2
  const bool wantPage=ds && samDSubmitArm;
#elif SAM_PAGE_MODE == 1
  const bool wantPage=true;
#else
  const bool wantPage=false;
#endif
  const bool bPaged=wantPage && ctVtx<=65535 && CTR_PadStageForDrawPage(slDrawVB,slDrawIB);


#if SAM_TEXCACHE_MODE == 2
  const u64 d1=ds?svcGetSystemTick():0;
#endif
  // stage vertices (expanded to the shader's interleaved layout)
  CTRVtx *pvStage = (CTRVtx*)CTR_StageAlloc( sizeof(CTRVtx) * ctVtx);
  if( pvStage==NULL) return;
  const bool bAligned=CTR_CanStageAligned();
  const bool bBadPos=bAligned ? CTR_StageVertices<true>(pvStage,iMin,ctVtx)
                              : CTR_StageVertices<false>(pvStage,iMin,ctVtx);
  /* SAM3DS B46: the vertex flush moved below the index staging (one
   * flush for both). */
  /* SAM3DS B45 (patch 52, item 2): a vertex at NaN/inf or a
   * position no level has is dropped with its draw (B45 BADPOS);
   * the log names the texture so the asset can be found. */
  if( bBadPos) {
    CTR_ctBadPosDraws++;
    if( CTR_ctBadPosDraws<=16 || (CTR_ctBadPosDraws%256)==0) {
      CTRTexObj *ptxB = CTR_apBoundTex[0];
      CPrintF( TRANS("SAM3DS B45 BADPOS #%d vtx=%d range=%d idx=%d tex=%u dims=%dx%d frame=%d\n"),
               (int)CTR_ctBadPosDraws, (int)ctVtxAll, (int)ctVtx, (int)ctIdx,
               (unsigned)(ptxB!=NULL ? ptxB->ulName : 0),
               (int)(ptxB!=NULL ? ptxB->pixW : 0), (int)(ptxB!=NULL ? ptxB->pixH : 0),
               (int)CTR_iDrawFrameNo);
    }
    return;
  }

  // stage indices (NULL source = GL_QUADS: expand 4 verts -> 2 triangles
  // with the engine's own quad index pattern from _aiCommonQuads;
  // ctIdx was computed before staging -- see the B2 reserve above)
  INDEX_T *pidxStage = (INDEX_T*)CTR_StageAlloc( sizeof(INDEX_T) * ctIdx);
  if( pidxStage==NULL) return;
  const size_t slVtx=(UBYTE*)pvStage-CTR_pubStage;
  const INDEX iPage=bPaged ? CTR_DrawPageIndex(slVtx,CTR_slBoundDrawPage,ctVtx):0;
  const size_t slPage=slVtx-iPage*sizeof(CTRVtx);
  if( pidx!=NULL) {
    const unsigned sub=(unsigned)(iMin-iPage)&65535;
    if( sub==0) {
      memcpy( pidxStage, pidx, sizeof(INDEX_T) * ctIdx);
    } else {
      SamIndexRebaseFast(pidxStage,pidx,(unsigned)ctIdx,sub);
    }
  } else {
    INDEX k = 0;
    for( INDEX iBase=iPage; iBase+3<ctVtx+iPage; iBase+=4) {
      pidxStage[k++] = iBase+0; pidxStage[k++] = iBase+1; pidxStage[k++] = iBase+2;
      pidxStage[k++] = iBase+2; pidxStage[k++] = iBase+3; pidxStage[k++] = iBase+0;
    }
  }
  /* SAM3DS B46 (patch 53, FPS item 1): ONE cache flush per draw, by
   * direct syscall. GSPGPU_FlushDataCache is an IPC round trip to
   * the GSP system module (which then makes this same kernel call
   * on our behalf); B45 paid two of them per draw, ~800 per heavy
   * frame. svcFlushProcessDataCache does the cache maintenance
   * without leaving this thread. Vertices and indices sit back to
   * back in the ring (StageEnsure reserved the pair), so one span
   * covers both; if they were ever not contiguous, flush each. */
  {
    const u32 uVB = (u32)pvStage, uVE = uVB + (u32)(sizeof(CTRVtx) * ctVtx);
    const u32 uIB = (u32)pidxStage, uIE = uIB + (u32)(sizeof(INDEX_T) * ctIdx);
    ++stageDraws;
    if( uIB>=uVE && uIB-uVE<64) {
      if (stageBatch) CTR_StageQueue(uVB,uIE);
      else CTR_StageFlush(uVB,uIE);
    } else {
      CTR_StageFlushPending();
      CTR_StageFlush(uVB,uVE);
      CTR_StageFlush(uIB,uIE);
    }
  }


#if SAM_TEXCACHE_MODE == 2
  const u64 d2=ds?svcGetSystemTick():0;
  const unsigned words0=ds?gpuCmdBufOffset:0;
#endif
  // emit state + uniforms, then submit
  CTR_EmitState();
  CTR_UploadMatrices();
#if SAM_TEXCACHE_MODE == 2
  const u64 d3=ds?svcGetSystemTick():0;
#endif
  // SAM3DS B38 VISCHK v2: capture a genuine brush texture from a
  // big world batch (see the forward declaration above).
  CTR_VisChkNoteDrawBind( CTR_apBoundTex[0], ctVtx, pvStage);
  /* SAM3DS B40 SHDCENS (patch 47): emit-time census of every
   * world-armed draw while the marker is present -- the bound
   * object's identity and last-upload stamp, the staged UV
   * range and first vertex colour, the stage-ring offset and
   * the blend/modulation the emit just programmed. Run in the
   * full configuration and under passshd.txt and diffed: any
   * field that moves only when GF_SHD runs is the poison. */
  if( CTR_ShdCensMarkerPresent() && CTR_bWorldClipArmed && pvStage!=NULL) {
    static INDEX ctCensPrints = 0;
    if( ctCensPrints<700) {
      ctCensPrints++;
      CTRTexObj *ptxC = CTR_apBoundTex[0];
      FLOAT fs0=1e30f, fs1=-1e30f, ft0=1e30f, ft1=-1e30f;
      for( INDEX iv=0; iv<ctVtx; iv++) {
        if( pvStage[iv].s<fs0) fs0 = pvStage[iv].s;
        if( pvStage[iv].s>fs1) fs1 = pvStage[iv].s;
        if( pvStage[iv].t<ft0) ft0 = pvStage[iv].t;
        if( pvStage[iv].t>ft1) ft1 = pvStage[iv].t;
      }
      CPrintF( TRANS("SAM3DS B40 CENS #%d name=%d vtx=%d stageoff=%d blend=%d/%d mod=%d col0=(%d,%d,%d) s=[%d,%d] t=[%d,%d] (milli)\n"),
               (int)ctCensPrints,
               (int)((ptxC!=NULL)?(INDEX)ptxC->ulName:-1), (int)ctVtx,
               (int)((UBYTE*)pvStage - CTR_pubStage),
               (int)GFX_eBlendSrc, (int)GFX_eBlendDst,
               (int)GFX_iTexModulation[0],
               (int)(pvStage[0].cr*1000), (int)(pvStage[0].cg*1000),
               (int)(pvStage[0].cb*1000),
               (int)(fs0*1000), (int)(fs1*1000),
               (int)(ft0*1000), (int)(ft1*1000));
      if( ptxC!=NULL && ptxC->bAllocated) {
        CPrintF( TRANS("SAM3DS B40 CENS2 #%d data=%p updata=%p alloc=%dx%d lv=%d maxlv=%d uplv=%d lod=%08x param=%08x chk=%08x realloc=%d\n"),
                 (int)ctCensPrints, (void*)ptxC->tex.data, ptxC->pDataAtUpload,
                 (int)ptxC->pixAllocW, (int)ptxC->pixAllocH,
                 (int)ptxC->iLevels, (int)ptxC->tex.maxLevel,
                 (int)ptxC->iLastUpLevels, (unsigned)ptxC->tex.lodParam,
                 (unsigned)ptxC->tex.param,
                 (unsigned)(ptxC->bHasSrcChk ? ptxC->ulSrcChk : 0),
                 (int)ptxC->ctReallocs);
      }
    }
  }
  /* SAM3DS B39 BINDLOG (marker hudab.txt): shared-sequence
   * trace of every in-game CTR_SetTexture call and every draw
   * (see the matching print in CTR_SetTexture). The queued HUD
   * draws emit untextured although InitTexture binds first --
   * the interleaved sequence shows exactly what lands between
   * the bind and the draw. */
  if( CTR_HudABMarkerPresent() && CTR_bWorldClipArmed && CTR_bProjOrtho) {
    extern INDEX CTR_iBindLogSeq;
    if( CTR_iBindLogSeq<20000) {
      CTR_iBindLogSeq++;
      CTRTexObj *ptxB = CTR_apBoundTex[0];
      CPrintF( TRANS("SAM3DS B39 BINDLOG #%d DRAW bound=%d vtx=%d ortho=%d\n"),
        (int)CTR_iBindLogSeq, (int)((ptxB!=NULL)?(INDEX)ptxB->ulName:-1),
        (int)ctVtx, (int)(CTR_bProjOrtho?1:0));
    }
  }
  /* SAM3DS B39 HUD2D census (marker hudab.txt): every draw
   * submitted under the ORTHO projection after the world clip
   * armed (the in-game 2D phase), small batches only, deduped
   * by (texture, rect, first colour). The HUD green blocks
   * bypass CDrawPort::PutTexture/Fill (proven by HUDRECT: zero
   * in-game prints), so the census sits at the submission seam
   * where every 2D draw must pass. Rects are the staged
   * positions (DrawPort pixel coords under the ortho). */
  if( CTR_HudABMarkerPresent() && CTR_bWorldClipArmed && CTR_bProjOrtho
      && pvStage!=NULL && ctVtx>0 && ctVtx<=64) {
    static ULONG aulSeen[256];
    static INDEX ctSeen = 0;
    static INDEX ctPrints = 0;
    FLOAT fx0=1e30f, fy0=1e30f, fx1=-1e30f, fy1=-1e30f;
    for( INDEX iv=0; iv<ctVtx; iv++) {
      if( pvStage[iv].x<fx0) fx0 = pvStage[iv].x;
      if( pvStage[iv].x>fx1) fx1 = pvStage[iv].x;
      if( pvStage[iv].y<fy0) fy0 = pvStage[iv].y;
      if( pvStage[iv].y>fy1) fy1 = pvStage[iv].y;
    }
    CTRTexObj *ptx2 = CTR_apBoundTex[0];
    ULONG ulNm = (ptx2!=NULL) ? ptx2->ulName : 0;
    ULONG h = ulNm*2654435761UL;
    h = (h ^ (ULONG)(fx0*4.0f))*2654435761UL;
    h = (h ^ (ULONG)(fy0*4.0f))*2654435761UL;
    h = (h ^ (ULONG)(fx1*4.0f))*2654435761UL;
    h = (h ^ (ULONG)(fy1*4.0f))*2654435761UL;
    h = (h ^ (ULONG)(pvStage[0].cr*255.0f)) * 131UL;
    h = (h ^ (ULONG)(pvStage[0].cg*255.0f)) * 131UL;
    h = (h ^ (ULONG)(pvStage[0].cb*255.0f)) * 131UL;
    BOOL bSeen = FALSE;
    for( INDEX i2=0; i2<ctSeen; i2++) if( aulSeen[i2]==h) { bSeen = TRUE; break; }
    if( !bSeen) {
      if( ctSeen<256) aulSeen[ctSeen++] = h;
      if( ctPrints<240) {
        ctPrints++;
        CPrintF( TRANS("SAM3DS B39 HUD2D tex=%u dims=%dx%d lv=%d alloc=%d vtx=%d rect=(%.0f,%.0f)-(%.0f,%.0f) col0=(%.2f,%.2f,%.2f,%.2f) texmod=%d blend=%d/%d\n"),
          (unsigned)ulNm,
          (int)((ptx2!=NULL)?ptx2->pixW:0), (int)((ptx2!=NULL)?ptx2->pixH:0),
          (int)((ptx2!=NULL)?ptx2->iLevels:0), (int)((ptx2!=NULL && ptx2->bAllocated)?1:0),
          (int)ctVtx, fx0, fy0, fx1, fy1,
          pvStage[0].cr, pvStage[0].cg, pvStage[0].cb, pvStage[0].ca,
          (int)GFX_iTexModulation[0], (int)GFX_eBlendSrc, (int)GFX_eBlendDst);
      }
    }
  }
  if(!bPaged || CTR_slBoundDrawPage!=slPage) {
    C3D_BufInfo *pBuf=C3D_GetBufInfo();
    BufInfo_Init(pBuf);
    if(BufInfo_Add(pBuf,CTR_pubStage+slPage,sizeof(CTRVtx),3,0x210)!=0){
      CTR_slBoundDrawPage=~size_t(0);
      return;
    }
    CTR_slBoundDrawPage=bPaged?slPage:~size_t(0);
  }

  // patch 09 marker, Build 5: cap raised 8 -> 200 (see the upload
  // marker note; Build 4's log went blind at draw #8)
  static INDEX ctF1Draws = 0;
  if( ctF1Draws<200) {
    ctF1Draws++;
    CPrintF( TRANS("SAM3DS F1 draw vtx%d idx%d\n"), (int)ctVtx, (int)ctIdx);
  }

  // patch 14 CLIPLOG (Build 8, JK CLIPLOG style): for the first 32
  // draws, log the bound texture + state and the FIRST vertex's
  // clip-space position recomputed on CPU with the exact fold
  // CTR_UploadMatrices ships (tilt + z remap). All values are
  // milli-integers (x1000) -- CPrintF float support is not assumed.
  // Build 7 prediction for this log was z/w = +1000 (clipped);
  // Build 8 must show z/w = -1000 for the menu's z=0 vertices.
  static INDEX ctClipLog = 0;
  const BOOL bLogClip  = (ctClipLog<32);
  const BOOL bLogWorld = (CTR_bWorldClipArmed && CTR_ctWorldClip<8);
  if( bLogClip || bLogWorld) {
    if( bLogClip)  ctClipLog++;
    if( bLogWorld) CTR_ctWorldClip++;
    FLOAT afMVP[16];
    CTR_MtxMultiply( afMVP, CTR_afProj, CTR_afView);
    const FLOAT fA =  (GFX_fMaxDepthRange - GFX_fMinDepthRange) * 0.5f;
    const FLOAT fB =  (GFX_fMinDepthRange + GFX_fMaxDepthRange) * 0.5f - 1.0f;
    const GFXVertex4 &v0 = CTR_pvtxArray[0];
    const FLOAT fCx =  afMVP[1*4+0]*v0.x + afMVP[1*4+1]*v0.y + afMVP[1*4+2]*v0.z + afMVP[1*4+3];
    const FLOAT fCy = -(afMVP[0*4+0]*v0.x + afMVP[0*4+1]*v0.y + afMVP[0*4+2]*v0.z + afMVP[0*4+3]);
    const FLOAT fCz =  fA*(afMVP[2*4+0]*v0.x + afMVP[2*4+1]*v0.y + afMVP[2*4+2]*v0.z + afMVP[2*4+3])
                     + fB*(afMVP[3*4+0]*v0.x + afMVP[3*4+1]*v0.y + afMVP[3*4+2]*v0.z + afMVP[3*4+3]);
    const FLOAT fCw =  afMVP[3*4+0]*v0.x + afMVP[3*4+1]*v0.y + afMVP[3*4+2]*v0.z + afMVP[3*4+3];
    CTRTexObj *ptxLog = CTR_apBoundTex[0];
    if( bLogClip) {
      CPrintF( TRANS("SAM3DS B21 CLIPLOG tex=%u alloc=%d texon=%d dtest=%d cull=%d v0=(%d,%d,%d) clip=(%d,%d,%d,%d) z/w=%d (milli)\n"),
               (unsigned)(ptxLog!=NULL ? ptxLog->ulName : 0),
               (int)(ptxLog!=NULL && ptxLog->bAllocated),
               (int)GFX_abTexture[0], (int)GFX_bDepthTest, (int)GFX_eCullFace,
               (int)(v0.x*1000), (int)(v0.y*1000), (int)(v0.z*1000),
               (int)(fCx*1000), (int)(fCy*1000), (int)(fCz*1000), (int)(fCw*1000),
               (int)((fCw!=0.0f ? fCz/fCw : 0.0f)*1000));
    }
    if( bLogWorld) {
      // patch 17: same numbers under the WORLDCLIP tag for the first
      // draws after the first RenderScene (level geometry): a
      // perspective vertex must show z/w in (-1000, 0).
      // Build 18 (patch 24; texture-verdict spec section 4): the same
      // line now also carries vertex 0's staged texcoords (the exact
      // floats the shader will sample through), texture-matrix row 3,
      // and the bound texture's upload-time src00/srcCC texels -- the
      // one line that discriminates all three lavender mechanisms
      // (upload content vs projective collapse vs late-pass overwrite)
      // in a single run. Same 8-draw budget; nothing else changes.
      // Build 19: the new fields go on a SEPARATE WORLDCLIP2
      // line, deliberately NOT appended here -- CTString::VPrintF
      // formats into a static buffer that only grows on a -1
      // return (MSVC semantics); newlib's vsnprintf returns the
      // needed length instead, so an over-long single line is
      // silently truncated (proven in the first B19 Azahar
      // smoke: this line's tail vanished at ~256-360 chars,
      // varying with the buffer's growth history). Each line
      // stays well under that.
      CPrintF( TRANS("SAM3DS B21 WORLDCLIP tex=%u alloc=%d texon=%d dtest=%d cull=%d v0=(%d,%d,%d) clip=(%d,%d,%d,%d) z/w=%d uv0=(%d,%d,%d,%d) texmtx3=(%d,%d,%d,%d) src00=(%d,%d,%d) srcCC=(%d,%d,%d) (milli)\n"),
               (unsigned)(ptxLog!=NULL ? ptxLog->ulName : 0),
               (int)(ptxLog!=NULL && ptxLog->bAllocated),
               (int)GFX_abTexture[0], (int)GFX_bDepthTest, (int)GFX_eCullFace,
               (int)(v0.x*1000), (int)(v0.y*1000), (int)(v0.z*1000),
               (int)(fCx*1000), (int)(fCy*1000), (int)(fCz*1000), (int)(fCw*1000),
               (int)((fCw!=0.0f ? fCz/fCw : 0.0f)*1000),
               (int)(pvStage[0].s*1000), (int)(pvStage[0].t*1000),
               (int)(pvStage[0].r*1000), (int)(pvStage[0].q*1000),
               (int)(CTR_afTexMtx[0][12]*1000), (int)(CTR_afTexMtx[0][13]*1000),
               (int)(CTR_afTexMtx[0][14]*1000), (int)(CTR_afTexMtx[0][15]*1000),
               (int)(ptxLog!=NULL && ptxLog->bHasSrcTexels ? ptxLog->ubSrc00[0] : -1),
               (int)(ptxLog!=NULL && ptxLog->bHasSrcTexels ? ptxLog->ubSrc00[1] : -1),
               (int)(ptxLog!=NULL && ptxLog->bHasSrcTexels ? ptxLog->ubSrc00[2] : -1),
               (int)(ptxLog!=NULL && ptxLog->bHasSrcTexels ? ptxLog->ubSrcCC[0] : -1),
               (int)(ptxLog!=NULL && ptxLog->bHasSrcTexels ? ptxLog->ubSrcCC[1] : -1),
               (int)(ptxLog!=NULL && ptxLog->bHasSrcTexels ? ptxLog->ubSrcCC[2] : -1));
      // Build 19 fetch discriminators, second line: staged UVs
      // of vertices 1 and 2 (a one-vertex sample cannot
      // distinguish constant-UV from per-vertex UV delivery),
      // texture modulation, blend factors, capture checksum.
      CPrintF( TRANS("SAM3DS B21 WORLDCLIP2 tex=%u uv1=(%d,%d,%d,%d) uv2=(%d,%d,%d,%d) texmod=%d blend=%d/%d chk=%08x (milli)\n"),
               (unsigned)(ptxLog!=NULL ? ptxLog->ulName : 0),
               (int)(ctVtx>1 ? pvStage[1].s*1000 : -9999), (int)(ctVtx>1 ? pvStage[1].t*1000 : -9999),
               (int)(ctVtx>1 ? pvStage[1].r*1000 : -9999), (int)(ctVtx>1 ? pvStage[1].q*1000 : -9999),
               (int)(ctVtx>2 ? pvStage[2].s*1000 : -9999), (int)(ctVtx>2 ? pvStage[2].t*1000 : -9999),
               (int)(ctVtx>2 ? pvStage[2].r*1000 : -9999), (int)(ctVtx>2 ? pvStage[2].q*1000 : -9999),
               (int)GFX_iTexModulation[0], (int)GFX_eBlendSrc, (int)GFX_eBlendDst,
               (unsigned)(ptxLog!=NULL && ptxLog->bHasSrcChk ? ptxLog->ulSrcChk : 0));
    }
  }
  // (patch 17: the GX budget check that used to sit here moved to the
  // top of this function -- lane B item B3)
  C3D_DrawElements( GPU_TRIANGLES, ctIdx, C3D_UNSIGNED_SHORT, pidxStage);
#if SAM_TEXCACHE_MODE == 2
  if(ds) {
    const auto d4=svcGetSystemTick(); auto &r=samDSubmit;
    ++r.draws;r.verts+=ctVtx;r.idx+=ctIdx;
    if(gpuCmdBufOffset>=words0)r.words+=gpuCmdBufOffset-words0;else ++r.bad;
    r.first+=d1-d0;r.stage+=d2-d1;r.emit+=d3-d2;r.submit+=d4-d3;
  }
#endif
  // Build 18 (patch 24): book the draw. Through Build 17 this call
  // was invisible to the GX budget (no CTR_GxSubmit), which is how a
  // draw flood filled the command buffer unmeasured -- see
  // CTR_GxBookDraw in Gfx_CTR.cpp.
  CTR_GxBookDraw();
  // SAM3DS B38 DRAIN A/B (marker sdmc:/sam3ds/drain.txt): fully
  // drain the submission pipeline after every world-armed draw --
  // FrameSplit submits every pending command, then the queue wait
  // blocks until the GPU has EXECUTED all of it (the B25 fence's
  // own wait, without the rewind and without a frame swap). No
  // staged block or command can then be recycled under a draw
  // that has not executed yet.
  if( CTR_bWorldClipArmed && CTR_DrainMarkerPresent()) {
    if( __C3D_Context.entries!=NULL) {
      C3D_FrameSplit( 0);
      gxCmdQueueWait( &__C3D_Context,
        (s64)(SYSCLOCK_ARM11/1000) * 500);
    }
    CTR_ctDrainSyncs++;
    if( CTR_ctDrainSyncs<=4 || (CTR_ctDrainSyncs%300)==0) {
      CPrintF( TRANS("SAM3DS B38 DRAIN sync #%d\n"),
               (int)CTR_ctDrainSyncs);
    }
  }
  Sam3DSWitnessStamp( SAM3DS_WP_SUBMIT);   // SAM3DS B31: witness

  // patch 10/F2: serialise the first draw submission of the first
  // frame (a GX queue invariant tripped by async overlap can then
  // not hide inside the first frame's submission burst)
  static BOOL bF2DrawSynced = FALSE;
  if( CTR_bFirstFrame && !bF2DrawSynced) {
    bF2DrawSynced = TRUE;
    C3D_FrameSync();
  }
}


/* ------------------------------------------------------------------ */
/* textures                                                            */
/*                                                                     */
/* Build 3 simplification (documented in the design doc): EVERY engine */
/* format is stored as GPU_RGBA8. The TS format codes are private to  */
/* this backend, the pix-ratio functions consistently report 4, and   */
/* one conversion path serves all textures. A format-fidelity pass    */
/* (RGB565 / RGBA5551 / LA8) is a later memory optimisation.          */
/* ------------------------------------------------------------------ */

// our own _tpCurrent (the OGL one is file-static to its textures TU)
static CTexParams *_tpCurrentCTR = NULL;
static BOOL CTR_bNPOTWarned = FALSE;

// Morton (Z-order) index within an 8x8 tile
static unsigned CTR_MortonIndex( unsigned x, unsigned y)
{
  return ((x & 1) << 0) | ((y & 1) << 1) | ((x & 2) << 1)
       | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

// swizzle one linear level (pixStageW x pixStageH RGBA8, both multiples
// of 8) into PICA tiled layout; slDst is citro3d's authoritative level
// size and bounds the tile count
//
// Patch 17 (Build 11, lane-a-mirror-inquest.md SS3): ROW REVERSAL. PICA's
// tiled layout is sampled with tiled row 0 at the FAR end of the t axis
// (Citra's founding rasterizer commit: "Textures seem to be laid out
// flipped vertically"); SE's source buffers are top-first (row 0 = image
// top, t=0 at the screen-top vertex), so the source row must be reversed
// at BOTH granularities (tile row and within-tile row) while tiling --
// a full row reversal of the level: dest row r takes source row
// (pixStageH-1-r). Engine UVs are NOT touched; the fix belongs in the
// upload layout, exactly where SE's top-first convention diverges from
// the GL-bottom-first convention JK's identical swizzle is correct for.
static void CTR_SwizzleLevel( UBYTE *pubDst, size_t slDst, const UBYTE *pubSrcLin,
                              PIX pixStageW, PIX pixStageH)
{
  const size_t slTile = 64*4;   // 8x8 RGBA8
  memset( pubDst, 0, slDst);
  const size_t ctTiles = slDst / slTile;
  const PIX ctTilesX = pixStageW/8;
  const PIX ctTilesY = pixStageH/8;
  for( size_t t=0; t<ctTiles; t++) {
    const PIX tx = (PIX)(t % ctTilesX);
    const PIX ty = (PIX)(t / ctTilesX);
    if( ty >= ctTilesY) break;
    const PIX sty = ctTilesY-1 - ty;            // tile rows bottom-up
    UBYTE *pubTile = pubDst + t*slTile;
    for( INDEX y=0; y<8; y++) {
      for( INDEX x=0; x<8; x++) {
        memcpy( pubTile + CTR_MortonIndex(x, y)*4,
                pubSrcLin + ((sty*8 + (7-y))*pixStageW + (tx*8+x))*4, 4);
      }
    }
  }
}

// Tile directly into newly allocated linear texture storage. Source
// is unpadded engine RGBA; REV gives the GPU's ABGR byte order. Every
// tile slot is written exactly once, including edge-clamped NPOT axes.
static void CTR_TileEngineRGBA( u32 *puDst, const u32 *puSrc,
                                PIX pixSW, PIX pixSH, PIX pixLW, PIX pixLH)
{
  static const unsigned char axMorton[8] = {0,1,4,5,16,17,20,21};
  static const unsigned char ayMorton[8] = {0,2,8,10,32,34,40,42};
  for( PIX ty=0; ty<pixLH; ty+=8) {
    for( PIX tx=0; tx<pixLW; tx+=8, puDst+=64) {
      for( PIX y=0; y<8; ++y) {
        const PIX sy = Min( pixSH-1, pixLH-1-ty-y);
        const u32 *puRow = puSrc + (size_t)sy*pixSW;
        if( tx+7 < pixSW) {
          for( PIX x=0; x<8; ++x) {
            puDst[ayMorton[y]+axMorton[x]] = __builtin_bswap32(puRow[tx+x]);
          }
        } else {
          for( PIX x=0; x<8; ++x) {
            puDst[ayMorton[y]+axMorton[x]] = __builtin_bswap32(puRow[Min(tx+x,pixSW-1)]);
          }
        }
      }
    }
  }
}

static CTRTexObj *CTR_FindTex( ULONG ulName)
{
  if( ulName==0) return NULL;
  const unsigned iHint = ulName & (CTR_ctTexHints-1);
  const unsigned iSlot1 = CTR_aiTexHintSlot[iHint];
  if( iSlot1!=0 && CTR_aTex[iSlot1-1].ulName==ulName)
    return &CTR_aTex[iSlot1-1];
  for( INDEX i=0; i<CTR_MAXTEXTURES; i++) {
    if( CTR_aTex[i].ulName==ulName) {
      CTR_aiTexHintSlot[iHint] = (u16)(i+1);
      return &CTR_aTex[i];
    }
  }
  return NULL;
}

/* SAM3DS B37 (patch 44): the allocation receipt behind the
 * frame-free guard in CTextureData::SetAsCurrent -- see
 * TexPrep_CTR.h for the contract. bAllocated is set only
 * inside UploadTexture_CTR after C3D_TexInitWithParams
 * succeeds, so this reads TRUE exactly when an upload of
 * this name landed in the backend. */
BOOL Sam3DSBackendTextureAllocated( ULONG ulTexObject)
{
  CTRTexObj *ptx = CTR_FindTex( ulTexObject);
  return (ptx!=NULL && ptx->bAllocated);
}

static CTRTexObj *CTR_CreateTexEntry( ULONG ulName)
{
  for( INDEX i=CTR_iFirstPossibleFree; i<CTR_MAXTEXTURES; i++) {
    if( CTR_aTex[i].ulName==0) {
      memset( &CTR_aTex[i], 0, sizeof(CTRTexObj));
      CTR_iFirstPossibleFree = i+1;
      CTR_aTex[i].ulName = ulName;
      CTR_aiTexHintSlot[ulName & (CTR_ctTexHints-1)] = (u16)(i+1);
      return &CTR_aTex[i];
    }
  }
  return NULL;
}

/* SAM3DS B40 SHDCENS (patch 47): read one registry object's
 * emit-time identity + last-upload stamp for the engine-side
 * census in RSRenderSHD. Returns FALSE when the name is not in
 * the registry (the object the draw sampled is then not an
 * engine texture at all -- itself a verdict). */
BOOL CTR_GetTexStamp( ULONG ulName, INDEX *piAllocW, INDEX *piAllocH,
                      INDEX *piLv, INDEX *piMaxLv, ULONG *pulLodParam,
                      ULONG *pulParam, void **ppData, ULONG *pulChk,
                      INDEX *piRealloc, INDEX *piUpLv, void **ppUpData)
{
  CTRTexObj *ptx = CTR_FindTex( ulName);
  if( ptx==NULL || !ptx->bAllocated) return FALSE;
  *piAllocW = ptx->pixAllocW;  *piAllocH = ptx->pixAllocH;
  *piLv     = ptx->iLevels;    *piMaxLv  = (INDEX)ptx->tex.maxLevel;
  *pulLodParam = (ULONG)ptx->tex.lodParam;
  *pulParam    = (ULONG)ptx->tex.param;
  *ppData      = (void*)ptx->tex.data;
  *pulChk      = ptx->bHasSrcChk ? ptx->ulSrcChk : 0;
  *piRealloc   = ptx->ctReallocs;
  *piUpLv      = ptx->iLastUpLevels;
  *ppUpData    = ptx->pDataAtUpload;
  return TRUE;
}

/* ------------------------------------------------------------------ */
/* patch 15 (Build 9) TESTQUAD probe -- the identity-MVP discriminator */
/*                                                                     */
/* Build 8's CLIPLOG proved the CPU-side clip math correct, yet the   */
/* hardware screen is the green Fill + one small dark artifact. This  */
/* probe bypasses EVERYTHING upstream: it draws two quads whose       */
/* vertices are already in PICA clip space under a hard-coded         */
/* IDENTITY MVP written straight into the uniform, with all render    */
/* state set explicitly here. Called from CTR_EndFrame (Gfx_CTR.cpp)  */
/* BEFORE C3D_FrameEnd -- i.e. after ALL engine draws of the frame    */
/* have been submitted, which no hook inside ctr_DrawElements can     */
/* guarantee. Runs for the first ~120 frames only.                    */
/*                                                                     */
/* No state is saved or restored, deliberately: every piece of state  */
/* touched below is re-emitted by the next engine draw anyway --      */
/* CTR_EmitState() re-issues cull, depth test + write mask, alpha     */
/* test, alpha blend and TEV stage 0 (+ the texture bind when the     */
/* draw is textured), CTR_UploadMatrices() re-writes both uniforms,   */
/* and ctr_DrawElements re-inits BufInfo -- all verified against the  */
/* code above. The one apparent exception is the texture bind on an   */
/* untextured draw (CTR_EmitState does not unbind), but an untextured */
/* draw's TEV is REPLACE on GPU_PRIMARY_COLOR, which never samples    */
/* texture 0, so a stale bind is inert.                               */
/* ------------------------------------------------------------------ */

// one staged quad: 4 verts (CTRVtx) + 6 indices, drawn with the state
// the caller has just set explicitly.
static void CTR_TestQuadDraw( const CTRVtx *pavQuad, BOOL bTextured, CTRTexObj *ptx)
{
  // patch 17 (lane B, B2): reserve the combined vertex+index footprint
  // first -- the same split-alloc rewind hazard as ctr_DrawElements.
  CTR_StageEnsure( sizeof(CTRVtx) * 4 + sizeof(INDEX_T) * 6);
  CTRVtx *pvStage = (CTRVtx*)CTR_StageAlloc( sizeof(CTRVtx) * 4);
  if( pvStage==NULL) return;
  memcpy( pvStage, pavQuad, sizeof(CTRVtx) * 4);
  GSPGPU_FlushDataCache( pvStage, sizeof(CTRVtx) * 4);

  static const INDEX_T aidxQuad[6] = { 0, 1, 2, 2, 3, 0 };
  INDEX_T *pidxStage = (INDEX_T*)CTR_StageAlloc( sizeof(INDEX_T) * 6);
  if( pidxStage==NULL) return;
  memcpy( pidxStage, aidxQuad, sizeof(INDEX_T) * 6);
  GSPGPU_FlushDataCache( pidxStage, sizeof(INDEX_T) * 6);

  // state shared by both quads: set EVERYTHING the draw depends on
  CTR_InvalidateDrawState();
  C3D_CullFace( GPU_CULL_NONE);
  C3D_DepthTest( false, GPU_ALWAYS,
                 (GPU_WRITEMASK)(GPU_WRITE_RED|GPU_WRITE_GREEN|GPU_WRITE_BLUE|GPU_WRITE_ALPHA));
  C3D_AlphaTest( false, GPU_ALWAYS, 0);
  C3D_AlphaBlend( GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);

  // identity MVP + identity texture matrix, written directly into the
  // uniforms via NAMED C3D_Mtx fields (unit rows in the folded space:
  // the vertices below ARE clip coordinates, w=1)
  C3D_Mtx mtxIdent;
  for( INDEX i=0; i<4; i++) {
    mtxIdent.r[i].x = (i==0) ? 1.0f : 0.0f;
    mtxIdent.r[i].y = (i==1) ? 1.0f : 0.0f;
    mtxIdent.r[i].z = (i==2) ? 1.0f : 0.0f;
    mtxIdent.r[i].w = (i==3) ? 1.0f : 0.0f;
  }
  C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocMVP, &mtxIdent);
  C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocTexMtx, &mtxIdent);

  C3D_TexEnv env;
  C3D_TexEnvInit( &env);
  if( bTextured) {
    CTR_ForeignTexBind( 0, &ptx->tex);
    C3D_TexEnvSrc( &env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc( &env, C3D_Both, GPU_MODULATE);
  } else {
    C3D_TexEnvSrc( &env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc( &env, C3D_Both, GPU_REPLACE);
  }
  C3D_SetTexEnv( 0, &env);

  C3D_BufInfo *pBuf = C3D_GetBufInfo();
  BufInfo_Init( pBuf);
  BufInfo_Add( pBuf, pvStage, sizeof(CTRVtx), 3, 0x210);
  C3D_DrawElements( GPU_TRIANGLES, 6, C3D_UNSIGNED_SHORT, pidxStage);
  CTR_GxSubmit( 1, CTR_GXSUB_DRAW);
}

/* ------------------------------------------------------------------ */
/* patch 17 (Build 11) ORIENT probe -- replaces TESTQUAD. Design:     */
/* lane-a-mirror-inquest.md SS6/SS7. ONE procedural 64x64 texture     */
/* (quadrants TL red / TR green / BL blue / BR white, a black right-  */
/* pointing arrow in the top half, a black F in the bottom half --    */
/* every axis transform of it is distinguishable at a glance),        */
/* uploaded through the production seam (generate -> set -> upload),  */
/* drawn by THREE quads that add one pipeline layer each:             */
/*   Q1 sampler only (direct C3D, identity uniforms, hard UVs)        */
/*   Q2 + wrapper staging (ctr_DrawElements, TESTQUAD UV assignment)  */
/*   Q3 + engine UV generation (PutTexture's assignment + 0.25px      */
/*      inset, replicated at the wrapper seam -- a live CDrawPort is  */
/*      not safely reachable at the EndFrame seam; DrawPort.cpp's     */
/*      fill itself was audited GL-standard in the inquest SS1c)      */
/* A correct pipeline shows all three quads identically: TL red, TR   */
/* green, BL blue, BR white, arrow pointing right, F upright. Any     */
/* flip names its layer via the inquest's outcome table. Runs for     */
/* the first ~120 frames, at the same EndFrame seam TESTQUAD used.    */
/* ------------------------------------------------------------------ */

static ULONG  CTR_ulOrientTexName = 0;    // registry name (0 = not built)
static ULONG *CTR_pulOrientData = NULL;   // source buffer incl. mip chain
static BOOL   CTR_bOrientReady = FALSE;

// defined further down (the texture section); the probe builds its
// texture through it.
static void ctr_GenerateTexture( ULONG &ulTexObject);

static ULONG CTR_OrientCRC32( const UBYTE *pubData, size_t slLen)
{
  ULONG ulCRC = 0xFFFFFFFF;
  for( size_t i=0; i<slLen; i++) {
    ulCRC ^= pubData[i];
    for( INDEX k=0; k<8; k++) {
      ulCRC = (ulCRC & 1) ? ((ulCRC >> 1) ^ 0xEDB88320) : (ulCRC >> 1);
    }
  }
  return ulCRC ^ 0xFFFFFFFF;
}

// one texel of the procedural pattern, image coords (x right, y down,
// row 0 = top -- SE's top-first source convention). Bytes R,G,B,A.
static void CTR_OrientTexel( INDEX x, INDEX y, UBYTE *pubRGBA)
{
  // quadrant base
  UBYTE ubR = 255, ubG = 255, ubB = 255;                    // BR white
  if( x<32 && y<32)      { ubR = 255; ubG = 0;   ubB = 0;   }  // TL red
  else if( x>=32 && y<32)  { ubR = 0;   ubG = 255; ubB = 0;   }  // TR green
  else if( x<32 && y>=32)  { ubR = 0;   ubG = 0;   ubB = 255; }  // BL blue
  // arrow (top half): shaft + triangular head, black
  BOOL bMark = FALSE;
  if( y>=13 && y<18 && x>=6 && x<44) bMark = TRUE;              // shaft
  if( x>=44 && x<56) {
    const INDEX iHH = (56-x)*2/3;
    if( y>=15-iHH && y<=15+iHH) bMark = TRUE;                   // head
  }
  // F (bottom half): vertical bar + top bar + middle bar, black
  if( x>=40 && x<44 && y>=36 && y<60) bMark = TRUE;
  if( x>=40 && x<58 && y>=36 && y<40) bMark = TRUE;
  if( x>=40 && x<54 && y>=46 && y<49) bMark = TRUE;
  if( bMark) { ubR = 0; ubG = 0; ubB = 0; }
  pubRGBA[0] = ubR; pubRGBA[1] = ubG; pubRGBA[2] = ubB; pubRGBA[3] = 255;
}

static void CTR_BuildOrientTexture(void)
{
  // source buffer with the full mip chain (64..1), texels concatenated
  // level by level -- the layout UploadTexture_CTR walks.
  const INDEX ctTexels = 64*64 + 32*32 + 16*16 + 8*8 + 4*4 + 2*2 + 1;
  CTR_pulOrientData = (ULONG*)malloc( (size_t)ctTexels * 4);
  if( CTR_pulOrientData==NULL) return;
  UBYTE *pubAll = (UBYTE*)CTR_pulOrientData;
  for( INDEX y=0; y<64; y++) {
    for( INDEX x=0; x<64; x++) {
      CTR_OrientTexel( x, y, pubAll + ((size_t)y*64 + x)*4);
    }
  }
  // box-downsample each level from the previous ((sum+2)/4 per channel)
  size_t slOffPrev = 0;
  for( INDEX iSize=64; iSize>1; iSize/=2) {
    const INDEX iHalf = iSize/2;
    const size_t slOffCur = slOffPrev + (size_t)iSize*iSize*4;
    for( INDEX y=0; y<iHalf; y++) {
      for( INDEX x=0; x<iHalf; x++) {
        for( INDEX c=0; c<4; c++) {
          const INDEX iSum =
              pubAll[slOffPrev + ((size_t)(2*y  )*iSize + 2*x  )*4 + c]
            + pubAll[slOffPrev + ((size_t)(2*y  )*iSize + 2*x+1)*4 + c]
            + pubAll[slOffPrev + ((size_t)(2*y+1)*iSize + 2*x  )*4 + c]
            + pubAll[slOffPrev + ((size_t)(2*y+1)*iSize + 2*x+1)*4 + c];
          pubAll[slOffCur + ((size_t)y*iHalf + x)*4 + c] = (UBYTE)((iSum+2)/4);
        }
      }
    }
    slOffPrev = slOffCur;
  }

  // production seam: generate a registry name, bind it, upload.
  ULONG ulName = 0;
  ctr_GenerateTexture( ulName);
  if( ulName==0) return;
  CTR_ulOrientTexName = ulName;   // arms the ORIENT src/stg upload hook
  GFX_iActiveTexUnit = 0;
  CTexParams tpLocal = _tpGlobal[0];
  tpLocal.tp_bSingleMipmap = FALSE;   // we provide the full chain
  CTR_SetTexture( ulName, tpLocal);
  // (format: CTR_TF_RGBA8 is the value TS.ts_tfRGBA8 carries under
  // GAT_CTR -- DetermineSupportedTextureFormats fills it from these)
  UploadTexture_CTR( CTR_pulOrientData, 64, 64, CTR_TF_RGBA8, FALSE);

  CTRTexObj *ptx = CTR_FindTex( ulName);
  if( ptx==NULL || !ptx->bAllocated) { CTR_ulOrientTexName = 0; return; }
  CTR_bOrientReady = TRUE;
  CPrintF( TRANS("SAM3DS B21 ORIENT tex=%u size=64x64 crc=%08x\n"),
           (unsigned)ulName,
           (unsigned)CTR_OrientCRC32( pubAll, 64*64*4));
}

// ORIENTLOG item 3: the four staged vertices of one probe quad
// (milli-integers), first 4 probe frames only.
static void CTR_OrientDrawLog( INDEX iQuad, const CTRVtx *pavQuad)
{
  for( INDEX i=0; i<4; i++) {
    CPrintF( TRANS("SAM3DS B21 ORIENTDRAW q=%d v%d pos=(%d,%d,%d) uv=(%d,%d) tex=%u\n"),
             (int)iQuad, (int)i,
             (int)(pavQuad[i].x*1000), (int)(pavQuad[i].y*1000), (int)(pavQuad[i].z*1000),
             (int)(pavQuad[i].s*1000), (int)(pavQuad[i].t*1000),
             (unsigned)CTR_ulOrientTexName);
  }
}

void CTR_OrientProbe(void)
{
  if( !CTR_bC3DInit || !CTR_bInFrame) return;
  static INDEX ctOrientFrames = 0;
  if( ctOrientFrames>=120) return;
  ctOrientFrames++;

  // Build 19 ORIENT stale-bind fix (verdict Build 19 item 2(b)):
  // the probe binds its own texture on unit 0 (build + Q2/Q3) and
  // Build 18 left that bind in place at frame end, so the next
  // engine draw/upload that did not re-set its texture inherited
  // the probe texture. Save the engine's unit-0 bind now and
  // restore it on EVERY exit from this function.
  CTRTexObj *ptxSavedBind = CTR_apBoundTex[0];
  if( !CTR_bOrientReady) CTR_BuildOrientTexture();
  CTRTexObj *ptx = CTR_bOrientReady ? CTR_FindTex( CTR_ulOrientTexName) : NULL;
  if( ptx==NULL || !ptx->bAllocated) {
    CPrintF( TRANS("SAM3DS B21 ORIENT frame=%d quads=0 tex=%u\n"),
             (int)ctOrientFrames, (unsigned)CTR_ulOrientTexName);
    CTR_apBoundTex[0] = ptxSavedBind;
    if( ptxSavedBind!=NULL && ptxSavedBind->bAllocated) CTR_ForeignTexBind( 0, &ptxSavedBind->tex);
    return;
  }
  const BOOL bLogDraws = (ctOrientFrames<=4);

  // Q1 -- sampler only: direct C3D via the TESTQUAD draw helper,
  // identity MVP + identity texmtx, hard-coded UVs (0,0),(1,0),
  // (1,1),(0,1) in TESTQUAD's vertex order.
  static const CTRVtx avQ1[4] = {
    { -0.95f, -0.35f, -0.5f,   0,0,0,1,   1,1,1,1 },
    { -0.38f, -0.35f, -0.5f,   1,0,0,1,   1,1,1,1 },
    { -0.38f,  0.45f, -0.5f,   1,1,0,1,   1,1,1,1 },
    { -0.95f,  0.45f, -0.5f,   0,1,0,1,   1,1,1,1 },
  };
  CTR_TestQuadDraw( avQ1, TRUE, ptx);
  if( bLogDraws) CTR_OrientDrawLog( 1, avQ1);

  // Q2/Q3 -- through the wrapper: bind the probe texture on unit 0
  // via the backend's own set-texture seam, texture on, white arrays.
  GFX_iActiveTexUnit = 0;
  CTexParams tpLocal = _tpGlobal[0];
  CTR_SetTexture( CTR_ulOrientTexName, tpLocal);
  ctr_EnableTexture();

  static GFXVertex4 avVtx[4];
  static GFXTexCoord avTex[4];
  static GFXColor avCol[4];
  for( INDEX i=0; i<4; i++) avCol[i] = GFXColor( (COLOR)0xFFFFFFFF);

  // Q2 -- wrapper staging, TESTQUAD's UV assignment (starting at the
  // screen top-left, clockwise), drawport pixel coords.
  avVtx[0].x = 150; avVtx[0].y = 75;  avVtx[0].z = 0;
  avVtx[1].x = 215; avVtx[1].y = 75;  avVtx[1].z = 0;
  avVtx[2].x = 215; avVtx[2].y = 155; avVtx[2].z = 0;
  avVtx[3].x = 150; avVtx[3].y = 155; avVtx[3].z = 0;
  avTex[0].uv.u = 0; avTex[0].uv.v = 0;
  avTex[1].uv.u = 1; avTex[1].uv.v = 0;
  avTex[2].uv.u = 1; avTex[2].uv.v = 1;
  avTex[3].uv.u = 0; avTex[3].uv.v = 1;
  ctr_SetVertexArray( avVtx, 4);
  ctr_SetTexCoordArray( avTex, FALSE);
  ctr_SetColorArray( avCol);
  ctr_DrawElements( 6, NULL);
  if( bLogDraws) {
    CTRVtx avLog[4];
    for( INDEX i=0; i<4; i++) {
      avLog[i].x = avVtx[i].x; avLog[i].y = avVtx[i].y; avLog[i].z = avVtx[i].z;
      avLog[i].s = avTex[i].uv.u; avLog[i].t = avTex[i].uv.v;
      avLog[i].r = 0; avLog[i].q = 1;
      avLog[i].cr = avLog[i].cg = avLog[i].cb = avLog[i].ca = 1;
    }
    CTR_OrientDrawLog( 2, avLog);
  }

  // Q3 -- engine UV generation: CDrawPort::PutTexture's assignment
  // (DrawPort.cpp: v0=(U0,V0) top-left, v1=(U0,V1) bottom-left,
  // v2=(U1,V1) bottom-right, v3=(U1,V0) top-right) WITH its 0.25px
  // inset for full textures (0.25/64), replicated at this seam.
  const FLOAT fIn = 0.25f/64.0f;
  avVtx[0].x = 235; avVtx[0].y = 75;  avVtx[0].z = 0;
  avVtx[1].x = 235; avVtx[1].y = 155; avVtx[1].z = 0;
  avVtx[2].x = 300; avVtx[2].y = 155; avVtx[2].z = 0;
  avVtx[3].x = 300; avVtx[3].y = 75;  avVtx[3].z = 0;
  avTex[0].uv.u = fIn;       avTex[0].uv.v = fIn;
  avTex[1].uv.u = fIn;       avTex[1].uv.v = 1-fIn;
  avTex[2].uv.u = 1-fIn;     avTex[2].uv.v = 1-fIn;
  avTex[3].uv.u = 1-fIn;     avTex[3].uv.v = fIn;
  ctr_SetVertexArray( avVtx, 4);
  ctr_SetTexCoordArray( avTex, FALSE);
  ctr_SetColorArray( avCol);
  ctr_DrawElements( 6, NULL);
  if( bLogDraws) {
    CTRVtx avLog[4];
    for( INDEX i=0; i<4; i++) {
      avLog[i].x = avVtx[i].x; avLog[i].y = avVtx[i].y; avLog[i].z = avVtx[i].z;
      avLog[i].s = avTex[i].uv.u; avLog[i].t = avTex[i].uv.v;
      avLog[i].r = 0; avLog[i].q = 1;
      avLog[i].cr = avLog[i].cg = avLog[i].cb = avLog[i].ca = 1;
    }
    CTR_OrientDrawLog( 3, avLog);
  }

  // ORIENTLOG item 4: per-frame heartbeat -- a quad missing from the
  // photo is distinguishable from a draw missing from the log.
  CPrintF( TRANS("SAM3DS B21 ORIENT frame=%d quads=3 tex=%u\n"),
           (int)ctOrientFrames, (unsigned)CTR_ulOrientTexName);
  // Build 19: restore the engine's unit-0 bind (see the save at
  // this function's entry) -- pointer AND GPU bind, so neither
  // CTR_EmitState's next read nor the sampler sees the probe.
  CTR_apBoundTex[0] = ptxSavedBind;
  if( ptxSavedBind!=NULL && ptxSavedBind->bAllocated) CTR_ForeignTexBind( 0, &ptxSavedBind->tex);
}

/* ------------------------------------------------------------------ */
/* SAM3DS B36 (patch 43, C2 bars arm): authored colour bars.           */
/*                                                                     */
/* Six untextured quads of known colour drawn into the production      */
/* target at the CTR_EndFrame seam (the SAMPLERCHK pattern),           */
/* while the witness shot thread's colour probe holds the arm.         */
/* The window is bounded (180 frames) and the probe releases it        */
/* early; the bars therefore exist across several presented            */
/* frames, so the shot thread's two captures (arm-A flags and          */
/* present-identical flags, back-to-back) both read bars frames.       */
/* Bar i spans drawport x [8+i*64, 56+i*64], y [60, 180]; the          */
/* census window sits inside it (see Gfx_CTR.cpp).                     */
/* ------------------------------------------------------------------ */
static INDEX CTR_iColourBarsFramesLeft = 0;
static BOOL  CTR_bColourBarsPresented = FALSE;
void CTR_ColourBarsArm(void)
{
  CTR_iColourBarsFramesLeft = 180;
  CTR_bColourBarsPresented = FALSE;
}
BOOL CTR_ColourBarsDrawn(void) { return CTR_bColourBarsPresented; }
void CTR_ColourBarsRelease(void) { CTR_iColourBarsFramesLeft = 0; }

void CTR_ColourBarsProbe(void)
{
  if( CTR_iColourBarsFramesLeft<=0) return;
  if( !CTR_bC3DInit || !CTR_bInFrame) return;
  CTR_iColourBarsFramesLeft--;
  CTRTexObj *ptxSavedBind = CTR_apBoundTex[0];
  static const UBYTE aBars[6][3] = {
    { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 },
    { 255, 255, 255 }, { 255, 180, 0 }, { 128, 8, 8 } };
  GFX_iActiveTexUnit = 0;
  ctr_DisableTexture();
  static GFXVertex4 avVtx[4];
  static GFXTexCoord avTex[4];
  static GFXColor avCol[4];
  for( INDEX i=0; i<4; i++) {
    avTex[i].uv.u = 0; avTex[i].uv.v = 0;
  }
  for( INDEX iBar=0; iBar<6; iBar++) {
    for( INDEX i=0; i<4; i++) {
      avCol[i] = GFXColor( (COLOR)0xFFFFFFFF);
      avCol[i].ub.r = aBars[iBar][0];
      avCol[i].ub.g = aBars[iBar][1];
      avCol[i].ub.b = aBars[iBar][2];
      avCol[i].ub.a = 255;
    }
    const INDEX iX0 = 8 + iBar*64, iX1 = 56 + iBar*64;
    avVtx[0].x = iX0; avVtx[0].y = 60;  avVtx[0].z = 0;
    avVtx[1].x = iX1; avVtx[1].y = 60;  avVtx[1].z = 0;
    avVtx[2].x = iX1; avVtx[2].y = 180; avVtx[2].z = 0;
    avVtx[3].x = iX0; avVtx[3].y = 180; avVtx[3].z = 0;
    ctr_SetVertexArray( avVtx, 4);
    ctr_SetTexCoordArray( avTex, FALSE);
    ctr_SetColorArray( avCol);
    ctr_DrawElements( 6, NULL);
  }
  CTR_apBoundTex[0] = ptxSavedBind;
  if( ptxSavedBind!=NULL && ptxSavedBind->bAllocated) {
    CTR_ForeignTexBind( 0, &ptxSavedBind->tex);
  }
  CTR_bColourBarsPresented = TRUE;
}

/* ------------------------------------------------------------------ */
/* SAM3DS B35 (patch 42) SAMPLERCHK -- the sampler inquest.            */
/* Spec: phase2/samplerchk-spec.md (authoritative; section numbers   */
/* below are its). DEEPCHK proved the deepest level in texture       */
/* MEMORY is byte-exact; nobody had ever asked the GPU what the      */
/* SAMPLER returns when a draw asks. SAMPLERCHK asks, in one          */
/* ordinary run: four synthetic 256x256 textures whose deepest        */
/* level's centre is an authored saturated fingerprint no cascade     */
/* of their checkerboards can produce, drawn once at 64 texels per    */
/* pixel (so the LOD clamps to the deepest level under both mip       */
/* filters), read back through the witness shot thread.               */
/* ------------------------------------------------------------------ */

/* section 1.1: c1 / c2 / A (level average) / D (deepest centre) */
static const UBYTE CTR_aSamplerChkC1[4][3] = {
  { 96, 64, 48 }, { 48, 96, 64 }, { 64, 48, 96 }, { 96, 96, 32 } };
static const UBYTE CTR_aSamplerChkC2[4][3] = {
  { 160, 128, 112 }, { 112, 160, 128 }, { 128, 112, 160 }, { 160, 160, 96 } };
static const UBYTE CTR_aSamplerChkAvg[4][3] = {
  { 128, 96, 80 }, { 80, 128, 96 }, { 96, 80, 128 }, { 128, 128, 64 } };
static const UBYTE CTR_aSamplerChkDeep[4][3] = {
  { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 255, 0, 255 } };

static ULONG CTR_aulSamplerChkNames[4] = { 0, 0, 0, 0 };
static UBYTE CTR_aSamplerChkStaged[4][3];
static BOOL  CTR_bSamplerChkBuilt = FALSE;
static BOOL  CTR_bSamplerChkBuildFailed = FALSE;
static BOOL  CTR_bSamplerChkPending = FALSE;  // readback requested

/* section 2: construction through the exact production upload
 * path (the CTR_BuildOrientTexture recipe verbatim), plus the
 * section 3.3 staged-content verification via the DEEPCHK
 * mechanism. Returns FALSE on any failure; the caller prints
 * the armed line with build=FAILED and never retries. */
static BOOL CTR_BuildSamplerChkTextures(void)
{
  for( INDEX iTex=0; iTex<4; iTex++) {
    const size_t slTotal = (size_t)87360 * 4;   // 349,440 B
    ULONG *pulData = (ULONG*)malloc( slTotal);
    if( pulData==NULL) return FALSE;
    UBYTE *pubAll = (UBYTE*)pulData;
    // level 0: 8x8-texel checkerboard of c1/c2 (section 1.1)
    for( INDEX y=0; y<256; y++) {
      for( INDEX x=0; x<256; x++) {
        const UBYTE *pubC = (((x>>3)+(y>>3))%2==0)
          ? CTR_aSamplerChkC1[iTex] : CTR_aSamplerChkC2[iTex];
        UBYTE *pubPx = pubAll + ((size_t)y*256 + x)*4;
        pubPx[0] = pubC[0]; pubPx[1] = pubC[1];
        pubPx[2] = pubC[2]; pubPx[3] = 255;
      }
    }
    // levels 1-5: the (sum+2)/4 box cascade (section 1.2) --
    // five steps, 256->128->64->32->16->8, so the loop stops
    // at iSize==16 (a sixth step would write a 4x4 level past
    // the end of the chain buffer AND advance slOffPrev past
    // level 5, sending the overwrite below into the heap
    // redzone; caught by the B35 Azahar deep gate, whose
    // staged_deep read back the cascade average on all four
    // synthetics precisely because the overwrite missed).
    size_t slOffPrev = 0;
    for( INDEX iSize=256; iSize>8; iSize/=2) {
      const INDEX iHalf = iSize/2;
      const size_t slOffCur = slOffPrev + (size_t)iSize*iSize*4;
      for( INDEX y=0; y<iHalf; y++) {
        for( INDEX x=0; x<iHalf; x++) {
          for( INDEX c=0; c<4; c++) {
            const INDEX iSum =
                pubAll[slOffPrev + ((size_t)(2*y  )*iSize + 2*x  )*4 + c]
              + pubAll[slOffPrev + ((size_t)(2*y  )*iSize + 2*x+1)*4 + c]
              + pubAll[slOffPrev + ((size_t)(2*y+1)*iSize + 2*x  )*4 + c]
              + pubAll[slOffPrev + ((size_t)(2*y+1)*iSize + 2*x+1)*4 + c];
            pubAll[slOffCur + ((size_t)y*iHalf + x)*4 + c]
              = (UBYTE)((iSum+2)/4);
          }
        }
      }
      slOffPrev = slOffCur;
    }
    // the one authored overwrite (section 1.2): the deepest
    // level's central 4x4 texels (x,y in [2,5] of the 8x8) = D
    {
      UBYTE *pubDeep = pubAll + slOffPrev;   // level 5 offset
      for( INDEX y=2; y<=5; y++) {
        for( INDEX x=2; x<=5; x++) {
          UBYTE *pubPx = pubDeep + ((size_t)y*8 + x)*4;
          pubPx[0] = CTR_aSamplerChkDeep[iTex][0];
          pubPx[1] = CTR_aSamplerChkDeep[iTex][1];
          pubPx[2] = CTR_aSamplerChkDeep[iTex][2];
          pubPx[3] = 255;
        }
      }
    }
    // production seam: generate a registry name, bind, upload
    ULONG ulName = 0;
    ctr_GenerateTexture( ulName);
    if( ulName==0) { free( pulData); return FALSE; }
    CTR_aulSamplerChkNames[iTex] = ulName;
    GFX_iActiveTexUnit = 0;
    CTexParams tpLocal = _tpGlobal[0];
    tpLocal.tp_bSingleMipmap = FALSE;   // we provide the full chain
    CTR_SetTexture( ulName, tpLocal);
    UploadTexture_CTR( pulData, 256, 256, CTR_TF_RGBA8, FALSE);
    CPrintF( TRANS("SAM3DS B35 SAMPLERCHK build tex=%d name=%u "
                   "size=256x256 levels=6 crc=%08x\n"),
             (int)iTex, (unsigned)ulName,
             (unsigned)CTR_OrientCRC32( pubAll, 256*256*4));
    free( pulData);
    CTRTexObj *ptx = CTR_FindTex( ulName);
    if( ptx==NULL || !ptx->bAllocated) return FALSE;
    /* section 3.3: verify the staged deepest centre with the
     * DEEPCHK mechanism (CPU read of the C3D_Tex data at the
     * deepest level's centre texel via Morton addressing; no
     * cache maintenance -- texture memory here is CPU-written
     * and never GPU-written, per the B24 record). */
    {
      const INDEX iDeep = 5;
      size_t slOffset = 0;
      for( INDEX l=0; l<iDeep; l++) {
        slOffset += C3D_TexCalcLevelSize( ptx->tex.size, l);
      }
      const size_t slT = slOffset
        + ((size_t)(4/8) * (8/8) + (4/8)) * 256
        + (size_t)CTR_MortonIndex( 4%8, 4%8) * 4;
      const UBYTE *pubT = (const UBYTE*)ptx->tex.data + slT;
      CTR_aSamplerChkStaged[iTex][0] = pubT[3];
      CTR_aSamplerChkStaged[iTex][1] = pubT[2];
      CTR_aSamplerChkStaged[iTex][2] = pubT[1];
    }
  }
  return TRUE;
}

/* section 3: the probe pass. Called from CTR_EndFrame at the
 * ORIENT seam; inert until armed (CTR_EmitState) and one-shot
 * per process. State discipline is CTR_OrientProbe's verbatim:
 * everything set explicitly, nothing restored EXCEPT the unit-0
 * bind (the Build 19 stale-bind fix applies identically). */
void CTR_SamplerChkProbe(void)
{
  if( !CTR_bSamplerChkArmed || CTR_bSamplerChkRan) return;
  if( !CTR_bC3DInit || !CTR_bInFrame) return;
  CTR_bSamplerChkArmed = FALSE;
  CTR_bSamplerChkRan = TRUE;
  CTRTexObj *ptxSavedBind = CTR_apBoundTex[0];
  if( !CTR_bSamplerChkBuilt && !CTR_bSamplerChkBuildFailed) {
    CTR_bSamplerChkBuilt = CTR_BuildSamplerChkTextures();
    if( !CTR_bSamplerChkBuilt) CTR_bSamplerChkBuildFailed = TRUE;
  }
  if( CTR_bSamplerChkBuildFailed) {
    CPrintF( TRANS("SAM3DS B35 SAMPLERCHK armed filter=%d "
                   "lodBias=%d build=FAILED\n"),
             (int)_tpGlobal[0].tp_iFilter,
             (int)(CTR_fLODBias*1000.0f));
    CTR_apBoundTex[0] = ptxSavedBind;
    if( ptxSavedBind!=NULL && ptxSavedBind->bAllocated) {
      CTR_ForeignTexBind( 0, &ptxSavedBind->tex);
    }
    return;
  }
  CPrintF( TRANS("SAM3DS B35 SAMPLERCHK armed filter=%d "
                 "lodBias=%d build=OK\n"),
           (int)_tpGlobal[0].tp_iFilter,
           (int)(CTR_fLODBias*1000.0f));
  // section 3.2: one 4x4 quad per synthetic, full [0,1]^2 UVs
  // (deliberately NOT PutTexture's 0.25px inset), ORIENT Q2's
  // vehicle and vertex order, modulation neutral.
  const INDEX iSavedModulation = GFX_iTexModulation[0];
  GFX_iTexModulation[0] = 1;
  GFX_iActiveTexUnit = 0;
  static GFXVertex4 avVtx[4];
  static GFXTexCoord avTex[4];
  static GFXColor avCol[4];
  for( INDEX i=0; i<4; i++) avCol[i] = GFXColor( (COLOR)0xFFFFFFFF);
  avTex[0].uv.u = 0; avTex[0].uv.v = 0;
  avTex[1].uv.u = 1; avTex[1].uv.v = 0;
  avTex[2].uv.u = 1; avTex[2].uv.v = 1;
  avTex[3].uv.u = 0; avTex[3].uv.v = 1;
  for( INDEX iTex=0; iTex<4; iTex++) {
    CTexParams tpLocal = _tpGlobal[0];
    tpLocal.tp_bSingleMipmap = FALSE;
    CTR_SetTexture( CTR_aulSamplerChkNames[iTex], tpLocal);
    ctr_EnableTexture();
    const INDEX iX0 = 8 + 4*iTex, iX1 = 12 + 4*iTex;
    avVtx[0].x = iX0; avVtx[0].y = 236; avVtx[0].z = 0;
    avVtx[1].x = iX1; avVtx[1].y = 236; avVtx[1].z = 0;
    avVtx[2].x = iX1; avVtx[2].y = 240; avVtx[2].z = 0;
    avVtx[3].x = iX0; avVtx[3].y = 240; avVtx[3].z = 0;
    ctr_SetVertexArray( avVtx, 4);
    ctr_SetTexCoordArray( avTex, FALSE);
    ctr_SetColorArray( avCol);
    ctr_DrawElements( 6, NULL);
  }
  GFX_iTexModulation[0] = iSavedModulation;
  // restore the engine's unit-0 bind (pointer AND GPU bind)
  CTR_apBoundTex[0] = ptxSavedBind;
  if( ptxSavedBind!=NULL && ptxSavedBind->bAllocated) {
    CTR_ForeignTexBind( 0, &ptxSavedBind->tex);
  }
  // section 4: the EndFrame only SETS the readback request --
  // the witness shot thread executes it out-of-frame.
  CTR_bSamplerChkPending = TRUE;
  Sam3DSWitnessSamplerChkRequest();
}

/* section 4/5/6: the readback completion, called by the witness
 * shot thread with the RGBA8 staging pointer (or NULL when its
 * bounded wait expired). Computes got/spread per synthetic and
 * the verdict by exact equality in the spec's order, then the
 * done line. The lines always print. */
void CTR_SamplerChkFinishReadback( const ULONG *pulRGBA8)
{
  if( !CTR_bSamplerChkPending) return;
  CTR_bSamplerChkPending = FALSE;
  INDEX ctDeep=0, ctForeign=0, ctAvg=0, ctNone=0, ctVoid=0, ctNoread=0;
  const UBYTE *pubFB = (const UBYTE*)pulRGBA8;
  for( INDEX iTex=0; iTex<4; iTex++) {
    INDEX aiGot[3] = { -1, -1, -1 };
    INDEX iSpread = 0;
    if( pubFB!=NULL) {
      // the quad's central 2x2 landscape pixels (section 4);
      // landscape (x,y) is staging index x*240 + (239-y), and
      // the RGBA8 texel's bytes are A,B,G,R in memory, so
      // (r,g,b) = bytes (3,2,1) -- the DEEPCHK convention.
      static const INDEX aiPX[4] = { 9, 10, 9, 10 };
      static const INDEX aiPY[4] = { 237, 237, 238, 238 };
      INDEX aiPx[4][3];
      for( INDEX k=0; k<4; k++) {
        const INDEX iX = aiPX[k] + 4*iTex;
        const INDEX iY = aiPY[k];
        const UBYTE *pubPx = pubFB
          + ((size_t)iX*240 + (239-iY)) * 4;
        aiPx[k][0] = pubPx[3];
        aiPx[k][1] = pubPx[2];
        aiPx[k][2] = pubPx[1];
      }
      aiGot[0] = aiPx[3][0];   // got := pixel (10+4i, 238)
      aiGot[1] = aiPx[3][1];
      aiGot[2] = aiPx[3][2];
      for( INDEX k=0; k<4; k++) {
        for( INDEX c=0; c<3; c++) {
          INDEX iDev = aiPx[k][c] - aiGot[c];
          if( iDev<0) iDev = -iDev;
          if( iDev>iSpread) iSpread = iDev;
        }
      }
    }
    const char *strVerdict;
    const BOOL bStagedOK =
      CTR_aSamplerChkStaged[iTex][0]==CTR_aSamplerChkDeep[iTex][0]
      && CTR_aSamplerChkStaged[iTex][1]==CTR_aSamplerChkDeep[iTex][1]
      && CTR_aSamplerChkStaged[iTex][2]==CTR_aSamplerChkDeep[iTex][2];
    if( !bStagedOK) {
      strVerdict = "VOID"; ctVoid++;
    } else if( pubFB==NULL) {
      strVerdict = "NOREAD"; ctNoread++;
    } else if( aiGot[0]==CTR_aSamplerChkDeep[iTex][0]
               && aiGot[1]==CTR_aSamplerChkDeep[iTex][1]
               && aiGot[2]==CTR_aSamplerChkDeep[iTex][2]) {
      strVerdict = "DEEP"; ctDeep++;
    } else {
      strVerdict = NULL;
      for( INDEX j=0; j<4 && strVerdict==NULL; j++) {
        if( j==iTex) continue;
        if( aiGot[0]==CTR_aSamplerChkDeep[j][0]
            && aiGot[1]==CTR_aSamplerChkDeep[j][1]
            && aiGot[2]==CTR_aSamplerChkDeep[j][2]) {
          strVerdict = "FOREIGN"; ctForeign++;
        }
      }
      for( INDEX j=0; j<4 && strVerdict==NULL; j++) {
        if( j==iTex) continue;
        if( aiGot[0]==CTR_aSamplerChkAvg[j][0]
            && aiGot[1]==CTR_aSamplerChkAvg[j][1]
            && aiGot[2]==CTR_aSamplerChkAvg[j][2]) {
          strVerdict = "FOREIGNAVG"; ctForeign++;
        }
      }
      if( strVerdict==NULL) {
        if( aiGot[0]==CTR_aSamplerChkAvg[iTex][0]
            && aiGot[1]==CTR_aSamplerChkAvg[iTex][1]
            && aiGot[2]==CTR_aSamplerChkAvg[iTex][2]) {
          strVerdict = "AVG"; ctAvg++;
        } else {
          strVerdict = "NONE"; ctNone++;
        }
      }
    }
    CPrintF( TRANS("SAM3DS B35 SAMPLERCHK tex=%d "
                   "expect_avg=(%d,%d,%d) expect_deep=(%d,%d,%d) "
                   "staged_deep=(%d,%d,%d) got=(%d,%d,%d) "
                   "spread=%d verdict=%s\n"),
             (int)iTex,
             (int)CTR_aSamplerChkAvg[iTex][0],
             (int)CTR_aSamplerChkAvg[iTex][1],
             (int)CTR_aSamplerChkAvg[iTex][2],
             (int)CTR_aSamplerChkDeep[iTex][0],
             (int)CTR_aSamplerChkDeep[iTex][1],
             (int)CTR_aSamplerChkDeep[iTex][2],
             (int)CTR_aSamplerChkStaged[iTex][0],
             (int)CTR_aSamplerChkStaged[iTex][1],
             (int)CTR_aSamplerChkStaged[iTex][2],
             (int)aiGot[0], (int)aiGot[1], (int)aiGot[2],
             (int)iSpread, strVerdict);
  }
  CPrintF( TRANS("SAM3DS B35 SAMPLERCHK done deep=%d foreign=%d "
                 "avg=%d none=%d void=%d noread=%d\n"),
           (int)ctDeep, (int)ctForeign, (int)ctAvg, (int)ctNone,
           (int)ctVoid, (int)ctNoread);
}

/* ------------------------------------------------------------------ */
/* SAM3DS B38 diagnostic VISCHK -- the VISIBLE sampler inquest.        */
/*                                                                     */
/* SAMPLERCHK's verdict has never been collected anywhere: its         */
/* framebuffer readback is NOREAD in Azahar (the witness transfer      */
/* never lands) and unsettled on hardware. VISCHK asks the same        */
/* questions with the SCREEN as the readback. While the marker file    */
/* sdmc:/sam3ds/vischk.txt exists, every EndFrame draws a probe        */
/* strip through the production wrapper path (SAMPLERCHK's own         */
/* state discipline: saved unit-0 bind restored on exit, modulation     */
/* neutral):                                                           */
/*   row A: the four SAMPLERCHK synthetics at 32x32 (LOD ~3 -- the     */
/*          checker cascade, muted tones, must NOT be saturated);      */
/*   row B: the same synthetics at 8x8 -- the deepest level at ~1:1,   */
/*          its central 4x4 must read as the authored fingerprint      */
/*          D = red / green / blue / magenta;                          */
/*   row C: the first >=128x128, >=3-level world texture bound         */
/*          after game-on (captured in CTR_EmitState), at 96x96,       */
/*          32x32 and 8x8.                                             */
/* A gate screenshot then IS the sampler's answer sheet: synthetics    */
/* right + world right = the fault is in the world draws' own          */
/* state/UVs; synthetics right + world wrong = that texture object's   */
/* GPU-side fetch; synthetics wrong = the fetch itself. Inert (one     */
/* fopen per process) without the marker.                              */
/* ------------------------------------------------------------------ */
static BOOL  CTR_bVisChkChecked = FALSE;
static BOOL  CTR_bVisChkArmed = FALSE;
static BOOL  CTR_bVisChkInProbe = FALSE;
static ULONG CTR_ulVisChkWorldName = 0;
static ULONG CTR_ulVisChkBrushName = 0;
static INDEX CTR_ctVisChkFrames = 0;
/* SAM3DS B38 VISCHK v3: multi-capture. v2's single brush capture
 * never fired (its >=200-vertex / >=7-level gates matched no real
 * brush batch), so v3 captures the first six DISTINCT textures
 * bound by any armed draw of >=40 vertices with a real mip chain;
 * the probe draws all of them, and at least one is bound to be a
 * genuine brush texture among the sky/font/detail binds. */
#define CTR_VISCHK_MAXCAPS 6
static ULONG CTR_aulVisChkCaps[CTR_VISCHK_MAXCAPS];
static INDEX CTR_ctVisChkCaps = 0;
/* SAM3DS B38 VISCHK v4: biggest-batch slot. Converges on the
 * texture bound by the largest staged draw of the armed phase --
 * by the temple flight those are the vista's brush batches, so
 * the slot ends up holding a genuine brush texture even though
 * the early armed draws bind sky/shadow/font textures. */
static ULONG CTR_ulVisChkBigName = 0;
static INDEX CTR_iVisChkBigVtx = 0;
/* SAM3DS B38 VISCHK v5/v6: brush capture + per-draw census.
 * v4's biggest-batch slot converged on the 256x128 font atlas
 * (its 124-vertex glyph batches beat every brush batch), and
 * v5's batch-size/level gates still missed the brush population
 * entirely (brush draws are small; the census run's only >=16-vtx
 * bind all run was the font). v6 drops batch-size gates: a
 * population table censuses the first 2 draws of every distinct
 * bound name (cap 64), and the brushbig slot is the BIND-COUNT
 * leader among genuine world textures (name>=100, not the
 * worldtex/font name, >=128x128, >=2 levels). Row E prefers it. */
static ULONG CTR_ulVisChkBrushBigName = 0;
#define CTR_VISCHK_V6NAMES 64
static ULONG CTR_aulVisChkV6Names[CTR_VISCHK_V6NAMES];
static INDEX CTR_actVisChkV6Binds[CTR_VISCHK_V6NAMES];
static INDEX CTR_actVisChkV6Census[CTR_VISCHK_V6NAMES];
static INDEX CTR_ctVisChkV6Names = 0;
static INDEX CTR_ctVisChkBrushLeadPrints = 0;

static BOOL CTR_VisChkMarkerPresent(void)
{
  if( CTR_bVisChkChecked) return CTR_bVisChkArmed;
  CTR_bVisChkChecked = TRUE;
  FILE *pf = fopen( "sdmc:/sam3ds/vischk.txt", "rb");
  if( pf!=NULL) { fclose( pf); CTR_bVisChkArmed = TRUE; }
  return CTR_bVisChkArmed;
}

static void CTR_VisChkNoteWorldBind( CTRTexObj *ptx)
{
  if( CTR_ulVisChkWorldName!=0 || CTR_bVisChkInProbe) return;
  if( !CTR_VisChkMarkerPresent()) return;
  if( !CTR_bWorldClipArmed) return;
  if( ptx==NULL || !ptx->bAllocated) return;
  if( ptx->pixW<128 || ptx->pixH<128 || ptx->iLevels<3) return;
  for( INDEX i=0; i<4; i++) {
    if( CTR_aulSamplerChkNames[i]==ptx->ulName) return;
  }
  CTR_ulVisChkWorldName = ptx->ulName;
  CPrintF( TRANS("SAM3DS B38 VISCHK worldtex name=%u dims=%dx%d levels=%d srcavg=(%d,%d,%d)\n"),
           (unsigned)ptx->ulName, (int)ptx->pixW, (int)ptx->pixH,
           (int)ptx->iLevels,
           (int)ptx->ubSrcAvg[0], (int)ptx->ubSrcAvg[1], (int)ptx->ubSrcAvg[2]);
}

/* SAM3DS B38 VISCHK v2: brush-texture capture. The v1 hook caught
 * a font atlas (256x128, 5 levels) because fonts bind during the
 * armed phase too. A brush texture is identified by the draw that
 * binds it: a big batch (>=200 staged vertices) and a full mip
 * chain (>=7 levels). Row C prefers this capture: it is a texture
 * the world renderer itself binds for level geometry, so its
 * appearance at the EndFrame seam decides whether brush texture
 * OBJECTS are sound (fault in the draws) or broken (fault in the
 * objects / their uploads). */
static void CTR_VisChkNoteDrawBind( CTRTexObj *ptx, INDEX ctVtx, const CTRVtx *pvStage)
{
  if( CTR_bVisChkInProbe) return;
  if( !CTR_VisChkMarkerPresent()) return;
  if( !CTR_bWorldClipArmed) return;
  if( ptx==NULL || !ptx->bAllocated) return;
  for( INDEX i=0; i<4; i++) {
    if( CTR_aulSamplerChkNames[i]==ptx->ulName) return;
  }
  // v6 population table: per-name census (first 2 draws) +
  // bind-count brushbig leadership (see the statics comment)
  if( pvStage!=NULL && ctVtx>=4) {
    INDEX iSlot = -1;
    for( INDEX i=0; i<CTR_ctVisChkV6Names; i++) {
      if( CTR_aulVisChkV6Names[i]==ptx->ulName) { iSlot = i; break; }
    }
    if( iSlot<0 && CTR_ctVisChkV6Names<CTR_VISCHK_V6NAMES) {
      iSlot = CTR_ctVisChkV6Names++;
      CTR_aulVisChkV6Names[iSlot] = ptx->ulName;
      CTR_actVisChkV6Binds[iSlot] = 0;
      CTR_actVisChkV6Census[iSlot] = 0;
    }
    if( iSlot>=0) {
      CTR_actVisChkV6Binds[iSlot]++;
      if( CTR_actVisChkV6Census[iSlot]<2) {
        CTR_actVisChkV6Census[iSlot]++;
        FLOAT fSMin=pvStage[0].s, fSMax=pvStage[0].s;
        FLOAT fTMin=pvStage[0].t, fTMax=pvStage[0].t;
        FLOAT fQMin=pvStage[0].q, fQMax=pvStage[0].q;
        for( INDEX i=1; i<ctVtx; i++) {
          if( pvStage[i].s<fSMin) fSMin=pvStage[i].s;
          if( pvStage[i].s>fSMax) fSMax=pvStage[i].s;
          if( pvStage[i].t<fTMin) fTMin=pvStage[i].t;
          if( pvStage[i].t>fTMax) fTMax=pvStage[i].t;
          if( pvStage[i].q<fQMin) fQMin=pvStage[i].q;
          if( pvStage[i].q>fQMax) fQMax=pvStage[i].q;
        }
        CPrintF( TRANS("SAM3DS B38 VISCHK census name=%u dims=%dx%d levels=%d vtx=%d tex4=%d s=[%d,%d] t=[%d,%d] q=[%d,%d] fmt=%d param=%08x lodparam=%08x maxlevel=%d texmod=%d srcavg=(%d,%d,%d) (milli)\n"),
                 (unsigned)ptx->ulName,
                 (int)ptx->pixW, (int)ptx->pixH, (int)ptx->iLevels, (int)ctVtx,
                 (int)CTR_abTex4[0],
                 (int)(fSMin*1000), (int)(fSMax*1000),
                 (int)(fTMin*1000), (int)(fTMax*1000),
                 (int)(fQMin*1000), (int)(fQMax*1000),
                 (int)ptx->tex.fmt, (unsigned)ptx->tex.param,
                 (unsigned)ptx->tex.lodParam, (int)ptx->tex.maxLevel,
                 (int)GFX_iTexModulation[0],
                 (int)ptx->ubSrcAvg[0], (int)ptx->ubSrcAvg[1], (int)ptx->ubSrcAvg[2]);
      }
      // brushbig: bind-count leader among genuine world textures
      if( ptx->ulName>=100 && ptx->ulName!=CTR_ulVisChkWorldName
          && ptx->pixW>=128 && ptx->pixH>=128 && ptx->iLevels>=2
          && ptx->ulName!=CTR_ulVisChkBrushBigName) {
        INDEX ctLead = 0;
        for( INDEX i=0; i<CTR_ctVisChkV6Names; i++) {
          if( CTR_aulVisChkV6Names[i]==CTR_ulVisChkBrushBigName) {
            ctLead = CTR_actVisChkV6Binds[i]; break;
          }
        }
        if( CTR_actVisChkV6Binds[iSlot]>ctLead) {
          CTR_ulVisChkBrushBigName = ptx->ulName;
          if( CTR_ctVisChkBrushLeadPrints<16) {
            CTR_ctVisChkBrushLeadPrints++;
            CPrintF( TRANS("SAM3DS B38 VISCHK brushbig name=%u dims=%dx%d levels=%d srcavg=(%d,%d,%d) binds=%d chk=%08x\n"),
                     (unsigned)ptx->ulName,
                     (int)ptx->pixW, (int)ptx->pixH, (int)ptx->iLevels,
                     (int)ptx->ubSrcAvg[0], (int)ptx->ubSrcAvg[1], (int)ptx->ubSrcAvg[2],
                     (int)CTR_actVisChkV6Binds[iSlot],
                     (unsigned)(ptx->bHasSrcChk ? ptx->ulSrcChk : 0));
          }
        }
      }
    }
  }
  // v4 biggest-batch slot (independent of the caps below)
  if( ctVtx>CTR_iVisChkBigVtx
      && ptx->pixW>=128 && ptx->pixH>=64 && ptx->iLevels>=2
      && ptx->ulName!=CTR_ulVisChkBigName) {
    CTR_iVisChkBigVtx = ctVtx;
    CTR_ulVisChkBigName = ptx->ulName;
    CPrintF( TRANS("SAM3DS B38 VISCHK big name=%u dims=%dx%d levels=%d srcavg=(%d,%d,%d) drawvtx=%d\n"),
             (unsigned)ptx->ulName,
             (int)ptx->pixW, (int)ptx->pixH, (int)ptx->iLevels,
             (int)ptx->ubSrcAvg[0], (int)ptx->ubSrcAvg[1], (int)ptx->ubSrcAvg[2],
             (int)ctVtx);
  }
  if( CTR_ctVisChkCaps>=CTR_VISCHK_MAXCAPS) return;
  if( ctVtx<40) return;
  if( ptx->pixW<128 || ptx->pixH<64 || ptx->iLevels<4) return;
  for( INDEX i=0; i<CTR_ctVisChkCaps; i++) {
    if( CTR_aulVisChkCaps[i]==ptx->ulName) return;
  }
  CTR_aulVisChkCaps[CTR_ctVisChkCaps] = ptx->ulName;
  if( CTR_ctVisChkCaps==0) CTR_ulVisChkBrushName = ptx->ulName;
  CPrintF( TRANS("SAM3DS B38 VISCHK cap%d name=%u dims=%dx%d levels=%d srcavg=(%d,%d,%d) drawvtx=%d\n"),
           (int)CTR_ctVisChkCaps, (unsigned)ptx->ulName,
           (int)ptx->pixW, (int)ptx->pixH, (int)ptx->iLevels,
           (int)ptx->ubSrcAvg[0], (int)ptx->ubSrcAvg[1], (int)ptx->ubSrcAvg[2],
           (int)ctVtx);
  CTR_ctVisChkCaps++;
}

static void CTR_VisChkQuad( ULONG ulName, INDEX iX0, INDEX iY0, INDEX iX1, INDEX iY1,
                            GFXVertex4 *pavVtx, GFXTexCoord *pavTex, GFXColor *pavCol)
{
  CTexParams tpLocal = _tpGlobal[0];
  tpLocal.tp_bSingleMipmap = FALSE;
  CTR_SetTexture( ulName, tpLocal);
  ctr_EnableTexture();
  pavVtx[0].x = iX0; pavVtx[0].y = iY0; pavVtx[0].z = 0;
  pavVtx[1].x = iX1; pavVtx[1].y = iY0; pavVtx[1].z = 0;
  pavVtx[2].x = iX1; pavVtx[2].y = iY1; pavVtx[2].z = 0;
  pavVtx[3].x = iX0; pavVtx[3].y = iY1; pavVtx[3].z = 0;
  ctr_SetVertexArray( pavVtx, 4);
  ctr_SetTexCoordArray( pavTex, FALSE);
  ctr_SetColorArray( pavCol);
  ctr_DrawElements( 6, NULL);
}

void CTR_VisChkProbe(void)
{
  if( !CTR_bC3DInit || !CTR_bInFrame) return;
  if( !CTR_VisChkMarkerPresent()) return;
  CTRTexObj *ptxSavedBind = CTR_apBoundTex[0];
  if( !CTR_bSamplerChkBuilt && !CTR_bSamplerChkBuildFailed) {
    CTR_bSamplerChkBuilt = CTR_BuildSamplerChkTextures();
    if( !CTR_bSamplerChkBuilt) CTR_bSamplerChkBuildFailed = TRUE;
  }
  if( CTR_bSamplerChkBuildFailed) {
    CTR_apBoundTex[0] = ptxSavedBind;
    if( ptxSavedBind!=NULL && ptxSavedBind->bAllocated) {
      CTR_ForeignTexBind( 0, &ptxSavedBind->tex);
    }
    return;
  }
  CTR_ctVisChkFrames++;
  if( CTR_ctVisChkFrames==1 || (CTR_ctVisChkFrames%300)==0) {
    CPrintF( TRANS("SAM3DS B38 VISCHK frame=%d worldtex=%u brushtex=%u brushbig=%u\n"),
             (int)CTR_ctVisChkFrames, (unsigned)CTR_ulVisChkWorldName,
             (unsigned)CTR_ulVisChkBrushName, (unsigned)CTR_ulVisChkBrushBigName);
  }
  const INDEX iSavedModulation = GFX_iTexModulation[0];
  GFX_iTexModulation[0] = 1;
  GFX_iActiveTexUnit = 0;
  CTR_bVisChkInProbe = TRUE;
  static GFXVertex4 avVtx[4];
  static GFXTexCoord avTex[4];
  static GFXColor avCol[4];
  for( INDEX i=0; i<4; i++) avCol[i] = GFXColor( (COLOR)0xFFFFFFFF);
  avTex[0].uv.u = 0; avTex[0].uv.v = 0;
  avTex[1].uv.u = 1; avTex[1].uv.v = 0;
  avTex[2].uv.u = 1; avTex[2].uv.v = 1;
  avTex[3].uv.u = 0; avTex[3].uv.v = 1;
  // row A: synthetics at 32x32 (LOD ~3)
  for( INDEX i=0; i<4; i++) {
    CTR_VisChkQuad( CTR_aulSamplerChkNames[i],
                    8+i*36, 8, 40+i*36, 40, avVtx, avTex, avCol);
  }
  // row B: synthetics at 8x8 (deepest level ~1:1)
  for( INDEX i=0; i<4; i++) {
    CTR_VisChkQuad( CTR_aulSamplerChkNames[i],
                    8+i*12, 48, 16+i*12, 56, avVtx, avTex, avCol);
  }
  // row C: the first captured world-draw texture (v3 multi-capture;
  // falls back to the v1 any-world-bind capture) at 96x96 / 32x32
  // / 8x8
  const ULONG ulRowC = (CTR_ctVisChkCaps>0)
    ? CTR_aulVisChkCaps[0] : CTR_ulVisChkWorldName;
  if( ulRowC!=0) {
    CTR_VisChkQuad( ulRowC, 200, 8, 296, 104, avVtx, avTex, avCol);
    CTR_VisChkQuad( ulRowC, 304, 24, 336, 56, avVtx, avTex, avCol);
    CTR_VisChkQuad( ulRowC, 304, 8, 312, 16, avVtx, avTex, avCol);
  }
  // row D: captures 1..3 at 64x64 along the bottom of the strip
  for( INDEX i=1; i<CTR_ctVisChkCaps && i<=3; i++) {
    CTR_VisChkQuad( CTR_aulVisChkCaps[i],
                    8+(i-1)*68, 120, 72+(i-1)*68, 184,
                    avVtx, avTex, avCol);
  }
  // row E: the v5 brush-big texture (v4 biggest-batch as fallback)
  // at 96x96 + 32x32
  const ULONG ulRowE = (CTR_ulVisChkBrushBigName!=0)
    ? CTR_ulVisChkBrushBigName : CTR_ulVisChkBigName;
  if( ulRowE!=0) {
    CTR_VisChkQuad( ulRowE, 216, 120, 312, 216, avVtx, avTex, avCol);
    CTR_VisChkQuad( ulRowE, 320, 120, 352, 152, avVtx, avTex, avCol);
  }
  CTR_bVisChkInProbe = FALSE;
  GFX_iTexModulation[0] = iSavedModulation;
  CTR_apBoundTex[0] = ptxSavedBind;
  if( ptxSavedBind!=NULL && ptxSavedBind->bAllocated) {
    CTR_ForeignTexBind( 0, &ptxSavedBind->tex);
  }
}

static void ctr_GenerateTexture( ULONG &ulTexObject)
{
  if( ulTexObject!=0 && CTR_FindTex(ulTexObject)!=NULL) return;
  CTRTexObj *ptx = CTR_CreateTexEntry( CTR_ulNextTexName);
  if( ptx==NULL) { ulTexObject = 0; return; }
  ulTexObject = CTR_ulNextTexName++;
  // SAM3DS (patch 12): Build 5's log contained ZERO texture uploads
  // (crash-analysis-build5.md, Finding 3). These capped markers name
  // each link of the generate -> bind -> upload chain so the next log
  // shows exactly where it breaks, if it still breaks. Patch 13:
  // rebranded B7, cap raised 10 -> 40 (Build 6's cap hid names >10).
  static INDEX ctB7GenLogged = 0;
  if( ctB7GenLogged<40) {
    ctB7GenLogged++;
    CPrintF( TRANS("SAM3DS B21 texgen name=%u\n"), (unsigned)ulTexObject);
  }
}

static void ctr_DeleteTexture( ULONG &ulTexObject)
{
  CTR_pLastTexture0=nullptr;
  CTRTexObj *ptx = CTR_FindTex( ulTexObject);
  if( ptx!=NULL) {
    if( ptx->bAllocated) {
      C3D_TexDelete( &ptx->tex);
      ptx->bAllocated = FALSE;
    }
    for( INDEX iUnit=0; iUnit<GFX_MAXTEXUNITS; iUnit++) {
      if( CTR_apBoundTex[iUnit]==ptx) CTR_apBoundTex[iUnit] = NULL;
    }
    ptx->ulName = 0;
    CTR_iFirstPossibleFree = Min(CTR_iFirstPossibleFree,(INDEX)(ptx-CTR_aTex));
  }
  // SAM3DS (patch 13, crash-analysis-build6.md): mirror ogl_DeleteTexture,
  // which resets the caller's handle to NONE. The engine RELIES on that
  // contract: CTextureData::SetAsCurrent generates a probe object for
  // every texture >16x16, deletes it again for TEX_CONSTANT textures
  // (all menu/LCD/font textures are Force()d TEX_CONSTANT), and then
  // tests td_ulProbeObject==NONE to skip the probe bind/upload. The old
  // CTR version left the stale name in the handle, so every probe bind
  // resolved to a freed registry entry ("bind unresolved tex name=N")
  // and every probe upload was dropped. Any nonzero handle passed in
  // must come out NONE, exactly as in the OGL backend.
  ulTexObject = NONE;
}

// number of mip levels to allocate/upload: citro3d's own rule -- the
// chain stops when the smaller axis would drop below the 8px tile size
static INDEX CTR_LevelCount( PIX pixPW, PIX pixPH, BOOL bSingleMipmap)
{
  if( bSingleMipmap) return 1;
  return Max( (INDEX)(C3D_TexCalcMaxLevel( pixPW, pixPH) + 1), (INDEX)1);
}

// pulTexture is the PIXEL DATA pointer (packed RGBA32 + mip chain);
// the destination texture is the one bound by the gfxSetTexture call
// that always precedes an upload (CTextureData::SetAsCurrent flow) --
// exactly how the OGL backend's glTexImage2D targets the bound texture.
// SAM3DS B19 (load-profiling audit): upload sub-timer accumulator.
// Counts/totals ONLY -- no upload, ring or texture behaviour is
// touched by this lane (the ring sections belong to another lane).
// Printed via Sam3DSPrintUploadStats (declared extern in WorldIO)
// at the brushes-done and state-done LOADTIMER marks.
static unsigned long long CTR_ullUploadTicks = 0;
static INDEX CTR_ctUploadCalls = 0;        // calls that passed validation
static INDEX CTR_ctUploadLevels = 0;       // mip levels walked
static unsigned long long CTR_ullUploadPaddedTexels = 0;  // sum of staging (padded) texels

struct CTRUploadTimer {
  unsigned long long pm_ullT0;
  CTRUploadTimer() : pm_ullT0((unsigned long long)svcGetSystemTick()) {}
  ~CTRUploadTimer() {
    CTR_ullUploadTicks += (unsigned long long)svcGetSystemTick() - pm_ullT0;
  }
};

/* Build 19 (texture-engine investigation section 4): the ONE
 * checksum used at all three bracket seams -- FNV-1a 32-bit over
 * the raw level-0 bytes. Texture.cpp carries an identical static
 * copy (separate TU); the algorithm, seed and prime must match. */
static ULONG CTR_Fnv1a32( const UBYTE *pubData, size_t slLen)
{
  ULONG ulHash = 2166136261UL;
  for( size_t i=0; i<slLen; i++) {
    ulHash ^= (ULONG)pubData[i];
    ulHash *= 16777619UL;
  }
  return ulHash;
}

/* SAM3DS B36 (patch 43, U1): the bottom UI's TEXTURES count. */
INDEX CTR_UploadCallsTotal(void) { return CTR_ctUploadCalls; }

/* SAM3DS B36 (patch 43, L2 hook 4): cumulative ticks spent
 * inside C3D_TexLoadImage across all uploads -- the obtain
 * split reads it at guard birth/death. The per-level timing
 * wraps the TexLoadImage call in UploadTexture_CTR below. */
unsigned long long Sam3DSUploadTicks(void)
{
  return CTR_ullUploadTicks;
}

void Sam3DSPrintUploadStats( const char *strTag )
{
  CPrintF( TRANS("SAM3DS B21 UPLOADTIMER tag=%s uploads=%d levels=%d paddedtexels=%llu total_ms=%d\n"),
           (strTag != NULL) ? strTag : "?",
           (int)CTR_ctUploadCalls, (int)CTR_ctUploadLevels,
           CTR_ullUploadPaddedTexels,
           (int)((CTR_ullUploadTicks * 1000ULL)
                 / (unsigned long long)SYSCLOCK_ARM11));
}

/* ------------------------------------------------------------------ */
/* SAM3DS B29 (patch 36): gameplay texture-prep offload.               */
/*                                                                     */
/* A persistent worker thread (core 2; core 1 fallback) precomputes    */
/* the swizzled staging buffers for static textures enqueued at        */
/* Read_t, using the SAME conversion code the inline upload below      */
/* uses (per-texel edge-clamped byte swap into a padded linear         */
/* buffer, then CTR_SwizzleLevel). UploadTexture_CTR consumes a        */
/* prepared slot only after verifying it against the live source       */
/* (pointer, dims, level count, per-level sizes, and the FNV-1a        */
/* checksum of level 0 -- the same checksum the upload path itself     */
/* computes). Any mismatch discards the slot and the exact inline      */
/* path runs. Rendered output is identical on both paths; only         */
/* timing differs. The worker is spawned at game-on (WorldIO) and      */
/* joined at Sam3DSParPreload_t entry, so it never holds core 2        */
/* against a load window.                                              */
/*                                                                     */
/* SAM3DS B30 (patch 37): the enqueue set is widened. B29 enqueued      */
/* only TEX_STATIC-flagged single-frame textures; hardware bound 38     */
/* first binds past it with 0 hits (verdict-build29 section 1). The      */
/* widened predicate (Texture.cpp's Sam3DSPrepMaybeEnqueue) is          */
/* residency + not-yet-uploaded, no flag test; SetAsCurrent prunes      */
/* an item when its texture uploads inline anyway (the PARLOAD          */
/* deferred-consume population), and the accounting below gains         */
/* enqueued/cancelled counters and the opening/free hit split. The      */
/* verification contract above is unchanged, byte for byte.             */
/*                                                                     */
/* SAM3DS B34 (patch 41): THE LANE IS CLOSED (SAM3DS_TEXPREP=0, the    */
/* default in TexPrep_CTR.h). Four hardware runs prepared 162-164      */
/* textures for hits=0 against a deterministic, mostly unpreparable   */
/* inline population; the decision record is patch 41 section 5.       */
/* Below the gate, the machinery is patches 36/37 unchanged and        */
/* re-opens with -DSAM3DS_TEXPREP=1. Outside the gate only what        */
/* UploadTexture_CTR's claim block names stays visible: the item       */
/* struct (a stack local there), CTR_bPrepEverStarted (FALSE forever   */
/* when closed, so the claim block never runs) and CTR_ctPrepInline.   */
/* ------------------------------------------------------------------ */
#define CTR_PREP_MAXITEMS 512
#define CTR_PREP_MAXLEVELS 16
#define CTR_PREP_MAXBYTES (16*1024*1024)

struct CTRPrepItem {
  ULONG  *pulSrc;              // frame base in the engine texture (key)
  PIX     pixW, pixH;          // level-0 source dims
  SLONG   slChainBytes;        // full per-frame mip-chain bytes
  BOOL    bSingle;             // single-mipmap flag recorded at enqueue
  ULONG   ulSeq;               // enqueue order (FIFO)
  volatile INDEX iState;       // 0 empty, 1 queued, 2 working, 3 ready, 4 claimed
  ULONG   ulChk;               // FNV-1a of snapshot level 0
  INDEX   ctLevels;
  PIX     pixPW, pixPH;        // padded dims the worker used
  UBYTE  *apubStage[CTR_PREP_MAXLEVELS];  // swizzled staging, +64B canary tail
  size_t  aslStage[CTR_PREP_MAXLEVELS];
  UBYTE  *pubLin0;             // level-0 linear buffer (texel captures)
  SLONG   slBytes;             // total prepared bytes in this item
};
/* SAM3DS B34: visible in both gate states (see the section header):
 * UploadTexture_CTR's claim block keys on CTR_bPrepEverStarted and
 * books its misses to CTR_ctPrepInline. With the lane closed the
 * flag is never set, so the block never runs and both stay 0. */
static volatile BOOL CTR_bPrepEverStarted = FALSE;
static volatile INDEX CTR_ctPrepInline = 0;
#if SAM3DS_TEXPREP
static CTRPrepItem CTR_aPrep[CTR_PREP_MAXITEMS];
static LightLock   CTR_lockPrep;
static ULONG       CTR_ulPrepSeq = 0;
static Thread      CTR_thrPrep = NULL;
static volatile BOOL CTR_bPrepStop = FALSE;
static INDEX       CTR_iPrepCore = -1;
static volatile INDEX CTR_ctPrepDone = 0;
static volatile INDEX CTR_ctPrepHits = 0;
static volatile INDEX CTR_ctPrepDiscarded = 0;
static volatile SLONG CTR_slPrepReadyBytes = 0;
/* SAM3DS B30 (patch 37): widened-set accounting -- cumulative
 * enqueues and SetAsCurrent cancellations, the hit split by
 * phase, and the worker-start wall time the phase test uses. */
static volatile INDEX CTR_ctPrepEnqueued = 0;
static volatile INDEX CTR_ctPrepCancelled = 0;
static volatile INDEX CTR_ctPrepHitsOpening = 0;
static volatile INDEX CTR_ctPrepHitsFree = 0;
static u64 CTR_ullPrepStartMs = 0;
/* B30: TRUE once the current world's PAA (intro) chain has
 * completed; implemented beside Sam3DSHeartbeatTrail in
 * SeriousSam.cpp, which reads the same CWorld fields. Returns
 * TRUE when there is no game/world (not an opening phase). */
extern BOOL Sam3DSPrepChainDone(void);
/* B30: the opening phase runs from worker start until the PAA
 * chain completes or 600 s elapse (the bound covers levels
 * whose intro never runs a chain: their early binds are still
 * "opening", their later binds are free play). */
static BOOL CTR_PrepInOpeningPhase(void)
{
  if( CTR_ullPrepStartMs==0) return FALSE;
  if( (osGetTime() - CTR_ullPrepStartMs) >= 600000ULL) return FALSE;
  return !Sam3DSPrepChainDone();
}

static struct CTRPrepStaticInit {
  CTRPrepStaticInit(void) { LightLock_Init(&CTR_lockPrep); }
} CTR_prepStaticInit;

static void CTR_PrepFreeItemBuffers( CTRPrepItem *pi)
{
  for( INDEX l=0; l<CTR_PREP_MAXLEVELS; l++) {
    if( pi->apubStage[l]!=NULL) { free( pi->apubStage[l]); pi->apubStage[l]=NULL; }
    pi->aslStage[l]=0;
  }
  if( pi->pubLin0!=NULL) { free( pi->pubLin0); pi->pubLin0=NULL; }
  pi->slBytes=0;
}

void Sam3DSTexPrepEnqueue( ULONG *pulFrames, PIX pixW, PIX pixH,
                           SLONG slChainBytes, BOOL bSingle)
{
  if( pulFrames==NULL || pixW<=0 || pixH<=0 || slChainBytes<=0) return;
  LightLock_Lock(&CTR_lockPrep);
  INDEX iFree=-1;
  for( INDEX i=0; i<CTR_PREP_MAXITEMS; i++) {
    CTRPrepItem &it = CTR_aPrep[i];
    if( it.iState!=0 && it.pulSrc==pulFrames) { LightLock_Unlock(&CTR_lockPrep); return; }  // dup
    if( it.iState==0 && iFree<0) iFree=i;
  }
  if( iFree>=0) {
    CTRPrepItem &it = CTR_aPrep[iFree];
    memset( &it, 0, sizeof(it));
    it.pulSrc=pulFrames; it.pixW=pixW; it.pixH=pixH;
    it.slChainBytes=slChainBytes; it.bSingle=bSingle;
    it.ulSeq=++CTR_ulPrepSeq;
    it.iState=1;
    CTR_ctPrepEnqueued++;
  }
  LightLock_Unlock(&CTR_lockPrep);
}

/* SAM3DS B30 (patch 37): prune the prep item for a texture that
 * has just been uploaded (called from SetAsCurrent's upload
 * block). Queued (1) and ready (3) items are dropped and their
 * bytes reclaimed; a working (2) item is left to publish and be
 * reclaimed later (the worker holds it). Key-only use of the
 * pointer: it is never dereferenced here. */
void Sam3DSTexPrepCancel( ULONG *pulFrames)
{
  if( pulFrames==NULL) return;
  LightLock_Lock(&CTR_lockPrep);
  for( INDEX i=0; i<CTR_PREP_MAXITEMS; i++) {
    CTRPrepItem &it = CTR_aPrep[i];
    if( (it.iState==1 || it.iState==3) && it.pulSrc==pulFrames) {
      if( it.iState==3) CTR_slPrepReadyBytes -= it.slBytes;
      CTR_PrepFreeItemBuffers( &it);
      it.iState=0;
      CTR_ctPrepCancelled++;
      break;
    }
  }
  LightLock_Unlock(&CTR_lockPrep);
}

/* The worker's per-level production: byte-identical to the inline
 * path in UploadTexture_CTR (same conversion loop, same swizzle,
 * same staging size formula, same 64-byte 0xA5 canary tail). */
static BOOL CTR_PrepBuildItem( CTRPrepItem *pi, const UBYTE *pubSnap)
{
  PIX pixPW = 1; while( pixPW<pi->pixW) pixPW *= 2;
  PIX pixPH = 1; while( pixPH<pi->pixH) pixPH *= 2;
  if( pixPW<8) pixPW = 8;
  if( pixPH<8) pixPH = 8;
  pi->pixPW=pixPW; pi->pixPH=pixPH;
  pi->ctLevels = CTR_LevelCount( pixPW, pixPH, pi->bSingle);
  if( pi->ctLevels<1 || pi->ctLevels>CTR_PREP_MAXLEVELS) return FALSE;
  const ULONG *pulLevel = (const ULONG*)pubSnap;
  SLONG slTotal=0;
  for( INDEX iLevel=0; iLevel<pi->ctLevels; iLevel++) {
    const PIX pixSW = Max( (PIX)1, (PIX)(pi->pixW >> iLevel));
    const PIX pixSH = Max( (PIX)1, (PIX)(pi->pixH >> iLevel));
    const PIX pixLW = Max( (PIX)8, (PIX)(pixPW >> iLevel));
    const PIX pixLH = Max( (PIX)8, (PIX)(pixPH >> iLevel));
    const size_t slLevel = (size_t)(pixLW/8) * (pixLH/8) * 64 * 4;
    UBYTE *pubLin = (UBYTE*)malloc( (size_t)pixLW * pixLH * 4);
    if( pubLin==NULL) return FALSE;
    const UBYTE *pubSrcB = (const UBYTE*)pulLevel;
    for( PIX y=0; y<pixLH; y++) {
      const PIX sy = Min( y, pixSH-1);
      for( PIX x=0; x<pixLW; x++) {
        const PIX sx = Min( x, pixSW-1);
        const UBYTE *pubPx = pubSrcB + ((size_t)sy*pixSW + sx)*4;
        UBYTE *pubDst = pubLin + ((size_t)y*pixLW + x)*4;
        pubDst[0] = pubPx[3]; pubDst[1] = pubPx[2];
        pubDst[2] = pubPx[1]; pubDst[3] = pubPx[0];
      }
    }
    UBYTE *pubStage = (UBYTE*)malloc( (slLevel ? slLevel : 1) + 64);
    if( pubStage==NULL) { free( pubLin); return FALSE; }
    memset( pubStage + slLevel, 0xA5, 64);
    CTR_SwizzleLevel( pubStage, slLevel, pubLin, pixLW, pixLH);
    pi->apubStage[iLevel]=pubStage;
    pi->aslStage[iLevel]=slLevel;
    slTotal += (SLONG)slLevel + 64;
    if( iLevel==0) { pi->pubLin0=pubLin; slTotal += (SLONG)((size_t)pixLW*pixLH*4); }
    else free( pubLin);
    pulLevel += (size_t)pixSW * pixSH;
  }
  pi->slBytes=slTotal;
  return TRUE;
}

static void CTR_PrepWorkerProc( void *pvArg)
{
  (void)pvArg;
  while( !CTR_bPrepStop) {
    // pick the oldest queued item (FIFO = load/dictionary order)
    CTRPrepItem *piPick=NULL;
    LightLock_Lock(&CTR_lockPrep);
    for( INDEX i=0; i<CTR_PREP_MAXITEMS; i++) {
      CTRPrepItem &it = CTR_aPrep[i];
      if( it.iState==1 && (piPick==NULL || it.ulSeq<piPick->ulSeq)) piPick=&it;
    }
    if( piPick!=NULL) piPick->iState=2;
    LightLock_Unlock(&CTR_lockPrep);
    if( piPick==NULL) { svcSleepThread(2000000); continue; }
    // snapshot the source chain, then build from the snapshot only
    UBYTE *pubSnap = (UBYTE*)malloc( (size_t)piPick->slChainBytes);
    BOOL bOK=FALSE;
    if( pubSnap!=NULL) {
      memcpy( pubSnap, piPick->pulSrc, (size_t)piPick->slChainBytes);
      piPick->ulChk = CTR_Fnv1a32( pubSnap, (size_t)piPick->pixW * piPick->pixH * 4);
      LightLock_Lock(&CTR_lockPrep);
      const BOOL bRoom = (CTR_slPrepReadyBytes < CTR_PREP_MAXBYTES);
      LightLock_Unlock(&CTR_lockPrep);
      if( bRoom) bOK = CTR_PrepBuildItem( piPick, pubSnap);
      free( pubSnap);
    }
    LightLock_Lock(&CTR_lockPrep);
    if( bOK) {
      piPick->iState=3;
      CTR_ctPrepDone++;
      CTR_slPrepReadyBytes += piPick->slBytes;
    } else {
      CTR_PrepFreeItemBuffers( piPick);
      piPick->iState=0;
      CTR_ctPrepDiscarded++;
    }
    LightLock_Unlock(&CTR_lockPrep);
  }
}

void Sam3DSTexPrepStart(void)
{
  if( CTR_thrPrep!=NULL) return;
  INDEX iCore=-1;
  if( Sam3DSParCoreGranted(2)) iCore=2;
  else if( Sam3DSParCoreGranted(1)) iCore=1;
  if( iCore<0) {
    CPrintF( TRANS("SAM3DS B30 PREP start FAILED: no proven worker core -- inline uploads only\n"));
    return;
  }
  s32 iPrio = 0x30;
  svcGetThreadPriority(&iPrio, CUR_THREAD_HANDLE);
  CTR_bPrepStop=FALSE;
  CTR_thrPrep = threadCreate( CTR_PrepWorkerProc, NULL, 512*1024, (int)iPrio, (int)iCore, false);
  if( CTR_thrPrep==NULL) {
    CPrintF( TRANS("SAM3DS B30 PREP start FAILED: threadCreate core=%d returned NULL -- inline uploads only\n"), (int)iCore);
    return;
  }
  CTR_iPrepCore=iCore;
  CTR_bPrepEverStarted=TRUE;
  CTR_ullPrepStartMs = osGetTime();   // B30: the phase clock starts here
  INDEX ctQueued=0;
  LightLock_Lock(&CTR_lockPrep);
  for( INDEX i=0; i<CTR_PREP_MAXITEMS; i++) if( CTR_aPrep[i].iState==1) ctQueued++;
  LightLock_Unlock(&CTR_lockPrep);
  CPrintF( TRANS("SAM3DS B30 PREP start core=%d prio=0x%x queued=%d enqueued=%d\n"),
           (int)iCore, (unsigned)iPrio, (int)ctQueued,
           (int)CTR_ctPrepEnqueued);
}

void Sam3DSTexPrepStop(void)
{
  // SAM3DS B30 (patch 37): the item clear at the bottom of this
  // function invalidates prep state across a load boundary --
  // the incoming load may free and re-read the prepared
  // textures' frames, and ready bytes held for a dead world
  // would starve the new world's prep. But a session's INITIAL
  // load runs several preload windows back to back (two
  // DictionaryPreload_t calls per world load) before the worker
  // has ever started; clearing there throws away the earlier
  // windows' enqueues, which are exactly the widened set (the
  // B30 gate's first run: window 1 left queued=152, window 2's
  // entry wiped it, PREP start saw queued=12 -- B29's 11 all
  // over again). So the clear runs only once a worker exists
  // or has existed: bHadWorker / CTR_bPrepEverStarted mark the
  // load boundaries that follow a game-on. The join itself --
  // the lifecycle -- is unchanged: a running worker is always
  // stopped here, before the load window creates its own.
  const BOOL bHadWorker = (CTR_thrPrep!=NULL);
  if( CTR_thrPrep!=NULL) {
    CTR_bPrepStop=TRUE;
    threadJoin( CTR_thrPrep, U64_MAX);
    threadFree( CTR_thrPrep);
    CTR_thrPrep=NULL;
    CTR_iPrepCore=-1;
    CPrintF( TRANS("SAM3DS B30 PREP stop (load window opening) enqueued=%d prepared=%d hits=%d hitsopening=%d hitsfree=%d inline=%d discarded=%d cancelled=%d\n"),
             (int)CTR_ctPrepEnqueued, (int)CTR_ctPrepDone,
             (int)CTR_ctPrepHits, (int)CTR_ctPrepHitsOpening,
             (int)CTR_ctPrepHitsFree, (int)CTR_ctPrepInline,
             (int)CTR_ctPrepDiscarded, (int)CTR_ctPrepCancelled);
  }
  CTR_ullPrepStartMs = 0;
  if( bHadWorker || CTR_bPrepEverStarted) {
    LightLock_Lock(&CTR_lockPrep);
    for( INDEX i=0; i<CTR_PREP_MAXITEMS; i++) {
      CTR_PrepFreeItemBuffers( &CTR_aPrep[i]);
      CTR_aPrep[i].iState=0;
    }
    CTR_slPrepReadyBytes=0;
    LightLock_Unlock(&CTR_lockPrep);
  }
}

void Sam3DSTexPrepStats( INDEX *piCore, INDEX *piPrepared, INDEX *piBytes,
                         INDEX *piHits, INDEX *piInline, INDEX *piQueued,
                         INDEX *piDiscarded, INDEX *piActive,
                         INDEX *piEnqueued, INDEX *piCancelled,
                         INDEX *piHitsOpening, INDEX *piHitsFree)
{
  INDEX ctQueued=0;
  LightLock_Lock(&CTR_lockPrep);
  for( INDEX i=0; i<CTR_PREP_MAXITEMS; i++) {
    if( CTR_aPrep[i].iState==1 || CTR_aPrep[i].iState==2) ctQueued++;
  }
  LightLock_Unlock(&CTR_lockPrep);
  *piCore=CTR_iPrepCore;
  *piPrepared=CTR_ctPrepDone;
  *piBytes=(INDEX)CTR_slPrepReadyBytes;
  *piHits=CTR_ctPrepHits;
  *piInline=CTR_ctPrepInline;
  *piQueued=ctQueued;
  *piDiscarded=CTR_ctPrepDiscarded;
  *piActive=(CTR_thrPrep!=NULL) ? 1 : 0;
  *piEnqueued=CTR_ctPrepEnqueued;
  *piCancelled=CTR_ctPrepCancelled;
  *piHitsOpening=CTR_ctPrepHitsOpening;
  *piHitsFree=CTR_ctPrepHitsFree;
}

/* Claim a ready prepared item for this upload, verified against
 * the live source. On success the item's buffers are moved into
 * *pClaim (caller frees them with CTR_PrepFreeItemBuffers after
 * the level loop) and TRUE is returned. On any mismatch the item
 * is discarded and FALSE is returned -- the inline path runs. */
static BOOL CTR_PrepClaim( ULONG *pulTexture, PIX pixWidth, PIX pixHeight,
                           PIX pixPW, PIX pixPH, INDEX ctLevels,
                           CTRPrepItem *pClaim)
{
  const ULONG ulChk = CTR_Fnv1a32( (const UBYTE*)pulTexture,
                                   (size_t)pixWidth * pixHeight * 4);
  LightLock_Lock(&CTR_lockPrep);
  for( INDEX i=0; i<CTR_PREP_MAXITEMS; i++) {
    CTRPrepItem &it = CTR_aPrep[i];
    if( it.iState!=3 || it.pulSrc!=pulTexture
        || it.pixW!=pixWidth || it.pixH!=pixHeight) continue;
    BOOL bOK = (it.ulChk==ulChk) && (it.ctLevels==ctLevels)
               && (it.pixPW==pixPW) && (it.pixPH==pixPH);
    for( INDEX l=0; bOK && l<ctLevels; l++) {
      const PIX pixLW = Max( (PIX)8, (PIX)(pixPW >> l));
      const PIX pixLH = Max( (PIX)8, (PIX)(pixPH >> l));
      if( it.apubStage[l]==NULL
          || it.aslStage[l] != (size_t)(pixLW/8) * (pixLH/8) * 64 * 4) bOK=FALSE;
    }
    if( !bOK) {
      const SLONG slHad = it.slBytes;
      CTR_PrepFreeItemBuffers( &it);
      CTR_slPrepReadyBytes -= slHad;
      it.iState=0;
      CTR_ctPrepDiscarded++;
      LightLock_Unlock(&CTR_lockPrep);
      return FALSE;
    }
    *pClaim = it;
    CTR_slPrepReadyBytes -= it.slBytes;
    memset( &it, 0, sizeof(it));   // ownership moved to the claim
    LightLock_Unlock(&CTR_lockPrep);
    return TRUE;
  }
  LightLock_Unlock(&CTR_lockPrep);
  return FALSE;
}
#else  // SAM3DS_TEXPREP == 0: the lane is closed (patch 41 section 5)
/* Closed-lane stubs. The entry points stay linkable for every
 * existing call site (Texture.cpp's enqueue/cancel, WorldIO's
 * start, ParallelPreload's stop, Gfx_CTR's receipt) and do
 * nothing: no worker thread is ever created, no item is ever
 * recorded, no upload ever claims. CTR_PrepClaim /
 * CTR_PrepFreeItemBuffers are named by UploadTexture_CTR's
 * claim block, which is itself dead while closed
 * (CTR_bPrepEverStarted is never set -- Sam3DSTexPrepStart is
 * the stub below); they exist so that block still links. */
static void CTR_PrepFreeItemBuffers( CTRPrepItem *pi)
{
  (void)pi;
}
static BOOL CTR_PrepClaim( ULONG *pulTexture, PIX pixWidth, PIX pixHeight,
                           PIX pixPW, PIX pixPH, INDEX ctLevels,
                           CTRPrepItem *pClaim)
{
  (void)pulTexture; (void)pixWidth; (void)pixHeight;
  (void)pixPW; (void)pixPH; (void)ctLevels; (void)pClaim;
  return FALSE;
}
void Sam3DSTexPrepEnqueue( ULONG *pulFrames, PIX pixW, PIX pixH,
                           SLONG slChainBytes, BOOL bSingle)
{
  (void)pulFrames; (void)pixW; (void)pixH;
  (void)slChainBytes; (void)bSingle;
}
void Sam3DSTexPrepCancel( ULONG *pulFrames)
{
  (void)pulFrames;
}
void Sam3DSTexPrepStart(void)
{
}
void Sam3DSTexPrepStop(void)
{
}
void Sam3DSTexPrepStats( INDEX *piCore, INDEX *piPrepared, INDEX *piBytes,
                         INDEX *piHits, INDEX *piInline, INDEX *piQueued,
                         INDEX *piDiscarded, INDEX *piActive,
                         INDEX *piEnqueued, INDEX *piCancelled,
                         INDEX *piHitsOpening, INDEX *piHitsFree)
{
  *piCore=-1; *piPrepared=0; *piBytes=0; *piHits=0; *piInline=0;
  *piQueued=0; *piDiscarded=0; *piActive=0;
  *piEnqueued=0; *piCancelled=0; *piHitsOpening=0; *piHitsFree=0;
}
#endif // SAM3DS_TEXPREP

// Before releasing unused level textures, ensure queued draws have
// stopped referring to their backing memory.
// Never force-delete on a timeout; use the engine's original cleanup then.
BOOL Sam3DSCanTrimLevelTextures(void)
{
  if (!CTR_bC3DInit) return TRUE;
  if (__C3D_Context.entries == NULL) return FALSE;
  if (CTR_bInFrame) C3D_FrameSplit(0);
  return gxCmdQueueWait(&__C3D_Context, 100000000LL);  // 100 ms in ns
}

ULONG Sam3DSLevelTextureFreeKB(void)
{
  return (ULONG)(linearSpaceFree() >> 10);
}

// Retained as a frame-end hook for Build 51 overlays. Upload calls
// now consume all source bytes before returning to their owner.
void CTR_ProcessDeferredUploads(void) {}

void UploadTexture_CTR( ULONG *pulTexture, PIX pixWidth, PIX pixHeight, ULONG ulFormat, BOOL bNoDiscard)
{
  CTR_pLastTexture0=nullptr;
  (void)bNoDiscard;   // full re-upload always
  // SAM3DS B19 sub-timer: total wall time of this function, on
  // every exit path (scoped destructor). Observation only.
  CTRUploadTimer ctrUploadTimer;
  // SAM3DS (patch 12): the two silent early returns below are prime
  // suspects for Build 5's zero-upload run (Finding 3) -- capped logs.
  static INDEX ctB6UploadDropped = 0;
  if( pulTexture==NULL || pixWidth<=0 || pixHeight<=0) {
    if( ctB6UploadDropped<20) {
      ctB6UploadDropped++;
      CPrintF( TRANS("SAM3DS B21 upload dropped: bad source (data=%p %dx%d)\n"),
               (void*)pulTexture, (int)pixWidth, (int)pixHeight);
    }
    return;
  }

  CTRTexObj *ptx = CTR_apBoundTex[GFX_iActiveTexUnit];
  if( ptx==NULL) {
    // upload with nothing bound: nowhere to put the pixels (the OGL
    // backend would upload into texture 0, i.e. nowhere, too)
    if( ctB6UploadDropped<20) {
      ctB6UploadDropped++;
      CPrintF( TRANS("SAM3DS B21 upload dropped: nothing bound on unit %d\n"),
               (int)GFX_iActiveTexUnit);
    }
    return;
  }

  // pad non-power-of-two dims up (edge-clamped); SE textures are POT in
  // practice, this is a safety net
  PIX pixPW = 1; while( pixPW<pixWidth)  pixPW *= 2;
  PIX pixPH = 1; while( pixPH<pixHeight) pixPH *= 2;
  // SAM3DS (patch 18, crash-analysis-build11.md): citro3d's
  // C3D_TexInitWithParams rejects any axis below 8 -- proven from the
  // Build 11 ELF's disassembly of the function itself (axis-8 must not
  // exceed 1016, and the axis must be a power of two). SE level sets
  // are full of sub-8 axes (1x1, 8x1, 1x4, 2x1, ...): Hatshepsut's
  // first load logged 315 failed inits, i.e. 315 textures silently
  // missing. Raise each axis to the 8px tile minimum. The staging loop
  // below already edge-clamps the source into the padded dims, and on
  // a degenerate axis every padded row/column is a copy of the single
  // source row/column, so 0..1 UV sampling is unchanged.
  if( pixPW<8 || pixPH<8) {
    static INDEX ctB16TexPadLogged = 0;
    if( ctB16TexPadLogged<20) {
      ctB16TexPadLogged++;
      CPrintF( TRANS("SAM3DS B21 texpad %dx%d -> %dx%d (citro3d min axis 8)\n"),
               (int)pixWidth, (int)pixHeight,
               (int)Max( pixPW, (PIX)8), (int)Max( pixPH, (PIX)8));
    }
    if( pixPW<8) pixPW = 8;
    if( pixPH<8) pixPH = 8;
  }
  if( (pixPW!=pixWidth || pixPH!=pixHeight) && !CTR_bNPOTWarned) {
    CTR_bNPOTWarned = TRUE;
    CPrintF( TRANS("SAM3DS CTR: NPOT texture %dx%d padded to %dx%d\n"),
             pixWidth, pixHeight, pixPW, pixPH);
  }

  // SAM3DS B19 sub-timer: this call passed both validation returns
  // above -- count it as an upload.
  CTR_ctUploadCalls++;

  /* SAM3DS B35 (patch 42, intick spec sections 2.5 + 3.4):
   * the first-use in-tick upload lane. A call counts only when
   * the in-tick flag is set AND this texture object has never
   * completed this function (bTkFirstCounted, set at the end of
   * its first upload below). The TK_UPLOAD stamp is on ENTRY
   * (the spec's deliberate deviation: it names a room a stall
   * can be inside of); the ledger note lands at exit with the
   * summed level bytes the loop actually loaded. Outside a tick
   * this costs one volatile read (Sam3DSWitnessInTick). */
  const BOOL bTkCount = Sam3DSWitnessInTick() && !ptx->bTkFirstCounted;
  const u64 tmTkUp0 = bTkCount ? osGetTime() : 0;
  size_t slTkBytes = 0;
  if( bTkCount) Sam3DSWitnessStamp( SAM3DS_WP_TK_UPLOAD);

  const BOOL bSingle = (_tpCurrentCTR!=NULL) ? _tpCurrentCTR->tp_bSingleMipmap
                                              : _tpGlobal[GFX_iActiveTexUnit].tp_bSingleMipmap;
  // M5 used to rebuild the whole allocation at this frame's end,
  // reading a source buffer already releasable by the texture owner.
  // With the fused uploader, copy the exact desired chain once.
  const INDEX ctLevels = CTR_LevelCount( pixPW, pixPH, bSingle);

  // (re)allocate the C3D texture if shape changed
  if( ptx->bAllocated && (ptx->pixAllocW!=pixPW || ptx->pixAllocH!=pixPH || ptx->iLevels!=ctLevels)) {
    /* SAM3DS B40 SHDCENS (patch 47): realloc events are the
     * H-C (recycling) evidence. Print them as they happen,
     * with the freed block's address: a later allocation that
     * reissues this address while queued draws still name it
     * is visible in the census by address equality. */
    ptx->ctReallocs++;
    if( CTR_ShdCensMarkerPresent() && CTR_bWorldClipArmed) {
      static INDEX ctReallocPrints = 0;
      if( ctReallocPrints<160) {
        ctReallocPrints++;
        CPrintF( TRANS("SAM3DS B40 REALLOC name=%u old=%dx%d lv%d data=%p new=%dx%d lv%d n=%d\n"),
                 (unsigned)ptx->ulName,
                 (int)ptx->pixAllocW, (int)ptx->pixAllocH, (int)ptx->iLevels,
                 (void*)ptx->tex.data,
                 (int)pixPW, (int)pixPH, (int)ctLevels, (int)ptx->ctReallocs);
      }
    }
    C3D_TexDelete( &ptx->tex);
    ptx->bAllocated = FALSE;
  }
  const BOOL bNewTexture = !ptx->bAllocated;
  if( bNewTexture) {
    C3D_TexInitParams prm = { (u16)pixPW, (u16)pixPH, (u8)(ctLevels-1), GPU_RGBA8, GPU_TEX_2D, false };
    if( !C3D_TexInitWithParams( &ptx->tex, NULL, prm)) {
      CPrintF( TRANS("SAM3DS CTR: C3D_TexInit %dx%d x%d levels failed\n"), pixPW, pixPH, ctLevels);
      /* SAM3DS B43 (patch 50, item 4): linear-heap receipt on the
       * first 4 failures -- the Azahar gate boots the .3dsx (no
       * CIA memory mode), so libctru's auto split there is
       * ~32 MB linear vs ~84 MB under the CIA's 178 MB grant.
       * This line says which world each run lived in. */
      {
        static INDEX ctMemFailLogged = 0;
        if( ctMemFailLogged<4) {
          ctMemFailLogged++;
          extern u32 __ctru_linear_heap_size;
          CPrintF( TRANS("SAM3DS B43 MEMFAIL linear=%uKB linfree=%uKB\n"),
                   (unsigned)(__ctru_linear_heap_size>>10),
                   (unsigned)(linearSpaceFree()>>10));
        }
      }
      return;
    }
    ptx->bAllocated = TRUE;
    ptx->pixAllocW = pixPW;
    ptx->pixAllocH = pixPH;
    ptx->iLevels = ctLevels;
    // sane defaults until the first bind applies real params
    C3D_TexSetFilter( &ptx->tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap( &ptx->tex, GPU_REPEAT, GPU_REPEAT);
  }
  ptx->pixW = pixWidth;
  ptx->pixH = pixHeight;
  ptx->ulFormat = ulFormat;
  // Build 19: each upload starts from the full allocated chain;
  // the mip walk below re-clamps maxLevel only if it breaks early.
  if( ptx->bAllocated) ptx->tex.maxLevel = (u8)(ctLevels-1);
  // SAM3DS B24: a fresh upload supersedes any pending DEEPCHK.
  ptx->bDeepChkPending = FALSE;

  // patch 09 marker, Build 5: cap raised 8 -> 200 -- Build 4's log
  // went blind after 8 prints, before the menu's first upload burst
  // (crash-analysis-build4.md). Allocation succeeded and the level
  // loop is about to run.
  static INDEX ctF1Uploads = 0;
  if( ctF1Uploads<200) {
    ctF1Uploads++;
    CPrintF( TRANS("SAM3DS F1 upload %dx%d lv%d\n"),
             (int)pixWidth, (int)pixHeight, (int)ctLevels);
  }
  CTR_GxBudgetCheck( "upload");

  // walk the engine's mip chain in the source buffer and upload ours.
  // Source pixels are ULONGs whose memory bytes are R,G,B,A; PICA
  // GPU_RGBA8 texels are A,B,G,R in memory (3dbrew) -- see the design
  // doc for the byte-order note and the one-line flip if hardware
  // disagrees.
  const ULONG *pulLevel = pulTexture;

  /* SAM3DS B29 (patch 36): claim a prepared item for this upload,
   * verified against the live source (see CTR_PrepClaim). On a
   * claim, the level loop below consumes the prepared staging
   * buffers in place of its own conversion+swizzle; every other
   * step is the unchanged inline code. On no claim the exact
   * inline path runs and the miss is counted (once the worker
   * has ever started, so load-phase uploads before game-on do
   * not pollute the receipt). */
  CTRPrepItem prepClaim;
  memset( &prepClaim, 0, sizeof(prepClaim));
  BOOL bPrepClaimed = FALSE;
  BOOL bPrepHitCounted = FALSE;
  if( CTR_bPrepEverStarted) {
    bPrepClaimed = CTR_PrepClaim( pulTexture, pixWidth, pixHeight,
                                  pixPW, pixPH, ctLevels, &prepClaim);
    if( !bPrepClaimed) CTR_ctPrepInline++;
  }

  // Small mip levels can use stack scratch: TexLoadImage copies the
  // bytes synchronously into linear memory before this scope returns.
  alignas(16) UBYTE aubSmallStage[4096+64];
  for( INDEX iLevel=0; iLevel<ctLevels; iLevel++) {
    const PIX pixSW = Max( (PIX)1, (PIX)(pixWidth  >> iLevel));   // source dims
    const PIX pixSH = Max( (PIX)1, (PIX)(pixHeight >> iLevel));
    const PIX pixLW = Max( (PIX)8, (PIX)(pixPW >> iLevel));       // staging dims (tile-padded)
    const PIX pixLH = Max( (PIX)8, (PIX)(pixPH >> iLevel));
    // SAM3DS B19 sub-timer: one level walked, at its padded dims.
    CTR_ctUploadLevels++;
    CTR_ullUploadPaddedTexels += (unsigned long long)pixLW * (unsigned long long)pixLH;
    // convert to a linear padded RGBA8 buffer (edge-clamped)
    // SAM3DS B29: level 0 may borrow the worker's prepared linear
    // buffer (identical bytes, produced by the same loop on the
    // worker); it is read by the captures below and never freed
    // here -- the claim teardown after the loop owns it.
    // SAM3DS B29: this level's prepared staging buffer, if the
    // claim carries one of exactly the size this loop would
    // produce (the citro3d-size cross-check below still runs and
    // still governs). When borrowed, the conversion+swizzle for
    // this level is skipped entirely -- that is the offload.
    BOOL bStageBorrowed = bPrepClaimed
      && prepClaim.apubStage[iLevel]!=NULL
      && prepClaim.aslStage[iLevel]==(size_t)(pixLW/8) * (pixLH/8) * 64 * 4;
    const size_t slLevel = C3D_TexCalcLevelSize( ptx->tex.size, iLevel);
    const size_t slExpect = (size_t)(pixLW/8) * (pixLH/8) * 64 * 4;
    // Newly owned linear storage only; the unchanged fallback handles
    // prepared buffers, existing textures and unusual layout sizes.
    const BOOL bFused = !bPrepClaimed && slLevel==slExpect;
    UBYTE *pubDirect = (bNewTexture && bFused)
      ? (UBYTE*)C3D_Tex2DGetImagePtr( &ptx->tex, iLevel, NULL) : NULL;
    UBYTE *pubLin = NULL;
    BOOL bLinBorrowed = FALSE;
    if( bFused) {
      // No padded intermediate buffer is needed for the fused write.
    } else if( bPrepClaimed && iLevel==0 && prepClaim.pubLin0!=NULL) {
      pubLin = prepClaim.pubLin0;
      bLinBorrowed = TRUE;
    } else if( bStageBorrowed) {
      pubLin = NULL;   // not needed: the swizzle input is already staged
    } else {
      pubLin = (UBYTE*)malloc( (size_t)pixLW * pixLH * 4);
    }
    // SAM3DS (patch 21, Build 15): TEXHIT-tag the linear staging
    // buffer (no-op outside the load registry window). The label
    // names the bound texture's GL name -- the texture's file name
    // is not reachable from this backend function.
    if( pubLin!=NULL && !bLinBorrowed) {
      char strTexLabel[64];
      snprintf( strTexLabel, sizeof(strTexLabel), "lin:tex=%u %dx%d lv%d",
                (unsigned)ptx->ulName, (int)pixLW, (int)pixLH, (int)iLevel);
      Sam3DSTexTag( pubLin, (SLONG)((size_t)pixLW * pixLH * 4), strTexLabel);
    }
    if( pubLin==NULL && !bStageBorrowed && !bFused) {
      // patch 10/F1: never fail silently (was a bare return)
      CPrintF( TRANS("SAM3DS CTR: upload linear malloc failed %dx%d level %d\n"),
               (int)pixLW, (int)pixLH, (int)iLevel);
      if( bPrepClaimed) CTR_PrepFreeItemBuffers( &prepClaim);
      return;
    }
    if( !bLinBorrowed && pubLin!=NULL) {
      const UBYTE *pubSrcB = (const UBYTE*)pulLevel;
      for( PIX y=0; y<pixLH; y++) {
        const PIX sy = Min( y, pixSH-1);
        for( PIX x=0; x<pixLW; x++) {
          const PIX sx = Min( x, pixSW-1);
          const UBYTE *pubPx = pubSrcB + ((size_t)sy*pixSW + sx)*4;
          UBYTE *pubDst = pubLin + ((size_t)y*pixLW + x)*4;
          pubDst[0] = pubPx[3];   // A
          pubDst[1] = pubPx[2];   // B
          pubDst[2] = pubPx[1];   // G
          pubDst[3] = pubPx[0];   // R
        }
      }
    }
    // Build 18 (patch 24): capture level 0's (0,0) and centre texels
    // from this pre-swizzle linear buffer (bytes are A,B,G,R; stored
    // as r,g,b) -- the generalisation of patch 17's ORIENT corner
    // readback from tex 1 to every texture, per the texture-verdict
    // spec section 4. Two texel reads per upload; no rendering change.
    if( iLevel==0) {
      const UBYTE *pub00 = pubLin ? pubLin : (const UBYTE*)pulLevel;
      const UBYTE *pubCC = pubLin
        ? pubLin + ((size_t)(pixLH/2)*pixLW + pixLW/2)*4
        : (const UBYTE*)(pulLevel + (size_t)Min(pixLH/2,pixSH-1)*pixSW
                                           + Min(pixLW/2,pixSW-1));
      ptx->ubSrc00[0] = pub00[pubLin?3:0]; ptx->ubSrc00[1] = pub00[pubLin?2:1];
      ptx->ubSrc00[2] = pub00[pubLin?1:2];
      ptx->ubSrcCC[0] = pubCC[pubLin?3:0]; ptx->ubSrcCC[1] = pubCC[pubLin?2:1];
      ptx->ubSrcCC[2] = pubCC[pubLin?1:2];
      ptx->bHasSrcTexels = TRUE;
      // Build 19 (investigation section 4, seam 3): extend the
      // stored capture with the FNV-1a checksum over the SOURCE
      // buffer's level-0 bytes (pulTexture, pixWidth*pixHeight*4),
      // and print it capped with the object name + dims -- a
      // checksum here that differs from Texture.cpp's at-upload
      // line for the same texture convicts this seam / a mis-bound
      // upload (H2); equality everywhere closes the engine lane.
      ptx->ulSrcChk = CTR_Fnv1a32( (const UBYTE*)pulTexture,
                                   (size_t)pixWidth * pixHeight * 4);
      ptx->bHasSrcChk = TRUE;
      // SAM3DS B24 (patch 31, DEEPCHK): level-0 source average
      // colour. Source bytes are R,G,B,A per texel. A correctly
      // sampled deepest mip level converges to this average, so
      // it is the reference the DEEPCHK readback is judged
      // against (and the number the verdict's host-side texture
      // averages are compared with).
      {
        unsigned long long ullR = 0, ullG = 0, ullB = 0;
        const UBYTE *pubAvg = (const UBYTE*)pulTexture;
        const size_t ctTexels = (size_t)pixWidth * pixHeight;
        for( size_t iT=0; iT<ctTexels; iT++) {
          ullR += pubAvg[iT*4+0];
          ullG += pubAvg[iT*4+1];
          ullB += pubAvg[iT*4+2];
        }
        if( ctTexels>0) {
          ptx->ubSrcAvg[0] = (UBYTE)(ullR / ctTexels);
          ptx->ubSrcAvg[1] = (UBYTE)(ullG / ctTexels);
          ptx->ubSrcAvg[2] = (UBYTE)(ullB / ctTexels);
        }
      }
      {
        static INDEX ctTexChkLogged = 0;
        if( ctTexChkLogged<128) {
          ctTexChkLogged++;
          CPrintF( TRANS("SAM3DS B21 TEXCHK at-capture name=%u dims=%dx%d chk=%08x c00=(%d,%d,%d) ccc=(%d,%d,%d)\n"),
                   (unsigned)ptx->ulName, (int)pixWidth, (int)pixHeight,
                   (unsigned)ptx->ulSrcChk,
                   (int)ptx->ubSrc00[0], (int)ptx->ubSrc00[1], (int)ptx->ubSrc00[2],
                   (int)ptx->ubSrcCC[0], (int)ptx->ubSrcCC[1], (int)ptx->ubSrcCC[2]);
        }
      }
    }
    // Check the citro3d layout before either tiled write path.
    // patch 10/F1: cross-check citro3d's level size against the tiled
    // size implied by our staging dims (pixLW/pixLH). On mismatch, log
    // the numbers, keep level 0, and skip the rest of the chain -- a
    // size disagreement here is how a swizzle stomp would be born.
    if( slLevel != slExpect) {
      CPrintF( TRANS("SAM3DS CTR: level size mismatch %dx%d level %d: citro3d %d vs staging %d -- level 0 only\n"),
               (int)pixLW, (int)pixLH, (int)iLevel, (int)slLevel, (int)slExpect);
      if( iLevel>0) {
        // Build 19 MIP FIX (fetch audit's prime suspect; verdict
        // Build 19 item 2(b)): the walk is about to BREAK, leaving
        // levels iLevel..ctLevels-1 ALLOCATED but never written --
        // uninitialised linearAlloc memory the GPU would happily
        // sample on minified world faces (menu draws sit at LOD 0
        // and never touch them, which is the menu/world divergence).
        // CLAMP the texture's LOD maxLevel to the last level
        // actually written (iLevel-1; C3D_Tex's maxLevel field in
        // the lodParam union is the params equivalent in this
        // citro3d -- there is no C3D_TexSetLodParam function) so
        // the GPU can never sample an unwritten level. When the
        // walk completes fully this code never runs and behaviour
        // is byte-identical to Build 18.
        ptx->tex.maxLevel = (u8)(iLevel-1);
        if( !ptx->bMipClampLogged) {
          ptx->bMipClampLogged = TRUE;
          CPrintF( TRANS("SAM3DS B21 MIPCLAMP name=%u dims=%dx%d levels-alloc=%d levels-written=%d maxlevel=%d\n"),
                   (unsigned)ptx->ulName, (int)pixWidth, (int)pixHeight,
                   (int)ctLevels, (int)iLevel, (int)(iLevel-1));
        }
        if( pubLin!=NULL && !bLinBorrowed) { Sam3DSTexUntag( pubLin); free( pubLin); }
        break;
      }
    }
    // staging buffer with a 64-byte tail canary (patch 10/F1): a
    // swizzle stomp becomes a named log line, not a later malloc abort
    // SAM3DS B29: a borrowed prepared buffer arrives already
    // swizzled with its canary tail set (the worker's build does
    // both); the canary check below verifies it exactly as it
    // verifies an inline buffer.
    UBYTE *pubStage = NULL;
    BOOL bStageHeap = FALSE;
    if( pubDirect!=NULL) {
      pubStage = pubDirect;
      CTR_TileEngineRGBA( (u32*)pubDirect, (const u32*)pulLevel,
                          pixSW, pixSH, pixLW, pixLH);
    } else if( bStageBorrowed && slLevel==prepClaim.aslStage[iLevel]) {
      pubStage = prepClaim.apubStage[iLevel];
    } else {
      bStageBorrowed = FALSE;   // citro3d size disagrees: inline staging
      if (bFused && slLevel<=4096) pubStage=aubSmallStage;
      else {
        pubStage = (UBYTE*)malloc( (slLevel ? slLevel : 1) + 64);
        bStageHeap = TRUE;
      }
    }
    // SAM3DS (patch 21, Build 15): TEXHIT-tag the swizzle staging
    // buffer -- its 8x8 RGBA8 tiles are the exact 256 B records of
    // build16/sprayer-source-audit.md. Tag size excludes the
    // 64-byte canary tail.
    if( bStageHeap && pubStage!=NULL) {
      char strTexLabel[64];
      snprintf( strTexLabel, sizeof(strTexLabel), "stage:tex=%u %dx%d lv%d",
                (unsigned)ptx->ulName, (int)pixLW, (int)pixLH, (int)iLevel);
      Sam3DSTexTag( pubStage, (SLONG)slLevel, strTexLabel);
    }
    if( pubStage==NULL) {
      // patch 10/F1: never fail silently (was a bare return)
      CPrintF( TRANS("SAM3DS CTR: upload staging malloc failed %dx%d level %d\n"),
               (int)pixLW, (int)pixLH, (int)iLevel);
      if( pubLin!=NULL && !bLinBorrowed) { Sam3DSTexUntag( pubLin); free( pubLin); }
      if( bPrepClaimed) CTR_PrepFreeItemBuffers( &prepClaim);
      return;
    }
    if( pubDirect==NULL && !bStageBorrowed) {
      memset( pubStage + slLevel, 0xA5, 64);
      if (bFused)
        CTR_TileEngineRGBA((u32*)pubStage,(const u32*)pulLevel,pixSW,pixSH,pixLW,pixLH);
      else CTR_SwizzleLevel( pubStage, slLevel, pubLin, pixLW, pixLH);
    }
    // patch 17 (ORIENTLOG item 2): when the ORIENT probe texture's
    // level 0 goes through, read the four corner texels back from the
    // SOURCE (linear, pre-swizzle) and the STAGED (post-swizzle)
    // buffers and print both. Any permutation of the staged corners
    // relative to the source corners IS the data-layout transform,
    // named in numbers before any photo is taken. Staged texel bytes
    // are A,B,G,R; both lines print (r,g,b,a).
    if( iLevel==0 && CTR_ulOrientTexName!=0 && ptx->ulName==CTR_ulOrientTexName) {
      const PIX pixCX[4] = { 0, pixLW-1, 0, pixLW-1 };
      const PIX pixCY[4] = { 0, 0, pixLH-1, pixLH-1 };
      INDEX aiSrc[4][4], aiStg[4][4];
      for( INDEX iC=0; iC<4; iC++) {
        const UBYTE *pubS = pubLin
          ? pubLin + ((size_t)pixCY[iC]*pixLW + pixCX[iC])*4
          : (const UBYTE*)(pulLevel + (size_t)Min(pixCY[iC],pixSH-1)*pixSW
                                    + Min(pixCX[iC],pixSW-1));
        aiSrc[iC][0] = pubS[pubLin?3:0]; aiSrc[iC][1] = pubS[pubLin?2:1];
        aiSrc[iC][2] = pubS[pubLin?1:2]; aiSrc[iC][3] = pubS[pubLin?0:3];
        const PIX pixTX = pixCX[iC]/8, pixTY = pixCY[iC]/8;
        const size_t slT = ((size_t)pixTY * (pixLW/8) + pixTX) * 256
                         + CTR_MortonIndex( pixCX[iC]%8, pixCY[iC]%8) * 4;
        const UBYTE *pubT = pubStage + slT;
        aiStg[iC][0] = pubT[3]; aiStg[iC][1] = pubT[2];
        aiStg[iC][2] = pubT[1]; aiStg[iC][3] = pubT[0];
      }
      CPrintF( TRANS("SAM3DS B21 ORIENT src TL=(%d,%d,%d,%d) TR=(%d,%d,%d,%d) BL=(%d,%d,%d,%d) BR=(%d,%d,%d,%d)\n"),
               aiSrc[0][0], aiSrc[0][1], aiSrc[0][2], aiSrc[0][3],
               aiSrc[1][0], aiSrc[1][1], aiSrc[1][2], aiSrc[1][3],
               aiSrc[2][0], aiSrc[2][1], aiSrc[2][2], aiSrc[2][3],
               aiSrc[3][0], aiSrc[3][1], aiSrc[3][2], aiSrc[3][3]);
      CPrintF( TRANS("SAM3DS B21 ORIENT stg TL=(%d,%d,%d,%d) TR=(%d,%d,%d,%d) BL=(%d,%d,%d,%d) BR=(%d,%d,%d,%d)\n"),
               aiStg[0][0], aiStg[0][1], aiStg[0][2], aiStg[0][3],
               aiStg[1][0], aiStg[1][1], aiStg[1][2], aiStg[1][3],
               aiStg[2][0], aiStg[2][1], aiStg[2][2], aiStg[2][3],
               aiStg[3][0], aiStg[3][1], aiStg[3][2], aiStg[3][3]);
    }
    if( pubLin!=NULL && !bLinBorrowed) { Sam3DSTexUntag( pubLin); free( pubLin); }
    BOOL bCanaryOK = TRUE;
    for( INDEX iCanary=0; pubDirect==NULL && iCanary<64; iCanary++) {
      if( pubStage[slLevel+iCanary] != 0xA5) { bCanaryOK = FALSE; break; }
    }
    if( !bCanaryOK) {
      CPrintF( TRANS("SAM3DS CTR: swizzle canary stomped %dx%d level %d -- chain aborted\n"),
               (int)pixLW, (int)pixLH, (int)iLevel);
      if( bStageHeap) { Sam3DSTexUntag( pubStage); free( pubStage); }
      break;   // do not upload from a stomped buffer
    }
    // Build 8 (patch 14, crash-analysis-build7.md): NO budget check
    // inside the level loop. The Build 5 placement let the force-cycle
    // split a texture's mip chain across two frames (it fired twice
    // in Build 7's first frame). Lane A's citro3d source audit closed
    // the premise too: our textures live in LINEAR memory, so
    // C3D_TexLoadImage is a synchronous CPU memcpy -- zero GX queue
    // entries -- and C3D_TexFlush + the FrameEnd linear-heap flush
    // make the data GPU-visible regardless of frame boundaries. The
    // budget check at this function's entry ("upload") still bounds
    // the frame; the per-level CTR_GxSubmit bookkeeping is kept as
    // conservative accounting for genuinely queue-consuming work.
    if( pubDirect==NULL) C3D_TexLoadImage( &ptx->tex, pubStage, GPU_TEXFACE_2D, iLevel);
    /* SAM3DS B36 (patch 43, M4): NO budget booking here any
     * more. TexLoadImage is a synchronous CPU memcpy into
     * linear memory -- it submits ZERO GX queue entries (the
     * fact this function's own Build 8 comment already
     * records), yet the per-level booking fed CTR_ctGxSinceBegin
     * and manufactured the menu burst's force-cycles (two in
     * B35's first menu frame). The witness upload stamp below
     * stays; lsub's UPL class now books only at real queue
     * submissions elsewhere. Receipt: a menu burst with zero
     * gx-budget reset lines. */
    if( bTkCount) slTkBytes += slLevel;   // SAM3DS B35: ledger bytes
    Sam3DSWitnessStamp( SAM3DS_WP_UPLOAD);   // SAM3DS B31: witness
    // SAM3DS B29: first prepared level actually loaded = the hit
    // SAM3DS B30: the hit is also split by phase (opening vs
    // free play) at the moment it lands.
    // SAM3DS B34: gated with the lane (patch 41 section 5) --
    // bStageBorrowed can only be set by a successful claim,
    // which the closed lane never grants.
#if SAM3DS_TEXPREP
    if( bStageBorrowed && !bPrepHitCounted) {
      bPrepHitCounted = TRUE;
      CTR_ctPrepHits++;
      if( CTR_PrepInOpeningPhase()) CTR_ctPrepHitsOpening++;
      else CTR_ctPrepHitsFree++;
    }
#endif
    // SAM3DS B24 (patch 31, DEEPCHK): at the deepest level of a
    // deep-chained texture, capture the staged centre texel (from
    // the post-swizzle staging buffer, bytes A,B,G,R) before it is
    // freed; the readback at first bind completes the triple.
    /* SAM3DS B40 (patch 47): shadow-class DEEPCHK capture. The
     * B24 gate (>=64x64) never arms for shadow maps (32x64,
     * 64x32, 16x16...), leaving their mip tails the one
     * unverified span of the SHD path: EXP-3 proved level 0
     * byte-exact while the world still flattens, and a
     * minified surface samples mostly the tail. With the
     * shdcens marker present, deep-chained uploads in the
     * shadow size class (<=256 per axis) get the same
     * staged-deep capture, on their own cap. */
    static INDEX CTR_ctShdDeepChk = 0;
    const BOOL bShdDeepArm = CTR_ShdCensMarkerPresent()
      && iLevel==ctLevels-1 && ctLevels>=3
      && pixWidth<=1024 && pixHeight<=1024 && CTR_ctShdDeepChk<48;
    if( bShdDeepArm) CTR_ctShdDeepChk++;
    if( (iLevel==ctLevels-1 && ctLevels>=3
        && pixWidth>=64 && pixHeight>=64 && CTR_ctDeepChk<48)
        || bShdDeepArm) {
      const PIX pixCX = pixLW/2, pixCY = pixLH/2;
      const size_t slT = ((size_t)(pixCY/8) * (pixLW/8) + (pixCX/8)) * 256
                       + (size_t)CTR_MortonIndex( pixCX%8, pixCY%8) * 4;
      const UBYTE *pubT = pubStage + slT;
      ptx->ubDeepStaged[0] = pubT[3];
      ptx->ubDeepStaged[1] = pubT[2];
      ptx->ubDeepStaged[2] = pubT[1];
      ptx->iDeepLevel = iLevel;
      ptx->bDeepChkPending = TRUE;
      CTR_ctDeepChk++;
    }
    /* SAM3DS B40 (patch 47): upload-time tail triple, printed
     * for WORLD-ARMED uploads on its own cap (the v3 print
     * rode the capture cap and the load era consumed all 48
     * before the first shadow upload). The bind-time DEEPCHK
     * readback proved unreliable in gate conditions (EXP-5a:
     * NOREAD / crash before rebind), so the three numbers are
     * printed HERE, where all of them are in hand: the level-0
     * source average (ubSrcAvg, captured at level 0 of this
     * walk), the deepest level's centre texel in the SOURCE
     * chain (srctail, read from the caller's buffer at the
     * walk's own offsets), and the deepest centre texel as
     * staged for the GPU (stageddeep, recomputed from this
     * level's staging buffer). srctail wild -> the caller's
     * chain is broken below level 0; srctail sane but
     * stageddeep wild -> the wrapper's walk/swizzle breaks
     * the tail; both sane -> the fault is in the GPU's level
     * fetch. */
    if( CTR_ShdCensMarkerPresent() && CTR_bWorldClipArmed
        && iLevel==ctLevels-1 && ctLevels>=3 && pubStage!=NULL) {
      static INDEX ctTailPrints = 0;
      if( ctTailPrints<96) {
        ctTailPrints++;
        const PIX pixCX2 = pixLW/2, pixCY2 = pixLH/2;
        const size_t slT2 = ((size_t)(pixCY2/8) * (pixLW/8) + (pixCX2/8)) * 256
                          + (size_t)CTR_MortonIndex( pixCX2%8, pixCY2%8) * 4;
        const UBYTE *pubT2 = pubStage + slT2;
        const UBYTE *pubSrcTail = (const UBYTE*)pulTexture;
        size_t slOff = 0;
        for( INDEX l=0; l<ctLevels-1; l++) {
          slOff += (size_t)Max( (PIX)1, (PIX)(pixWidth>>l))
                 * (size_t)Max( (PIX)1, (PIX)(pixHeight>>l)) * 4;
        }
        const PIX pixTW = Max( (PIX)1, (PIX)(pixWidth>>(ctLevels-1)));
        const PIX pixTH = Max( (PIX)1, (PIX)(pixHeight>>(ctLevels-1)));
        const UBYTE *pubTC = pubSrcTail + slOff
          + ((size_t)(pixTH/2) * pixTW + (pixTW/2)) * 4;
        CPrintF( TRANS("SAM3DS B40 TAILCHK name=%u dims=%dx%d levels=%d srcavg=(%d,%d,%d) srctail=(%d,%d,%d) stageddeep=(%d,%d,%d) chk=%08x\n"),
                 (unsigned)ptx->ulName, (int)pixWidth, (int)pixHeight,
                 (int)ctLevels,
                 (int)ptx->ubSrcAvg[0], (int)ptx->ubSrcAvg[1], (int)ptx->ubSrcAvg[2],
                 (int)pubTC[0], (int)pubTC[1], (int)pubTC[2],
                 (int)pubT2[3], (int)pubT2[2], (int)pubT2[1],
                 (unsigned)ptx->ulSrcChk);
      }
    }
    if( bStageHeap) { Sam3DSTexUntag( pubStage); free( pubStage); }
    // advance to the next engine mip level
    pulLevel += (size_t)pixSW * pixSH;
  }
  // SAM3DS B29: the claim's buffers are consumed/discarded here,
  // whichever levels the loop used them for.
  if( bPrepClaimed) CTR_PrepFreeItemBuffers( &prepClaim);
  // patch 10/F2: serialise the first upload batch of the first frame
  static BOOL bF2UploadSynced = FALSE;
  if( CTR_bFirstFrame && !bF2UploadSynced) {
    bF2UploadSynced = TRUE;
    C3D_FrameSync();
  }
  // Record the installed chain before the optional sampler clamp.
  ptx->ubNaturalMaxLevel = ptx->tex.maxLevel;
  // SAM3DS B40 SHDCENS: last-upload stamp (see CTRTexObj).
  ptx->iLastUpLevels = ctLevels;
  ptx->pDataAtUpload = ptx->tex.data;
  if( CTR_iTexArmApplied>0) ptx->tex.maxLevel = 0;
  C3D_TexFlush( &ptx->tex);
  /* SAM3DS B35 (patch 42, intick spec section 3.4): the first
   * completed upload of this texture object, inside a tick --
   * set the first-use bit and book the call into the ledger.
   * (Failure exits above never reach here: a texture whose
   * upload died mid-walk counts at its first COMPLETED upload,
   * which is the spec's "has never completed this function".) */
  if( bTkCount) {
    ptx->bTkFirstCounted = TRUE;
    Sam3DSWitnessTickNoteUpload( (INDEX)slTkBytes,
                                 (INDEX)(osGetTime() - tmTkUp0));
  }
}

/* SAM3DS B39: the C3D_Tex object's OWN wrap, decoded from
 * tex.param (GPU_TEXTURE_WRAP_S at bits 12..13, _T at bits 8..9;
 * 0=CLAMP_TO_EDGE, 1=CLAMP_TO_BORDER, 2=REPEAT, 3=MIRRORED). */
static INDEX CTR_WrapObjS( const CTRTexObj *ptx)
{ return (INDEX)((ptx->tex.param>>12) & 3); }
static INDEX CTR_WrapObjT( const CTRTexObj *ptx)
{ return (INDEX)((ptx->tex.param>>8) & 3); }

static INDEX CTR_ctWrapBindPrints = 0;

/* SAM3DS B39 HUDAB per-name bind census (first 3 binds per name) */
#define CTR_HUDAB_MAXNAMES 96
static ULONG CTR_aulHudABNames[CTR_HUDAB_MAXNAMES];
static INDEX CTR_actHudABBinds[CTR_HUDAB_MAXNAMES];
static INDEX CTR_ctHudABNames = 0;

// apply changed texture params to the texture bound on the active unit
// (mirrors MimicTexParams_OGL: tpLocal is the texture's persistent
// params, mutated toward _tpGlobal)
void MimicTexParams_CTR( CTexParams &tpLocal)
{
  CTRTexObj *ptx = CTR_apBoundTex[GFX_iActiveTexUnit];

  // SAM3DS B39 WRAPAB/HUDAB bind census (marker-gated; see the
  // instrument block at ctr_SetTextureWrapping). Logged BEFORE
  // any param below is applied: _tpGlobal (what the engine last
  // asked for) vs tpLocal (what this texture's record believes
  // is applied) vs the object's own param wrap (what the GPU
  // will actually do). The split between the three IS the
  // experiment, next to the forced-REPEAT frames.
  const BOOL bWrapAB = CTR_WrapABMarkerPresent();
  if( bWrapAB && ptx!=NULL && ptx->bAllocated && CTR_bWorldClipArmed
      && ptx->pixW>=128 && ptx->pixH>=128 && ptx->iLevels>=2
      && CTR_ctWrapBindPrints<200) {
    CTR_ctWrapBindPrints++;
    CPrintF( TRANS("SAM3DS B39 WRAPBIND name=%u unit=%d dims=%dx%d lv=%d glob=(%d,%d) loc=(%d,%d) obj=(%d,%d)\n"),
             (unsigned)ptx->ulName, (int)GFX_iActiveTexUnit,
             (int)ptx->pixW, (int)ptx->pixH, (int)ptx->iLevels,
             (int)_tpGlobal[GFX_iActiveTexUnit].tp_eWrapU,
             (int)_tpGlobal[GFX_iActiveTexUnit].tp_eWrapV,
             (int)tpLocal.tp_eWrapU, (int)tpLocal.tp_eWrapV,
             (int)CTR_WrapObjS( ptx), (int)CTR_WrapObjT( ptx));
  }
  if( CTR_HudABMarkerPresent() && ptx!=NULL && CTR_bWorldClipArmed
      && ptx->pixW<=256 && ptx->pixH<=256) {
    INDEX iSlot = -1;
    for( INDEX i=0; i<CTR_ctHudABNames; i++) {
      if( CTR_aulHudABNames[i]==ptx->ulName) { iSlot = i; break; }
    }
    if( iSlot<0 && CTR_ctHudABNames<CTR_HUDAB_MAXNAMES) {
      iSlot = CTR_ctHudABNames++;
      CTR_aulHudABNames[iSlot] = ptx->ulName;
      CTR_actHudABBinds[iSlot] = 0;
    }
    if( iSlot>=0 && CTR_actHudABBinds[iSlot]<3) {
      CTR_actHudABBinds[iSlot]++;
      CPrintF( TRANS("SAM3DS B39 HUDBIND name=%u unit=%d dims=%dx%d lv=%d alloc=%d filt=%d objwrap=(%d,%d) src00=(%d,%d,%d) srccc=(%d,%d,%d)\n"),
               (unsigned)ptx->ulName, (int)GFX_iActiveTexUnit,
               (int)ptx->pixW, (int)ptx->pixH, (int)ptx->iLevels,
               (int)ptx->bAllocated, (int)tpLocal.tp_iFilter,
               (int)(ptx->bAllocated ? CTR_WrapObjS( ptx) : -1),
               (int)(ptx->bAllocated ? CTR_WrapObjT( ptx) : -1),
               (int)ptx->ubSrc00[0], (int)ptx->ubSrc00[1], (int)ptx->ubSrc00[2],
               (int)ptx->ubSrcCC[0], (int)ptx->ubSrcCC[1], (int)ptx->ubSrcCC[2]);
    }
  }

  // filtering (sourced from _tpGlobal[0], as in the OGL backend)
  if( tpLocal.tp_iFilter != _tpGlobal[0].tp_iFilter) {
    if( ptx!=NULL && ptx->bAllocated) {
      const INDEX iFilter = _tpGlobal[0].tp_iFilter;
      INDEX iMag = iFilter/100;          // 0=same as min, 1=nearest, 2=linear
      INDEX iMin = (iFilter/10) % 10;    // 1=nearest, 2=linear
      INDEX iMip = iFilter % 10;         // 0=none, 1=nearest, 2=linear
      if( iMag==0) iMag = iMin;
      if( tpLocal.tp_bSingleMipmap) iMip = 0;
      C3D_TexSetFilter( &ptx->tex,
                        iMag==1 ? GPU_NEAREST : GPU_LINEAR,
                        iMin==1 ? GPU_NEAREST : GPU_LINEAR);
      C3D_TexSetFilterMipmap( &ptx->tex, iMip==2 ? GPU_LINEAR : GPU_NEAREST);
    }
    tpLocal.tp_iFilter = _tpGlobal[0].tp_iFilter;
  }

  // anisotropy: no hardware support; track only
  if( tpLocal.tp_iAnisotropy != _tpGlobal[0].tp_iAnisotropy) {
    tpLocal.tp_iAnisotropy = _tpGlobal[0].tp_iAnisotropy;
  }

  // wrapping (sourced from _tpGlobal[unit], as in the OGL backend)
  if( tpLocal.tp_eWrapU!=_tpGlobal[GFX_iActiveTexUnit].tp_eWrapU
   || tpLocal.tp_eWrapV!=_tpGlobal[GFX_iActiveTexUnit].tp_eWrapV) {
    if( ptx!=NULL && ptx->bAllocated) {
      C3D_TexSetWrap( &ptx->tex,
        _tpGlobal[GFX_iActiveTexUnit].tp_eWrapU==GFX_REPEAT ? GPU_REPEAT : GPU_CLAMP_TO_EDGE,
        _tpGlobal[GFX_iActiveTexUnit].tp_eWrapV==GFX_REPEAT ? GPU_REPEAT : GPU_CLAMP_TO_EDGE);
    }
    tpLocal.tp_eWrapU = _tpGlobal[GFX_iActiveTexUnit].tp_eWrapU;
    tpLocal.tp_eWrapV = _tpGlobal[GFX_iActiveTexUnit].tp_eWrapV;
  }

  if( ptx!=NULL && ptx->bAllocated) C3D_TexSetLodBias( &ptx->tex, CTR_fLODBias);

  /* SAM3DS B39: WRAPAB force REMOVED for the ship build. The A/B
   * ran in gate-wrapab: wrap was ACQUITTED (200/200 brush binds
   * already GPU_REPEAT; world stayed flat under forced REPEAT).
   * The force was never the fix and must not ship. The marker-
   * gated WRAPBIND census above stays (inert without wrapab.txt). */
  (void)bWrapAB;

  _tpCurrentCTR = &tpLocal;
}

// dispatcher seam for gfxSetTexture (Gfx_wrapper.cpp)
void CTR_SetTexture( ULONG ulTexObject, CTexParams &tpLocal)
{
  CTR_apBoundTex[GFX_iActiveTexUnit] = CTR_FindTex( ulTexObject);
  /* SAM3DS B39 SETTRACE (marker hudab.txt): in-game, log the
   * first two binds of every nonzero handle with the registry
   * outcome. The HUD tile/icon draws reach the submission seam
   * with NO texture bound (HUD2D census) and the shadow pass
   * binds per-polygon shadow objects -- this trace names, for
   * every handle either path binds, whether the registry holds
   * it and whether its object is allocated. */
  if( CTR_HudABMarkerPresent() && CTR_bWorldClipArmed && CTR_bProjOrtho) {
    extern INDEX CTR_iBindLogSeq;
    if( CTR_iBindLogSeq<20000) {
      CTR_iBindLogSeq++;
      CTRTexObj *ptxB = CTR_apBoundTex[GFX_iActiveTexUnit];
      CPrintF( TRANS("SAM3DS B39 BINDLOG #%d SET tex=%u -> found=%d alloc=%d unit=%d\n"),
        (int)CTR_iBindLogSeq, (unsigned)ulTexObject,
        (int)(ptxB!=NULL?1:0), (int)((ptxB!=NULL && ptxB->bAllocated)?1:0),
        (int)GFX_iActiveTexUnit);
    }
  }
  if( CTR_HudABMarkerPresent() && CTR_bWorldClipArmed && ulTexObject!=0) {
    static ULONG aulSeen[256];
    static UBYTE aubCount[256];
    static INDEX ctSeen = 0;
    INDEX iSlot = -1;
    for( INDEX i=0; i<ctSeen; i++) if( aulSeen[i]==ulTexObject) { iSlot = i; break; }
    if( iSlot<0 && ctSeen<256) {
      iSlot = ctSeen++;
      aulSeen[iSlot] = ulTexObject;
      aubCount[iSlot] = 0;
    }
    if( iSlot>=0 && aubCount[iSlot]<2) {
      aubCount[iSlot]++;
      CTRTexObj *ptxTr = CTR_apBoundTex[GFX_iActiveTexUnit];
      CPrintF( TRANS("SAM3DS B39 SETTRACE tex=%u found=%d dims=%dx%d lv=%d alloc=%d unit=%d\n"),
        (unsigned)ulTexObject, (int)(ptxTr!=NULL?1:0),
        (int)((ptxTr!=NULL)?ptxTr->pixW:0), (int)((ptxTr!=NULL)?ptxTr->pixH:0),
        (int)((ptxTr!=NULL)?ptxTr->iLevels:0), (int)((ptxTr!=NULL && ptxTr->bAllocated)?1:0),
        (int)GFX_iActiveTexUnit);
    }
  }
  // SAM3DS (patch 12): a bind of a name this registry never issued
  // (or of NONE) leaves the unit unbound and every later upload is
  // dropped -- log the first few so the break names itself. Patch 13:
  // the Build 6 instances of this line were the probe binds of
  // TEX_CONSTANT textures whose handles ctr_DeleteTexture failed to
  // reset (fixed in ctr_DeleteTexture above); the marker stays,
  // rebranded B8 with the cap raised 10 -> 40, in case any other
  // stale-handle path exists.
  static INDEX ctB7BindBad = 0;
  if( CTR_apBoundTex[GFX_iActiveTexUnit]==NULL && ctB7BindBad<40) {
    ctB7BindBad++;
    CPrintF( TRANS("SAM3DS B21 bind unresolved tex name=%u (unit %d)\n"),
             (unsigned)ulTexObject, (int)GFX_iActiveTexUnit);
  }
  MimicTexParams_CTR( tpLocal);
}

void CTR_SetLODBias( FLOAT fBias)
{
  CTR_fLODBias = fBias;
  CTRTexObj *ptx = CTR_apBoundTex[GFX_iActiveTexUnit];
  if( ptx!=NULL && ptx->bAllocated) C3D_TexSetLodBias( &ptx->tex, fBias);
}

INDEX GetTexturePixRatio_CTR( ULONG ulTextureObject)
{
  return (CTR_FindTex(ulTextureObject)!=NULL) ? 4 : 0;
}

INDEX GetFormatPixRatio_CTR( ULONG ulTextureFormat)
{
  switch( ulTextureFormat) {
    case CTR_TF_RGBA8: case CTR_TF_RGB8: case CTR_TF_RGB5:
    case CTR_TF_RGBA4: case CTR_TF_RGB5A1: case CTR_TF_LA8: case CTR_TF_L8:
      return 4;   // everything is stored RGBA8 in Build 3
    default:
      return 1;
  }
}

SLONG GetTextureSize_CTR( ULONG ulTexObject)
{
  CTRTexObj *ptx = CTR_FindTex( ulTexObject);
  if( ptx==NULL) return 0;
  return ptx->pixW * ptx->pixH * 4;   // level-0 bytes (dispatcher adds mips)
}

/* Build 19 class-44 fold-in: CPU-side-only shutdown for the
 * parked exit -- frees the staging ring (linear memory) and
 * clears the texture table / bound pointers WITHOUT calling
 * C3D_TexDelete on any texture (the GPU-side release is the
 * process exit's job when GSP is starved). */
void CTR_ShutdownBackendCPUSide(void)
{
  CTR_iFirstPossibleFree=0;
  for( INDEX i=0; i<CTR_MAXTEXTURES; i++) {
    CTR_aTex[i].ulName = 0;
    CTR_aTex[i].bAllocated = FALSE;
  }
  for( INDEX iUnit=0; iUnit<GFX_MAXTEXUNITS; iUnit++) CTR_apBoundTex[iUnit] = NULL;
  if( CTR_pubStage!=NULL) {
    CTR_StageFlushPending();
    linearFree( CTR_pubStage);
    CTR_pubStage = NULL;
    CTR_slStageSize = 0;
    CTR_slStageOff = 0;
  }
  _tpCurrentCTR = NULL;
}

void CTR_ShutdownBackend(void)
{
  CTR_iFirstPossibleFree=0;
  for( INDEX i=0; i<CTR_MAXTEXTURES; i++) {
    if( CTR_aTex[i].ulName!=0 && CTR_aTex[i].bAllocated) {
      C3D_TexDelete( &CTR_aTex[i].tex);
    }
    CTR_aTex[i].ulName = 0;
    CTR_aTex[i].bAllocated = FALSE;
  }
  for( INDEX iUnit=0; iUnit<GFX_MAXTEXUNITS; iUnit++) CTR_apBoundTex[iUnit] = NULL;
  if( CTR_pubStage!=NULL) {
    CTR_StageFlushPending();
    linearFree( CTR_pubStage);
    CTR_pubStage = NULL;
    CTR_slStageSize = 0;
    CTR_slStageOff = 0;
  }
  _tpCurrentCTR = NULL;
}

#endif // PLATFORM_3DS
