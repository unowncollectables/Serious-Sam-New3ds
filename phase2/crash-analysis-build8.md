# Sam Build 8 inquest — the promotion rule executed (Build 9)

Hardware verdict: phase2/hardware-verdict-build8.md. Build 8's log met
the promotion-rule condition exactly (CLIPLOG z/w = -1000, textures
bound, sensible clip spread) and the screen stayed green except one
small dark, selection-responsive artifact at the physical top-left.
Two parallel lanes ran for Build 9.

## Lane A — uniform-path audit (six targets, NONE broken)

The prime suspect from the Build 8 pass — a scramble between the
CPU's matrix copy and the shader's registers — is EXONERATED, with
binary evidence on every link:

1. **BufInfo permutation 0x210 — exonerated.** libcitro3d.a's
   BufInfo_Add stores the caller's permutation verbatim into the
   PICA attribute-buffer config word. Jak's hardware-proven renderer
   makes the identical call (0x210, same attribute ordering); JK's
   proven layer uses the same identity pattern (0x3210, 4 attrs).
2. **C3D_FragOpMode never called — exonerated.** GPU_FRAGOPMODE_GL
   is 0, and C3D_Init itself calls C3D_FragOpMode(GL) on its
   proceeding path (base.o disassembly). JK's explicit call writes
   the identical value. No behavioural delta exists.
3. **C3D_BindProgram side effects — exonerated.** BindProgram calls
   C3Di_LoadShaderUniforms; its ClearShaderUniforms tail-call touches
   only the absent geometry shader's metadata slot, never the vertex
   FVUnif store. Sam binds exactly once at init, before any FVUnif
   write; JK's situation is identical.
4. **TEV programming — exonerated.** Stages 1–5 REPLACE(GPU_PREVIOUS)
   passthrough is byte-for-byte JK's proven programming; stage 0
   MODULATE(TEXTURE0, PRIMARY_COLOR) matches Jak's and JK's proven
   stage 0. Constant-colour alpha extraction verified correct
   (COLOR alpha is the low byte; the GFXColor ctor ByteSwap path is
   the right one). A global alpha-0 is additionally structurally
   incapable of the symptom: with blending off, fragment alpha
   cannot hide a fragment, and the one visible element shares the
   path. (Per-draw alpha values remain an unlogged data gap, not a
   suspect.)
5. **Texmtx/MVP register overlap — exonerated from the DVLB
   itself.** Uniform table decoded from the embedded shbin: "mvp"
   startReg 16–19, "texmtx" 20–23 in raw DVLE numbering; libctru's
   DVLE_GetUniformRegister subtracts 16, so CTR_iLocMVP = 0 and
   CTR_iLocTexMtx = 4 — exactly the ranges C3D_FVUnifMtx4x4 writes.
   No overlap, no stomp.
6. **The smudge — identified (probable).** In frame 1's draw order,
   the only UNTEXURED draw in the menu batch is a tex=13, texon=0
   quad drawn immediately after the menu-item glyphs, v0 at the
   engine origin. Under CTR_EmitState's untextured branch it renders
   as REPLACE(PRIMARY_COLOR) — a flat dark rectangle whose content
   legitimately changes with selection state. Runner-up (tex=17
   corner quad) has no tie to selection. CLIPLOG logs v0 only, so
   the quad's full extent is an evidence gap.

**Lane A's structural conclusion:** every draw shares the identical
uniform path, and the visible/invisible split correlates with
**texon**, not with transform, texture id, or draw size. The one
draw that needs no texture sampling is the one that survives. The
fault therefore most likely sits in the TEXTURED fragment path —
texture sampling/binding/data as actually delivered to the GPU —
not in matrices, uniforms, buffers, frag-op mode, or TEV config.
(Build 7's Lane A proved the upload MECHANISM — synchronous memcpy
+ TexFlush; it did not prove what the GPU samples at draw time:
binding state, format/params, or the alpha the sampler returns.)

## Lane B — Build 9 probe (patch 15)

- **TESTQUAD**, hooked in CTR_EndFrame before C3D_FrameEnd (the
  only seam after ALL engine draws; per-draw state makes an
  in-draw hook useless): two fully self-contained quads with a
  hard-coded IDENTITY MVP written straight into the FVUnif store —
  a magenta untextured quad centre-right, and a textured quad
  left-of-centre sampling the engine's own bound texture object.
  First 120 frames, logged.
- **UNIFLOG**: the first 8 real uploads read the MVP back out of
  citro3d's C3D_FVUnif store — what the library will actually flush
  at the next draw, comparable 1:1 against CLIPLOG's CPU fold.

## Outcome map (what Nate's run decides)

- Magenta YES + textured YES + menu NO → the GPU pipeline and the
  texture path both work under identity; suspicion falls back to
  per-draw engine state CTR_EmitState emits differently from the
  probe (blend/alpha-test settings on menu draws) — diff those next.
- Magenta YES + textured NO/garbage → textured fragment path
  convicted (Lane A's surviving hypothesis): next pass audits
  TexBind/format/params and the sampler's alpha at draw time.
- Magenta NO → downstream of uniforms (submission/present at the
  EndFrame seam itself becomes suspect, since the smudge proves
  in-frame engine draws can land).
- UNIFLOG ≠ CLIPLOG for the same draw → the store/upload link is
  broken after all, contradicting Lane A — re-open target 5 with
  the logged values in hand.

Pre-agreed follow-on if the ambiguous branch lands (magenta +
textured visible, menu absent): Lane A's forced-flat build —
CTR_EmitState ignores bTextured for one era of frames; menu
silhouettes in the right places would prove engine-draw submission
+ transform end-to-end on the GPU and confine the fault to texture
sampling/data alone.
