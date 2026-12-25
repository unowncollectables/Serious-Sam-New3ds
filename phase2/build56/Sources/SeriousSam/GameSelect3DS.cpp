/* GameSelect3DS.cpp -- SAM3DS Build 20 (patch 27): the combined
 * title's boot-time game selector.
 *
 * Presentation (Nate's binding spec, combined-design.md section 2):
 * a compilation-disc front-end. The top screen shows the highlighted
 * game's own title treatment large (the port's code-rendered lockup
 * art -- see GameSelectArt.h; the archives' own logo textures were
 * measured byte-identical across the two games, so they cannot
 * present each game as itself); the bottom screen shows the two
 * per-game entry treatments with a selection frame, a data-status
 * line and the control hint. D-pad or touch selects, A boots. After
 * selection the chosen game boots exactly as if alone: this function
 * only sets _sam3ds_iSecondEncounter and the sam_str* globals (in
 * SeriousSam.cpp) and picks the per-game SD root.
 *
 * Rendering is a self-contained citro3d cycle (gfxInitDefault ->
 * C3D_Init -> ... -> C3D_Fini -> gfxExit) run before SDL_Init and
 * before SE_InitEngine; everything is torn down before returning, so
 * the engine's own driver init starts from a clean slate. All clip
 * positions are emitted WITH the framebuffer tilt fold applied
 * (clipX = 1 - py/(H/2), clipY = 1 - px/(W/2) for y-down pixel
 * space), the same convention as the wrapper's CTR_UploadMatrices
 * and the Build 20 loading-bar fix.
 *
 * Set detection is by main-archive presence ONLY (R-SCAN-3): the
 * selector never opens, lists or parses game data beyond two fopen
 * existence probes.
 */

#include "GameSelect3DS.h"

#ifndef PLATFORM_3DS

int Sam3DS_RunGameSelect(void) { return 0; }

#else

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>  // SAM3DS B36 (patch 43, S1): fsync/fileno for the atomic lastgame write
#include <sys/stat.h>
#include <3ds.h>
#include <citro3d.h>
#include <Engine/Graphics/sam_vshader_data.h>
#include "GameSelectArt.h"

extern int _sam3ds_iSecondEncounter;   // FakeDynamicLoader.cpp

/* ------------------------------------------------------------------ */
/* boot log (same open-append-flush-close discipline as the markers)  */
/* ------------------------------------------------------------------ */
static void SelLog(const char *strLine)
{
  FILE *f = fopen("sdmc:/sam3ds/boot.log", "a");
  if (f == NULL) return;
  fputs(strLine, f);
  fflush(f);
  fclose(f);
}

static bool SelFileExists(const char *strPath)
{
  FILE *f = fopen(strPath, "rb");
  if (f == NULL) return false;
  fclose(f);
  return true;
}

/* ------------------------------------------------------------------ */
/* lastgame.ini: one line, "game=tfe" or "game=tse"                   */
/* ------------------------------------------------------------------ */
static int SelReadLastGame(void)   // 0 = tfe, 1 = tse, -1 = none/invalid
{
  FILE *f = fopen("sdmc:/sam3ds/lastgame.ini", "r");
  if (f == NULL) {
    // SAM3DS B36 (patch 43, S1): previous-generation fallback.
    f = fopen("sdmc:/sam3ds/lastgame.ini.bak", "r");
  }
  if (f == NULL) return -1;
  char strBuf[64] = { 0 };
  const char *psz = fgets(strBuf, sizeof(strBuf), f);
  fclose(f);
  if (psz == NULL) return -1;
  if (strstr(strBuf, "tse") != NULL) return 1;
  if (strstr(strBuf, "tfe") != NULL) return 0;
  return -1;
}

static void SelWriteLastGame(int iGame)
{
  // SAM3DS B36 (patch 43, S1): temp-write-then-rename, the
  // same discipline CTFileStream::Create_t now applies to
  // every engine write. The previous generation is kept as
  // lastgame.ini.bak and the reader falls back to it.
  FILE *f = fopen("sdmc:/sam3ds/lastgame.ini.tmp", "w");
  if (f == NULL) return;
  fputs(iGame ? "game=tse\n" : "game=tfe\n", f);
  fflush(f);
  fsync(fileno(f));
  fclose(f);
  remove("sdmc:/sam3ds/lastgame.ini.bak");
  rename("sdmc:/sam3ds/lastgame.ini", "sdmc:/sam3ds/lastgame.ini.bak");
  if (rename("sdmc:/sam3ds/lastgame.ini.tmp",
             "sdmc:/sam3ds/lastgame.ini") != 0) {
    rename("sdmc:/sam3ds/lastgame.ini.bak", "sdmc:/sam3ds/lastgame.ini");
    remove("sdmc:/sam3ds/lastgame.ini.tmp");
  }
}

/* ------------------------------------------------------------------ */
/* rendering                                                          */
/* ------------------------------------------------------------------ */
struct SelVtx {
  float x, y, z;
  float s, t, r, q;
  float cr, cg, cb, ca;
};
#define SEL_MAXVTX 4096
static SelVtx *s_pVtx = NULL;
static int     s_ctVtx = 0;

// y-down pixel rect -> tilted clip positions (see header note).
static void SelEmitQuad(float fScrW, float fScrH,
                        float fX0, float fY0, float fX1, float fY1,
                        float fU0, float fV0, float fU1, float fV1,
                        float fR, float fG, float fB, float fA)
{
  if (s_ctVtx + 6 > SEL_MAXVTX) return;
  const float fCX0 = 1.0f - fY0/(fScrH*0.5f), fCX1 = 1.0f - fY1/(fScrH*0.5f);
  const float fCY0 = 1.0f - fX0/(fScrW*0.5f), fCY1 = 1.0f - fX1/(fScrW*0.5f);
  static const int aidx[6] = { 0, 1, 2, 2, 3, 0 };
  SelVtx av[4];
  av[0] = (SelVtx){ fCX0, fCY0, -0.5f,  fU0, fV0, 0, 1,  fR, fG, fB, fA };
  av[1] = (SelVtx){ fCX0, fCY1, -0.5f,  fU1, fV0, 0, 1,  fR, fG, fB, fA };
  av[2] = (SelVtx){ fCX1, fCY1, -0.5f,  fU1, fV1, 0, 1,  fR, fG, fB, fA };
  av[3] = (SelVtx){ fCX1, fCY0, -0.5f,  fU0, fV1, 0, 1,  fR, fG, fB, fA };
  for (int i=0; i<6; i++) s_pVtx[s_ctVtx++] = av[aidx[i]];
}

/* ---- 3x5 mini-font (same table as the loading bar's, Gfx_CTR.cpp) - */
static const char *SelFont[45] = {
  ".#." "#.#" "###" "#.#" "#.#",   "##." "#.#" "##." "#.#" "##.",
  ".##" "#.." "#.." "#.." ".##",   "##." "#.#" "#.#" "#.#" "##.",
  "###" "#.." "##." "#.." "###",   "###" "#.." "##." "#.." "#..",
  ".##" "#.." "#.#" "#.#" ".##",   "#.#" "#.#" "###" "#.#" "#.#",
  "###" ".#." ".#." ".#." "###",   "..#" "..#" "..#" "#.#" ".#.",
  "#.#" "#.#" "##." "#.#" "#.#",   "#.." "#.." "#.." "#.." "###",
  "#.#" "###" "#.#" "#.#" "#.#",   "#.#" "###" "###" "#.#" "#.#",
  ".#." "#.#" "#.#" "#.#" ".#.",   "##." "#.#" "##." "#.." "#..",
  ".#." "#.#" "#.#" "#.#" ".##",   "##." "#.#" "##." "#.#" "#.#",
  ".##" "#.." ".#." "..#" "##.",   "###" ".#." ".#." ".#." ".#.",
  "#.#" "#.#" "#.#" "#.#" "###",   "#.#" "#.#" "#.#" "#.#" ".#.",
  "#.#" "#.#" "#.#" "###" "#.#",   "#.#" "#.#" ".#." "#.#" "#.#",
  "#.#" "#.#" ".#." ".#." ".#.",   "###" "..#" ".#." "#.." "###",
  "###" "#.#" "#.#" "#.#" "###",   ".#." "##." ".#." ".#." "###",
  "##." "..#" ".#." "#.." "###",   "##." "..#" ".#." "..#" "##.",
  "#.#" "#.#" "###" "..#" "..#",   "###" "#.." "##." "..#" "##.",
  ".##" "#.." "##." "#.#" ".#.",   "###" "..#" ".#." ".#." ".#.",
  ".#." "#.#" ".#." "#.#" ".#.",   ".#." "#.#" ".##" "..#" "##.",
  "..#" "..#" ".#." "#.." "#..",   "..." "..." "..." "..." ".#.",
  "..." "..." "###" "..." "...",   "..." ".#." "..." ".#." "...",
  "#.#" "..#" ".#." "#.." "#.#",   "..#" ".#." ".#." ".#." "..#",
  "#.." ".#." ".#." ".#." "#..",   "..." ".#." "###" ".#." "...",
  ".#." ".#." "..." "..." "...",
};
static int SelGlyphIndex(char ch)
{
  if (ch>='a' && ch<='z') ch = (char)(ch - 'a' + 'A');
  if (ch>='A' && ch<='Z') return ch - 'A';
  if (ch>='0' && ch<='9') return 26 + (ch - '0');
  switch (ch) {
    case '/': return 36;  case '.': return 37;  case '-': return 38;
    case ':': return 39;  case '%': return 40;  case '(': return 41;
    case ')': return 42;  case '+': return 43;  case '\'': return 44;
    default:  return -1;
  }
}
#define SEL_FONT_TEX_W 128
#define SEL_FONT_TEX_H 32
static C3D_Tex s_texFont;
static bool    s_bFontReady = false;

static unsigned SelMortonIndex(unsigned x, unsigned y)
{
  return ((x & 1) << 0) | ((y & 1) << 1) | ((x & 2) << 1)
       | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

// Morton-swizzle a top-first RGBA image into a padded POT staging
// buffer, with the tree's full row reversal (CTR_BuildFontTexture).
static bool SelUploadTexture(C3D_Tex *pTex, const unsigned char *pubImg,
                             int iImgW, int iImgH, int iTexW, int iTexH)
{
  const size_t slTex = (size_t)iTexW * iTexH * 4;
  unsigned char *pubLin   = (unsigned char*)malloc(slTex);
  unsigned char *pubStage = (unsigned char*)malloc(slTex);
  if (pubLin==NULL || pubStage==NULL) { free(pubLin); free(pubStage); return false; }
  memset(pubLin, 0, slTex);
  for (int y=0; y<iImgH; y++) {
    memcpy(pubLin + (size_t)y*iTexW*4, pubImg + (size_t)y*iImgW*4, (size_t)iImgW*4);
  }
  memset(pubStage, 0, slTex);
  const int ctTilesX = iTexW/8, ctTilesY = iTexH/8;
  for (int ty=0; ty<ctTilesY; ty++) {
    for (int tx=0; tx<ctTilesX; tx++) {
      unsigned char *pubTile = pubStage + ((size_t)ty*ctTilesX + tx) * 256;
      const int sty = ctTilesY-1 - ty;
      for (int y=0; y<8; y++) {
        for (int x=0; x<8; x++) {
          // PICA GPU_RGBA8 texels are stored A,B,G,R (the game's own
          // upload conversion in Gfx_wrapper_CTR.cpp does exactly
          // this swizzle; feeding R,G,B,A renders with G/B swapped
          // -- orange wordmarks came out magenta in the first gate).
          const unsigned char *pubSrcPx =
            pubLin + ((size_t)(sty*8 + (7-y))*iTexW + (tx*8+x))*4;
          unsigned char *pubDstPx = pubTile + SelMortonIndex(x, y)*4;
          pubDstPx[0] = pubSrcPx[3];   // A
          pubDstPx[1] = pubSrcPx[2];   // B
          pubDstPx[2] = pubSrcPx[1];   // G
          pubDstPx[3] = pubSrcPx[0];   // R
        }
      }
    }
  }
  if (!C3D_TexInit(pTex, iTexW, iTexH, GPU_RGBA8)) {
    free(pubLin); free(pubStage); return false;
  }
  C3D_TexSetFilter(pTex, GPU_LINEAR, GPU_LINEAR);
  C3D_TexSetWrap(pTex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
  C3D_TexLoadImage(pTex, pubStage, GPU_TEXFACE_2D, 0);
  C3D_TexFlush(pTex);
  free(pubLin); free(pubStage);
  return true;
}

static void SelBuildFontTexture(void)
{
  const size_t slTex = (size_t)SEL_FONT_TEX_W * SEL_FONT_TEX_H * 4;
  unsigned char *pubLin = (unsigned char*)malloc(slTex);
  if (pubLin == NULL) return;
  memset(pubLin, 0, slTex);
  for (int iGlyph=0; iGlyph<45; iGlyph++) {
    const int iCellX = (iGlyph % 16) * 8, iCellY = (iGlyph / 16) * 8;
    const char *psz = SelFont[iGlyph];
    for (int y=0; y<5; y++) {
      for (int x=0; x<3; x++) {
        if (psz[y*3+x]=='#') {
          memset(pubLin + ((size_t)(iCellY+1+y)*SEL_FONT_TEX_W + (iCellX+1+x))*4, 0xFF, 4);
        }
      }
    }
  }
  // upload the linear atlas through the swizzle uploader (its
  // linear->stage pass performs exactly the one reversal needed).
  s_bFontReady = SelUploadTexture(&s_texFont, pubLin, SEL_FONT_TEX_W, SEL_FONT_TEX_H,
                                  SEL_FONT_TEX_W, SEL_FONT_TEX_H);
  if (s_bFontReady) C3D_TexSetFilter(&s_texFont, GPU_NEAREST, GPU_NEAREST);
  free(pubLin);
}

// text into the glyph range; returns pixel width drawn.
static float SelEmitText(float fScrW, float fScrH, const char *strText,
                         float fX, float fY, float fScale,
                         float fR, float fG, float fB)
{
  const float fAdv = 4.0f * fScale;
  float fPen = fX;
  for (const char *pch=strText; *pch!='\0'; pch++, fPen+=fAdv) {
    const int iGlyph = SelGlyphIndex(*pch);
    if (iGlyph<0) continue;
    const float fU0 = ((iGlyph%16)*8 + 1) / (float)SEL_FONT_TEX_W;
    const float fV0 = ((iGlyph/16)*8 + 1) / (float)SEL_FONT_TEX_H;
    const float fU1 = ((iGlyph%16)*8 + 4) / (float)SEL_FONT_TEX_W;
    const float fV1 = ((iGlyph/16)*8 + 6) / (float)SEL_FONT_TEX_H;
    SelEmitQuad(fScrW, fScrH, fPen, fY, fPen + 3.0f*fScale, fY + 5.0f*fScale,
                fU0, fV0, fU1, fV1, fR, fG, fB, 1.0f);
  }
  return fPen - fX;
}

/* ------------------------------------------------------------------ */
/* the selector UI                                                    */
/* ------------------------------------------------------------------ */
#define SEL_TRANSFER_FLAGS \
  (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
   GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8) | \
   GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

static C3D_RenderTarget *s_pTop = NULL, *s_pBottom = NULL;
static DVLB_s           *s_pDvlb = NULL;
static shaderProgram_s   s_Prog;
static int               s_iLocMVP = -1, s_iLocTexMtx = -1;
static C3D_Tex s_texLockup[2], s_texEntry[2];
static bool    s_bArtReady[2] = { false, false };

// padded texture geometry for the art (image rect inside a POT tex)
#define SEL_LOCKUP_TEX_W 512
#define SEL_LOCKUP_TEX_H 128
#define SEL_ENTRY_TEX_W  512
#define SEL_ENTRY_TEX_H  64

static void SelDrawTexturedRange(int iFirst, int iCount, C3D_Tex *pTex, bool bBlend)
{
  if (iCount<=0) return;
  if (bBlend) {
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD,
                   GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
  } else {
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
  }
  C3D_TexBind(0, pTex);
  C3D_TexEnv env;
  C3D_TexEnvInit(&env);
  C3D_TexEnvSrc(&env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(&env, C3D_Both, GPU_MODULATE);
  C3D_SetTexEnv(0, &env);
  C3D_DrawArrays(GPU_TRIANGLES, iFirst, iCount);
}

static void SelDrawSolidRange(int iFirst, int iCount)
{
  if (iCount<=0) return;
  C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
  C3D_TexEnv env;
  C3D_TexEnvInit(&env);
  C3D_TexEnvSrc(&env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(&env, C3D_Both, GPU_REPLACE);
  C3D_SetTexEnv(0, &env);
  C3D_DrawArrays(GPU_TRIANGLES, iFirst, iCount);
}

static void SelFrameSetup(C3D_RenderTarget *pTarget)
{
  C3D_FrameDrawOn(pTarget);
  C3D_CullFace(GPU_CULL_NONE);
  C3D_DepthTest(false, GPU_ALWAYS,
                (GPU_WRITEMASK)(GPU_WRITE_RED|GPU_WRITE_GREEN|GPU_WRITE_BLUE|GPU_WRITE_ALPHA));
  C3D_AlphaTest(false, GPU_ALWAYS, 0);
  C3D_Mtx mtxIdent;
  for (int i=0; i<4; i++) {
    mtxIdent.r[i].x = (i==0) ? 1.0f : 0.0f;
    mtxIdent.r[i].y = (i==1) ? 1.0f : 0.0f;
    mtxIdent.r[i].z = (i==2) ? 1.0f : 0.0f;
    mtxIdent.r[i].w = (i==3) ? 1.0f : 0.0f;
  }
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, s_iLocMVP, &mtxIdent);
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, s_iLocTexMtx, &mtxIdent);
  C3D_BufInfo *pBuf = C3D_GetBufInfo();
  BufInfo_Init(pBuf);
  BufInfo_Add(pBuf, s_pVtx, sizeof(SelVtx), 3, 0x210);
}

// accent colours per game (icon-selector-note.md)
static const float s_afAccent[2][3] = {
  { 0.85f, 0.65f, 0.25f },   // TFE ochre
  { 0.25f, 0.75f, 0.70f },   // TSE teal
};

static void SelRender(int iHighlight, bool bErrorState)
{
  /* ---- top screen ---- */
  s_ctVtx = 0;
  if (!bErrorState && s_bArtReady[iHighlight]) {
    const int iLockW = (iHighlight==0) ? sam_tfe_lockup_w : sam_tse_lockup_w;
    const int iLockH = (iHighlight==0) ? sam_tfe_lockup_h : sam_tse_lockup_h;
    SelEmitQuad(400, 240, 0, 52, 400, 172,
                0.0f, 0.0f, (float)iLockW/SEL_LOCKUP_TEX_W,
                (float)iLockH/SEL_LOCKUP_TEX_H,
                1, 1, 1, 1);
  } else if (s_bArtReady[0]) {
    SelEmitQuad(400, 240, 0, 52, 400, 172,
                0.0f, 0.0f, (float)sam_tfe_lockup_w/SEL_LOCKUP_TEX_W,
                (float)sam_tfe_lockup_h/SEL_LOCKUP_TEX_H,
                0.5f, 0.5f, 0.5f, 1);
  }
  const int ctTopTex = s_ctVtx;

  /* ---- bottom screen (emission) ---- */
  // All vertices for BOTH screens are emitted before any draw: the
  // GPU reads the shared vertex buffer when the frame executes, so
  // resetting the write cursor between screens would let the bottom
  // screen's vertices overwrite the top screen's range before the
  // top draw runs (first gate: top screen cleared but its lockup
  // never appeared).
  int ctSolid = 0, ctEntry[2] = { 0, 0 }, ctText = 0;
  int iFirstEntry[2] = { 0, 0 }, iFirstText = 0;
  const int iFirstSolid = s_ctVtx;
  if (!bErrorState) {
    // selection frames (solid range)
    for (int g=0; g<2; g++) {
      if (g != iHighlight) continue;
      const float fY = (g==0) ? 30.0f : 122.0f;
      const float *pac = s_afAccent[g];
      SelEmitQuad(320, 240, 14, fY,   306, fY+4,   0,0,0,0, pac[0], pac[1], pac[2], 1);
      SelEmitQuad(320, 240, 14, fY+72, 306, fY+76, 0,0,0,0, pac[0], pac[1], pac[2], 1);
      SelEmitQuad(320, 240, 14, fY,   18, fY+76,   0,0,0,0, pac[0], pac[1], pac[2], 1);
      SelEmitQuad(320, 240, 302, fY,  306, fY+76,  0,0,0,0, pac[0], pac[1], pac[2], 1);
    }
    ctSolid = s_ctVtx - iFirstSolid;
    // entries (textured ranges)
    for (int g=0; g<2; g++) {
      iFirstEntry[g] = s_ctVtx;
      if (s_bArtReady[g]) {
        const float fY = (g==0) ? 34.0f : 126.0f;
        const float fDim = (g==iHighlight) ? 1.0f : 0.5f;
        SelEmitQuad(320, 240, 20, fY, 300, fY+64,
                    0.0f, 0.0f, (float)sam_tfe_entry_w/SEL_ENTRY_TEX_W,
                    (float)sam_tfe_entry_h/SEL_ENTRY_TEX_H,
                    fDim, fDim, fDim, 1);
      }
      ctEntry[g] = s_ctVtx - iFirstEntry[g];
    }
    // status + hint (glyph range)
    iFirstText = s_ctVtx;
    if (s_bFontReady) {
      SelEmitText(320, 240, "BOTH GAMES FOUND", 20, 208, 2.0f, 0.75f, 0.78f, 0.85f);
      SelEmitText(320, 240, "A PLAY", 264, 208, 2.0f, 0.75f, 0.78f, 0.85f);
    }
    ctText = s_ctVtx - iFirstText;
  } else {
    iFirstText = s_ctVtx;
    if (s_bFontReady) {
      SelEmitText(320, 240, "NO GAME DATA FOUND", 20, 40, 2.0f, 1.0f, 0.45f, 0.40f);
      SelEmitText(320, 240, "COPY YOUR GAME FILES TO", 20, 84, 2.0f, 0.85f, 0.87f, 0.90f);
      SelEmitText(320, 240, "SDMC:/SAM3DS/DATA OR", 20, 108, 2.0f, 0.85f, 0.87f, 0.90f);
      SelEmitText(320, 240, "SDMC:/SAM3DS-TSE/DATA", 20, 132, 2.0f, 0.85f, 0.87f, 0.90f);
      SelEmitText(320, 240, "PRESS A TO EXIT", 20, 188, 2.0f, 0.75f, 0.78f, 0.85f);
    }
    ctText = s_ctVtx - iFirstText;
  }
  GSPGPU_FlushDataCache(s_pVtx, (size_t)s_ctVtx * sizeof(SelVtx));

  /* ---- draw: top screen ---- */
  C3D_FrameDrawOn(s_pTop);
  C3D_RenderTargetClear(s_pTop, C3D_CLEAR_ALL, 0x0A0A12FFUL, 0);
  SelFrameSetup(s_pTop);
  if (ctTopTex>0) SelDrawTexturedRange(0, ctTopTex, &s_texLockup[bErrorState?0:iHighlight], true);

  /* ---- draw: bottom screen ---- */
  C3D_FrameDrawOn(s_pBottom);
  C3D_RenderTargetClear(s_pBottom, C3D_CLEAR_ALL, 0x0A0A12FFUL, 0);
  SelFrameSetup(s_pBottom);
  if (ctSolid>0) SelDrawSolidRange(iFirstSolid, ctSolid);
  for (int g=0; g<2; g++) {
    if (ctEntry[g]>0) SelDrawTexturedRange(iFirstEntry[g], ctEntry[g], &s_texEntry[g], true);
  }
  if (ctText>0) SelDrawTexturedRange(iFirstText, ctText, &s_texFont, true);
}

// SAM3DS B21 (patch 28): the transition card -- the last selector
// frame, presented the moment a game is picked. Both screens keep
// showing it through the teardown below and the engine init that
// follows (a presented framebuffer persists until something else
// presents), and the engine's own transition stages then continue
// the same panel -- so the pick -> game stretch has no dead gap.
// Bottom layout mirrors the engine load bar's panel (header slot
// left empty here; stage line, bar geometry, percentage line) so
// the two read as one presentation.
static void SelRenderStarting(int iGame)
{
  s_ctVtx = 0;
  // top: the chosen game's lockup, full brightness
  if (s_bArtReady[iGame]) {
    const int iLockW = (iGame==0) ? sam_tfe_lockup_w : sam_tse_lockup_w;
    const int iLockH = (iGame==0) ? sam_tfe_lockup_h : sam_tse_lockup_h;
    SelEmitQuad(400, 240, 0, 52, 400, 172,
                0.0f, 0.0f, (float)iLockW/SEL_LOCKUP_TEX_W,
                (float)iLockH/SEL_LOCKUP_TEX_H,
                1, 1, 1, 1);
  }
  const int ctTopTex = s_ctVtx;

  // bottom: solids (bar border + track; stage 0 of 3 = no fill)
  const int iFirstSolid = s_ctVtx;
  SelEmitQuad(320, 240, 16, 124, 304, 142, 0,0,0,0, 0.35f, 0.45f, 0.65f, 1);
  SelEmitQuad(320, 240, 18, 126, 302, 140, 0,0,0,0, 0.07f, 0.09f, 0.14f, 1);
  const int ctSolid = s_ctVtx - iFirstSolid;
  // bottom: the chosen game's entry treatment
  const int iFirstEntry = s_ctVtx;
  if (s_bArtReady[iGame]) {
    SelEmitQuad(320, 240, 20, 20, 300, 84,
                0.0f, 0.0f, (float)sam_tfe_entry_w/SEL_ENTRY_TEX_W,
                (float)sam_tfe_entry_h/SEL_ENTRY_TEX_H,
                1, 1, 1, 1);
  }
  const int ctEntry = s_ctVtx - iFirstEntry;
  // bottom: glyphs -- stage line in the game's accent, 0% line
  const int iFirstText = s_ctVtx;
  if (s_bFontReady) {
    const float *pac = s_afAccent[iGame];
    SelEmitText(320, 240, "STARTING", 16, 96, 2.0f, pac[0], pac[1], pac[2]);
    SelEmitText(320, 240, "0%", 286, 152, 2.0f, 0.75f, 0.78f, 0.85f);
  }
  const int ctText = s_ctVtx - iFirstText;
  GSPGPU_FlushDataCache(s_pVtx, (size_t)s_ctVtx * sizeof(SelVtx));

  C3D_FrameDrawOn(s_pTop);
  C3D_RenderTargetClear(s_pTop, C3D_CLEAR_ALL, 0x0A0A12FFUL, 0);
  SelFrameSetup(s_pTop);
  if (ctTopTex>0) SelDrawTexturedRange(0, ctTopTex, &s_texLockup[iGame], true);

  C3D_FrameDrawOn(s_pBottom);
  C3D_RenderTargetClear(s_pBottom, C3D_CLEAR_ALL, 0x0A0A12FFUL, 0);
  SelFrameSetup(s_pBottom);
  if (ctSolid>0) SelDrawSolidRange(iFirstSolid, ctSolid);
  if (ctEntry>0) SelDrawTexturedRange(iFirstEntry, ctEntry, &s_texEntry[iGame], true);
  if (ctText>0)  SelDrawTexturedRange(iFirstText, ctText, &s_texFont, true);
}

static bool SelInitGfx(void)
{
  // NOT gfxInitDefault(): that inits the GSP framebuffers as BGR8
  // (24-bit), and the RGBA8 display transfer into them shears into
  // stripes (Azahar gate, Dec 4 2026). SDL's n3ds backend inits
  // RGBA8/RGBA8 -- match it exactly.
  gfxInit(GSP_RGBA8_OES, GSP_RGBA8_OES, false);
  if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
    gfxExit();
    return false;
  }
  s_pTop = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
  if (s_pTop != NULL) {
    C3D_RenderTargetSetOutput(s_pTop, GFX_TOP, GFX_LEFT, SEL_TRANSFER_FLAGS);
  }
  s_pBottom = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
  if (s_pBottom != NULL) {
    C3D_RenderTargetSetOutput(s_pBottom, GFX_BOTTOM, GFX_LEFT, SEL_TRANSFER_FLAGS);
  }
  if (s_pTop==NULL || s_pBottom==NULL) return false;

  s_pDvlb = DVLB_ParseFile((u32*)sam_vshader_shbin, sam_vshader_shbin_size);
  if (s_pDvlb == NULL) return false;
  shaderProgramInit(&s_Prog);
  shaderProgramSetVsh(&s_Prog, &s_pDvlb->DVLE[0]);
  C3D_BindProgram(&s_Prog);
  s_iLocMVP    = shaderInstanceGetUniformLocation(s_Prog.vertexShader, "mvp");
  s_iLocTexMtx = shaderInstanceGetUniformLocation(s_Prog.vertexShader, "texmtx");
  if (s_iLocMVP<0 || s_iLocTexMtx<0) return false;

  C3D_AttrInfo *pAttrInfo = C3D_GetAttrInfo();
  AttrInfo_Init(pAttrInfo);
  AttrInfo_AddLoader(pAttrInfo, 0, GPU_FLOAT, 3);
  AttrInfo_AddLoader(pAttrInfo, 1, GPU_FLOAT, 4);
  AttrInfo_AddLoader(pAttrInfo, 2, GPU_FLOAT, 4);
  for (int iStage=1; iStage<6; iStage++) {
    C3D_TexEnv env;
    C3D_TexEnvInit(&env);
    C3D_TexEnvSrc(&env, C3D_Both, GPU_PREVIOUS, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(&env, C3D_Both, GPU_REPLACE);
    C3D_SetTexEnv(iStage, &env);
  }

  s_pVtx = (SelVtx*)linearAlloc(sizeof(SelVtx) * SEL_MAXVTX);
  if (s_pVtx == NULL) return false;

  SelBuildFontTexture();
  s_bArtReady[0] = SelUploadTexture(&s_texLockup[0], sam_tfe_lockup,
                                    sam_tfe_lockup_w, sam_tfe_lockup_h,
                                    SEL_LOCKUP_TEX_W, SEL_LOCKUP_TEX_H);
  s_bArtReady[1] = SelUploadTexture(&s_texLockup[1], sam_tse_lockup,
                                    sam_tse_lockup_w, sam_tse_lockup_h,
                                    SEL_LOCKUP_TEX_W, SEL_LOCKUP_TEX_H);
  if (s_bArtReady[0]) {
    s_bArtReady[0] = SelUploadTexture(&s_texEntry[0], sam_tfe_entry,
                                      sam_tfe_entry_w, sam_tfe_entry_h,
                                      SEL_ENTRY_TEX_W, SEL_ENTRY_TEX_H);
  }
  if (s_bArtReady[1]) {
    s_bArtReady[1] = SelUploadTexture(&s_texEntry[1], sam_tse_entry,
                                      sam_tse_entry_w, sam_tse_entry_h,
                                      SEL_ENTRY_TEX_W, SEL_ENTRY_TEX_H);
  }
  return true;
}

static void SelFiniGfx(void)
{
  for (int g=0; g<2; g++) {
    if (s_bArtReady[g]) {
      C3D_TexDelete(&s_texLockup[g]);
      C3D_TexDelete(&s_texEntry[g]);
    }
  }
  if (s_bFontReady) C3D_TexDelete(&s_texFont);
  if (s_pVtx != NULL) { linearFree(s_pVtx); s_pVtx = NULL; }
  if (s_pDvlb != NULL) { DVLB_Free(s_pDvlb); s_pDvlb = NULL; }
  if (s_pTop != NULL)    { C3D_RenderTargetDelete(s_pTop);    s_pTop = NULL; }
  if (s_pBottom != NULL) { C3D_RenderTargetDelete(s_pBottom); s_pBottom = NULL; }
  C3D_Fini();
  gfxExit();
}

// runs the UI; returns the chosen game (0/1), or -1 when the user
// asked to leave (error state) / the OS parked us (HOME).
static int SelRunUI(int iInitialHighlight, bool bErrorState)
{
  if (!SelInitGfx()) {
    SelLog("SAM3DS B21 SELECT: gfx init failed -- auto-picking highlight\n");
    return bErrorState ? -1 : iInitialHighlight;
  }
  int iHighlight = iInitialHighlight;
  int iChoice = -2;   // -2 = still choosing
  while (aptMainLoop()) {
    hidScanInput();
    const u32 kDown = hidKeysDown();
    if (bErrorState) {
      if (kDown & (KEY_A|KEY_B|KEY_START)) { iChoice = -1; break; }
    } else {
      if ((kDown & (KEY_DUP|KEY_DDOWN|KEY_DLEFT|KEY_DRIGHT)) != 0) {
        iHighlight = 1 - iHighlight;
      }
      touchPosition touch;
      hidTouchRead(&touch);
      if ((kDown & KEY_TOUCH) != 0) {
        // entries: (20,34)-(300,98) and (20,126)-(300,190)
        if (touch.px>=20 && touch.px<=300 && touch.py>=34 && touch.py<=98) {
          if (iHighlight==0) { iChoice = 0; break; } iHighlight = 0;
        } else if (touch.px>=20 && touch.px<=300 && touch.py>=126 && touch.py<=190) {
          if (iHighlight==1) { iChoice = 1; break; } iHighlight = 1;
        }
      }
      if (kDown & KEY_A) { iChoice = iHighlight; break; }
    }
    if (!C3D_FrameBegin(C3D_FRAME_SYNCDRAW)) break;
    SelRender(iHighlight, bErrorState);
    C3D_FrameEnd(0);
  }
  if (iChoice == -2) iChoice = -1;   // aptMainLoop ended (HOME)
  // SAM3DS B21 (patch 28): leave the transition card up (see
  // SelRenderStarting) -- it is the last frame this cycle presents.
  if (iChoice >= 0 && !bErrorState) {
    if (C3D_FrameBegin(C3D_FRAME_SYNCDRAW)) {
      SelRenderStarting(iChoice);
      C3D_FrameEnd(0);
    }
  }
  SelFiniGfx();
  return iChoice;
}

/* ------------------------------------------------------------------ */
/* entry point                                                        */
/* ------------------------------------------------------------------ */
int Sam3DS_RunGameSelect(void)
{
  // the unified boot log lives under the collection home; make sure
  // it exists even on a TSE-only install (design section 4.2).
  mkdir("sdmc:/sam3ds", 0777);

  const bool bTFE = SelFileExists("sdmc:/sam3ds/data/1_00c.gro");
  const bool bTSE = SelFileExists("sdmc:/sam3ds-tse/data/SE1_00.gro");
  const int iLast = SelReadLastGame();
  {
    char strLine[128];
    snprintf(strLine, sizeof(strLine),
             "SAM3DS B21 SELECT detect tfe=%d tse=%d last=%s\n",
             bTFE?1:0, bTSE?1:0, (iLast==1)?"tse":((iLast==0)?"tfe":"none"));
    SelLog(strLine);
  }

  int iChoice;
  bool bUsedUI = false;
  if (bTFE && bTSE) {
    bUsedUI = true;
    iChoice = SelRunUI((iLast==1) ? 1 : 0, false);
  } else if (bTFE) {
    iChoice = 0;
  } else if (bTSE) {
    iChoice = 1;
  } else {
    bUsedUI = true;
    iChoice = SelRunUI(0, true);   // error state; any confirm = -1
  }

  if (iChoice < 0) {
    SelLog("SAM3DS B21 SELECT: no game chosen -- exiting\n");
    exit(0);
  }

  _sam3ds_iSecondEncounter = (iChoice==1) ? 1 : 0;
  if (bUsedUI) SelWriteLastGame(iChoice);
  {
    char strLine[128];
    snprintf(strLine, sizeof(strLine),
             "SAM3DS B21 SELECT choice=%s ui=%d root=%s\n",
             (iChoice==1)?"tse":"tfe", bUsedUI?1:0,
             (iChoice==1)?"sdmc:/sam3ds-tse/":"sdmc:/sam3ds/");
    SelLog(strLine);
  }
  return iChoice;
}

#endif // PLATFORM_3DS
