# Install the First Encounter preview

You'll need a New Nintendo 3DS family system with a working CIA installer and
the data from your own PC Classic copy of **The First Encounter**. The preview
CIA is the application only, not a copy of the game.

## Update an existing install

1. Back up `sdmc:/sam3ds/data/SaveGame/`, plus your scripts/settings and
   controls. Leave the installed data on the card.
2. Copy only the matching 1.55.0 CIA to the card and install it, then launch
   Serious Sam and pick **The First Encounter**. An older preview using title
   ID `00040000053A1300` is the same application, not a separate HOME Menu
   title for side-by-side tests.
3. The 1.55.0 main log starts with `Serious Sam 3DS Build 55 Dot QA0`.
   If you compare versions, play the same section with the same save/settings.

Do not run Ports Builder v0.1.1's **Copy to SD** over an existing install just
to switch to this preview. Its bundled Sam payload is 1.49.0, and copying
the complete package can replace existing controls and settings.

## Set up a fresh card

Copy the following from your own PC Classic game folder. Keep the folder names
and their contents rather than combining the files into a single ZIP:

```text
sdmc:/sam3ds/data/
  1_00c.gro
  1_00_music.gro
  1_00c_Logo.gro
  1_00c_scripts.gro
  1_04_patch.gro
  Levels/
  Controls/Controls0.ctl
  Scripts/PersistentSymbols.ini
```

The five archives, levels and controls file come from the PC copy. If no
`PersistentSymbols.ini` exists yet, use the repository's
[starter settings](../../phase1/patches/PersistentSymbols.build1.ini).
Do not overwrite an existing settings file. From 1.55.0 the game also writes
`Scripts/Sam3DSDetail.ini` there when you change Options > DETAIL AND
SPEED; delete it to go back to the default detail settings. Then install the application
CIA and choose The First Encounter.
