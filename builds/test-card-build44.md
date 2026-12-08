# Test card — Build 44 (v1.44.0)

One run on the console, from the CIA:
1. Boot → TFE → menu → NEW GAME → Hatshepsut. Watch the intro flyover (it should be textured, like B43).
2. **Skip the intro and play.** Does the game keep running past the point where B43 froze (about 10 s after the skip)? Walk around, shoot, ~2 minutes.
3. Exit via HOME.

Bring back `build44.log`, `build44-witness.log`, `boot.log`, plus a video if you can.

Log lines that matter:
- `B43 MEM heap=65536KB linear=~104000KB`: the heap split took.
- `B43 MEMFAIL`: should be none, or far fewer than B43's 113.
- `B44 VTXWIN ... ring_ok=1`: the vertex ring is where the GPU can read it.
- `B44 FONTHEAL`: the bottom-screen font was overwritten and repaired. Also say whether the bottom text looks normal in-game now.
- `W44CENSUS` / `W44SLOT`: only if it freezes again. These name the stuck GPU work.
