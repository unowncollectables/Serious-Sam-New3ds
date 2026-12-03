# Serious Sam 3DS — SD card layout & install (for Nate)

## The shape of it

The game ships as a **small CIA** (the engine, a few hundred KB) plus a
**data folder on your SD card** that you fill with files from your own PC
Classic install. Nothing of Croteam's is inside the CIA — same BYO-data rule
as the Pokémon ports, just with a folder instead of a patch-builder.

## SD card layout

```
sdmc:/
  sam3ds/
    build0.log          <- the build writes its log here (build number first line)
    data/
      SE1_10b.gro       <- free scaffolding pack (Croteam's own free demo data)
      ... later: your TFE/TSE .gro files go here too
  cia/
    sam3ds-BUILD0-178.cia       <- install this one
    sam3ds-MEMPROBE-A-124.cia   <- and this one (the control)
```

## Install (about two minutes)

1. Copy the `sam3ds` folder and the two `.cia` files onto your SD card
   (the CIAs can live anywhere — `cia/` is just tidy).
2. Put the SD back in the New 3DS, open **FBI**, browse to each CIA and
   install it. Two new icons appear on the HOME menu:
   "Serious Sam 3DS Build 0 178MB" and "Serious Sam 3DS MemProbe A 124MB".
3. Copy `SE1_10b.gro` (from the files Ghost sends alongside) into
   `sdmc:/sam3ds/data/`. Build 0 only *checks* that the data folder mounts
   and lists what's in it — it doesn't play the data yet.

## What Build 0 is

A platform probe, not the game yet: it boots, writes its measurements to
`sdmc:/sam3ds/build0.log`, shows them on the top screen, checks the data
folder, then waits. Its one job is to answer the memory-mode question on
real hardware (does the 178 MB mode behave — HOME menu, suspend, exit)
before the engine is built on top of it. The full test is on the test card
(`test-card-build0.md`).
