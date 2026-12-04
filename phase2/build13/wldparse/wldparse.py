#!/usr/bin/env python3
"""
wldparse.py -- offline, engine-lockstep parser for the entity-state section
of a Serious Sam TFE .wld file (Build 13 investigation, Lane WLD).

It re-implements, byte for byte, the reader path used on hardware:

  CWorld::Read_t            Engine/World/WorldIO.cpp:141
    -> ReadState_t          WorldIO.cpp:246   (DictionaryReadBegin, WSTA, version)
      -> ReadState_new_t    WorldIO.cpp:562   (WORLDSTATEVERSION_CURRENT == 9)
        -> creation pass    WorldIO.cpp:628   (ENs2: ulID, CTFileName, CPlacement3D)
        -> CEntity::Read_t  Engine/Entities/Entity.cpp:3267 (per entity)
             CLiveEntity::Read_t     Entity.cpp:3654 (+ FLOAT health)
             CRationalEntity::Read_t Entity.cpp:3753 (+ TIME, state stack)
             ReadProperties_t        Engine/Entities/EntityProperties.cpp:96
             CLightSource::Read_t    Engine/Light/LightSource.cpp:69 (optional LIGH)

Stream primitives (Engine/Base/Stream.h, CTString.cpp, FileName.cpp):
  - all scalars are 4 bytes little-endian in the file (INDEX/ULONG/FLOAT/
    COLOR/BOOL-as-INDEX), except SWORD inside CSoundObject (2 bytes).
  - CTString: INDEX length + raw bytes, no terminator (CTString.cpp:311).
    operator>> FREES the previous buffer first -- the Build 11/12 crash site.
  - CTFileName while the dictionary is enabled (DM_ENABLED, which is the
    case for the whole state section): a single INDEX into the state
    dictionary (FileName.cpp:262). CTFileNameNoDep is a plain CTString
    (EntityProperties.h:61).
  - EPT_STRINGTRANS (22): chunk "DTRS" then a CTString
    (EntityProperties.cpp, found and not-found branches alike).

Property identity: the packed ULONG in the stream is (ulID<<8)|type, and
ulID itself is (class_code<<8)+property_number, globally unique. Names are
resolved from the entity-class *_tables.h files in the engine tree
(CEntityProperty(EPT_..., (0xXXXX<<8)+N, _offsetof(Class, member), "name")).

Usage: wldparse.py <file.wld> [--window LO HI] [--tables DIR ...]
Outputs a per-entity trace on stdout and a machine-readable summary on
stderr; exit code 0 iff the parse stayed in sync through the last entity.
"""

import re
import struct
import sys
from pathlib import Path

# ---------------------------------------------------------------- stream ---
class Desync(Exception):
    def __init__(self, msg, offset):
        super().__init__(msg)
        self.offset = offset

class Stream:
    def __init__(self, data):
        self.d = data
        self.pos = 0

    def tell(self):
        return self.pos

    def seek(self, pos):
        self.pos = pos

    def read(self, n, what="bytes"):
        if n < 0 or self.pos + n > len(self.d):
            raise Desync(f"read of {n} B for {what} runs past EOF", self.pos)
        b = self.d[self.pos:self.pos + n]
        self.pos += n
        return b

    def u32(self, what="ULONG"):
        return struct.unpack("<I", self.read(4, what))[0]

    def i32(self, what="INDEX"):
        return struct.unpack("<i", self.read(4, what))[0]

    def f32(self, what="FLOAT"):
        return struct.unpack("<f", self.read(4, what))[0]

    def peek_id(self):
        return self.d[self.pos:self.pos + 4]

    def expect_id(self, cid, what="chunk"):
        got = self.read(4, what)
        if got != cid:
            raise Desync(f"ExpectID {cid!r} failed, found {got!r} ({what})",
                         self.pos - 4)
        return self.pos - 4

    def ctstring(self, what="CTString"):
        """operator>>(CTStream&, CTString&) -- CTString.cpp:311."""
        off = self.pos
        ln = self.i32("string length")
        if ln < 0 or ln > 1_000_000:
            raise Desync(f"implausible CTString length {ln} ({what})", off)
        raw = self.read(ln, what)
        return raw.decode("latin-1"), ln, off

    def filename(self, dictionary, what="CTFileName"):
        """operator>>(CTStream&, CTFileName&) with DM_ENABLED -- FileName.cpp:262."""
        off = self.pos
        idx = self.i32("dictionary index")
        if not (0 <= idx < len(dictionary)):
            raise Desync(f"dictionary index {idx} out of range "
                         f"[0,{len(dictionary)}) ({what})", off)
        return dictionary[idx], idx, off

    def placement(self):
        v = struct.unpack("<6f", self.read(24, "CPlacement3D"))
        return v

# ------------------------------------------------------- property tables ---
EPT_NAMES = {
    1: "ENUM", 2: "BOOL", 3: "FLOAT", 4: "COLOR", 5: "STRING", 6: "RANGE",
    7: "ENTITYPTR", 8: "FILENAME", 9: "INDEX", 10: "ANIMATION",
    11: "ILLUMINATIONTYPE", 12: "FLOATAABBOX3D", 13: "ANGLE", 14: "FLOAT3D",
    15: "ANGLE3D", 16: "FLOATplane3D", 17: "MODELOBJECT", 18: "PLACEMENT3D",
    19: "ANIMOBJECT", 20: "FILENAMENODEP", 21: "SOUNDOBJECT",
    22: "STRINGTRANS", 23: "FLOATQUAT3D", 24: "FLOATMATRIX3D", 25: "FLAGS",
    26: "MODELINSTANCE",
}
FIXED_SIZE = {  # EPT -> byte size of the value in the stream
    1: 4, 2: 4, 3: 4, 4: 4, 6: 4, 7: 4, 9: 4, 10: 4, 11: 4, 13: 4, 25: 4,
    14: 12, 15: 12, 18: 24, 12: 24, 16: 16, 23: 16, 24: 36,
}

PROP_RE = re.compile(
    r"CEntityProperty\(CEntityProperty::EPT_(\w+),\s*[^,]+,\s*"
    r"\(0x([0-9a-fA-F]+)<<8\)\+(\d+),\s*_offsetof\((\w+),\s*(\w+)\),\s*\"([^\"]*)\"")

def load_property_tables(dirs):
    """ulID -> (ept_name, class, member, display name) from *_tables.h."""
    table = {}
    for d in dirs:
        for f in sorted(Path(d).rglob("*_tables.h")):
            try:
                text = f.read_text(errors="replace")
            except OSError:
                continue
            for m in PROP_RE.finditer(text):
                ept, code, num, cls, member, disp = m.groups()
                ulid = (int(code, 16) << 8) + int(num)
                table[ulid] = (ept, cls, member, disp)
    return table

# ------------------------------------------------------------ sub-objects --
class Ctx:
    def __init__(self, dictionary, proptable):
        self.dictionary = dictionary
        self.proptable = proptable

def read_anim_object_core(s):
    """CAnimObject::Read_t (Anim.cpp:1125) without the leading filename."""
    if s.peek_id() == b"ANOB":
        s.expect_id(b"ANOB", "anim object")
        s.read(16, "ANOB body")          # TIME + INDEX + INDEX + ULONG
    else:
        s.read(8, "anim object (old)")   # TIME + INDEX

def read_texture_object(s, ctx):
    """ReadTextureObject_t (ReplaceFile.cpp:196)."""
    s.filename(ctx.dictionary, "texture filename")
    read_anim_object_core(s)

def read_model_object(s, ctx, depth=0):
    """ReadModelObject_t (ReplaceFile.cpp:245)."""
    if depth > 8:
        raise Desync("model object attachment recursion too deep", s.tell())
    s.filename(ctx.dictionary, "model filename")
    # CModelObject::Read_t (Model.cpp:1943)
    read_anim_object_core(s)
    if s.peek_id() == b"MODT":
        s.expect_id(b"MODT", "model blend color")
        s.read(4, "blend color")
    s.read(4, "patch mask")
    s.read(12, "stretch")
    s.read(4, "color mask")
    # textures
    if s.peek_id() == b"MTEX":
        s.expect_id(b"MTEX", "multi-texturing")
        for _ in range(4):
            read_texture_object(s, ctx)
    else:
        read_texture_object(s, ctx)
    # attachments
    if s.peek_id() == b"ATCH":
        s.expect_id(b"ATCH", "attachments")
        ct = s.i32("attachment count")
        if ct < 0 or ct > 10000:
            raise Desync(f"implausible attachment count {ct}", s.tell() - 4)
        for _ in range(ct):
            s.read(4, "attachment position")
            s.placement()
            read_model_object(s, ctx, depth + 1)

def read_model_instance(s, ctx, depth=0):
    """ReadModelInstance_t (ReplaceFile.cpp:858): MI03 (new) or SKMI (old)."""
    if depth > 8:
        raise Desync("model instance child recursion too deep", s.tell())
    tag = s.peek_id()
    if tag == b"MI03":
        s.expect_id(b"MI03", "model instance")
        s.ctstring("model instance name")
        s.read(4, "current bbox index")
        s.read(12, "stretch")
        s.read(4, "model color")
        # ReadMeshInstances_t
        s.expect_id(b"MSHI", "mesh instances")
        ctm = s.i32("mesh count")
        for _ in range(ctm):
            s.expect_id(b"MESH", "mesh")
            s.filename(ctx.dictionary, "mesh filename")
            s.expect_id(b"MITS", "mesh textures")
            ctt = s.i32("texture instance count")
            for _ in range(ctt):
                s.expect_id(b"TITX", "texture instance")
                s.filename(ctx.dictionary, "texture filename")
                s.ctstring("texture id")
        # ReadSkeleton_t
        s.expect_id(b"SKEL", "skeleton")
        if s.i32("has skeleton"):
            s.filename(ctx.dictionary, "skeleton filename")
        # ReadAnimSets_t
        s.expect_id(b"ANAS", "anim sets")
        cta = s.i32("anim set count")
        for _ in range(cta):
            s.filename(ctx.dictionary, "anim set filename")
        # ReadAnimQueue_t
        s.expect_id(b"MIAQ", "anim queue")
        ctl = s.i32("anim list count")
        for _ in range(ctl):
            s.expect_id(b"AQAL", "anim list")
            s.read(8, "anim list times")
            ctp = s.i32("played anim count")
            for _ in range(ctp):
                s.expect_id(b"ALPA", "played anim")
                s.read(16, "played anim fields")
                s.ctstring("played anim id")
                if s.peek_id() == b"PASP":
                    s.expect_id(b"PASP", "played anim speed")
                    s.read(4, "speed multiplier")
        # ReadColisionBoxes_t
        s.expect_id(b"MICB", "collision boxes")
        ctb = s.i32("collision box count")
        for _ in range(ctb):
            s.read(24, "collision box")
            s.ctstring("collision box name")
        s.expect_id(b"AFBB", "all-frames bbox")
        s.read(24, "all-frames bbox")
        # ReadOffsetAndChildren_t
        s.expect_id(b"MIOF", "instance offset")
        s.read(28, "QVect offset")       # FLOAT3D + FLOATquat3D
        s.ctstring("parent bone id")
        s.expect_id(b"MICH", "instance children")
        ctc = s.i32("child count")
        for _ in range(ctc):
            read_model_instance(s, ctx, depth + 1)
        s.expect_id(b"ME03", "model instance end")
    elif tag == b"SKMI":
        s.expect_id(b"SKMI", "model instance (old)")
        s.ctstring("model instance name")
        ctm = s.i32("mesh count")
        for _ in range(ctm):
            s.filename(ctx.dictionary, "mesh filename")
            ctt = s.i32("texture instance count")
            for _ in range(ctt):
                s.filename(ctx.dictionary, "texture filename")
                s.ctstring("texture id")
        if s.i32("has skeleton"):
            s.filename(ctx.dictionary, "skeleton filename")
        cta = s.i32("anim set count")
        for _ in range(cta):
            s.filename(ctx.dictionary, "anim set filename")
        ctb = s.i32("collision box count")
        s.read(24 * ctb, "collision boxes (old)")
        s.read(4, "current bbox index")
        s.read(12, "stretch")
        s.read(4, "model color")
        ctl = s.i32("anim list count")
        for _ in range(ctl):
            s.read(8, "anim list times")
            ctp = s.i32("played anim count")
            for _ in range(ctp):
                s.read(16, "played anim fields")
                s.ctstring("played anim id")
        s.read(28, "QVect offset")
        s.ctstring("parent bone id")
        ctc = s.i32("child count")
        for _ in range(ctc):
            read_model_instance(s, ctx, depth + 1)
    else:
        raise Desync(f"unknown model instance format {tag!r}", s.tell())

def read_sound_object(s, ctx):
    """CSoundObject::Read_t (SoundObject.cpp:628), via ReadSoundObject_t.
    filename + 19x4B fields + 2xSWORD(2B) + 7x4B fields = filename + 80 B."""
    s.filename(ctx.dictionary, "sound filename")
    s.read(80, "sound object body")

def read_anim_object_prop(s, ctx):
    """ReadAnimObject_t (ReplaceFile.cpp:880): filename + CAnimObject::Read_t."""
    s.filename(ctx.dictionary, "anim filename")
    read_anim_object_core(s)

# --------------------------------------------------------------- entities --
def read_property_value(s, ctx, ept, rec):
    """One property value, sized exactly as ReadProperties_t reads it.
    NOTE: ReadProperties_t sizes the value from the *stream* type byte for
    every type except STRINGTRANS-vs-STRING fixup, which does not change
    the byte count except that a stream STRINGTRANS always carries DTRS,
    and a stream STRING never does -- regardless of whether the property
    was found in the class table (EntityProperties.cpp:96-411)."""
    if ept in FIXED_SIZE:
        s.read(FIXED_SIZE[ept], EPT_NAMES.get(ept, "?"))
    elif ept == 5:      # STRING
        val, ln, off = s.ctstring("EPT_STRING")
        rec.update(kind="string", len=ln, lenoff=off, val=val)
    elif ept == 20:     # FILENAMENODEP == CTString
        val, ln, off = s.ctstring("EPT_FILENAMENODEP")
        rec.update(kind="string", len=ln, lenoff=off, val=val)
    elif ept == 22:     # STRINGTRANS
        doff = s.expect_id(b"DTRS", "translatable string")
        val, ln, off = s.ctstring("EPT_STRINGTRANS")
        rec.update(kind="stringtrans", len=ln, lenoff=off, doff=doff,
                   val=val)
    elif ept == 8:      # FILENAME (dictionary index)
        val, idx, off = s.filename(ctx.dictionary, "EPT_FILENAME")
        rec.update(kind="filename", len=None, lenoff=off, val=val)
    elif ept == 17:     # MODELOBJECT
        read_model_object(s, ctx)
    elif ept == 19:     # ANIMOBJECT
        read_anim_object_prop(s, ctx)
    elif ept == 21:     # SOUNDOBJECT
        read_sound_object(s, ctx)
    elif ept == 26:     # MODELINSTANCE
        read_model_instance(s, ctx)
    else:
        raise Desync(f"unknown property type {ept}", s.tell())

def read_properties(s, ctx, ent):
    """CEntity::ReadProperties_t (EntityProperties.cpp:96)."""
    s.expect_id(b"PRPS", "properties")
    ct = s.i32("property count")
    if ct < 0 or ct > 10000:
        raise Desync(f"implausible property count {ct}", s.tell() - 4)
    ent["prop_count"] = ct
    for k in range(ct):
        poff = s.tell()
        packed = s.u32("packed property id+type")
        ulid, ept = packed >> 8, packed & 0xFF
        name = ctx.proptable.get(ulid)
        rec = {"n": k, "off": poff, "ulid": ulid, "ept": ept,
               "type": EPT_NAMES.get(ept, f"?{ept}"),
               "name": (f"{name[1]}.{name[2]}" if name else None)}
        read_property_value(s, ctx, ept, rec)
        rec["end"] = s.tell()
        ent["props"].append(rec)

def read_entity(s, ctx, ent):
    """CEntity::Read_t + CLiveEntity/CRationalEntity trailers.
    The trailer length is class-dependent and not self-delimiting, so it is
    resolved by the caller against the next entity's start offset."""
    start = s.tell()
    ent["start"] = start
    tag = s.peek_id()
    if tag == b"ENT4":
        s.expect_id(b"ENT4", "entity v4")
        s.read(4, "entity id")
        s.read(4, "entity size")
        ent["render_type"] = s.i32("render type")
        s.read(16, "physics/collision/spawn/flags")
        s.read(36, "rotation matrix")
    elif tag == b"ENT3":
        s.expect_id(b"ENT3", "entity v3")
        ent["render_type"] = s.i32("render type")
        s.read(16, "physics/collision/spawn/flags")
        s.read(36, "rotation matrix")
    elif tag == b"ENT2":
        s.expect_id(b"ENT2", "entity v2")
        ent["render_type"] = s.i32("render type")
        s.read(16, "physics/collision/spawn/flags")
    else:
        ent["render_type"] = s.i32("render type (no chunk)")
        s.read(12, "physics/collision/flags")
    rt = ent["render_type"]
    if rt in (4, 8):        # RT_BRUSH / RT_FIELDBRUSH
        ent["brush_index"] = s.i32("brush index")
    elif rt == 11:          # RT_TERRAIN
        ent["terrain_index"] = s.i32("terrain index")
    elif rt in (3, 5):      # RT_MODEL / RT_EDITORMODEL
        read_model_object(s, ctx)
    elif rt in (9, 10):     # RT_SKAMODEL / RT_SKAEDITORMODEL
        read_model_instance(s, ctx)
    elif rt == 7:           # RT_VOID
        pass
    # optional parent
    if s.peek_id() == b"PART":
        s.expect_id(b"PART", "parent")
        ent["parent"] = s.i32("parent index")
        s.placement()
    read_properties(s, ctx, ent)
    # optional light source (CLightSource::Read_t peeks LIGH)
    if s.peek_id() == b"LIGH":
        loff = s.expect_id(b"LIGH", "light source")
        ctl = s.i32("shadow layer count")
        if ctl < 0 or ctl > 100000:
            raise Desync(f"implausible LIGH layer count {ctl}", loff)
        s.read(20 * ctl, "shadow layers")   # 5 INDEX per layer
        ent["ligh_layers"] = ctl
    ent["props_end"] = s.tell()

# ------------------------------------------------------------------ main ---
def parse_dictionary(s):
    """ReadDictionary_intenal_t (Stream.cpp:663) at the DPOS target."""
    save = s.tell()
    # caller positioned us at DPOS already consumed; read target
    raise AssertionError("internal: use parse_dictionary_at")

def parse_dictionary_at(s, offset):
    save = s.tell()
    s.seek(offset)
    s.expect_id(b"DICT", "dictionary")
    ct = s.i32("dictionary count")
    names = []
    for _ in range(ct):
        # dictionary entries are written in DM_PROCESSING mode:
        # "DFNM" + CTString (FileName.cpp operator<<, else branch)
        s.expect_id(b"DFNM", "dictionary entry")
        val, _, _ = s.ctstring("dictionary entry")
        names.append(val)
    s.expect_id(b"DEND", "dictionary end")
    endpos = s.tell()
    s.seek(save)
    return names, endpos

def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    wlo = whi = None
    tables_dirs = []
    argv = sys.argv[1:]
    for i, a in enumerate(argv):
        if a == "--window":
            wlo, whi = int(argv[i + 1]), int(argv[i + 2])
        if a == "--tables":
            tables_dirs.append(argv[i + 1])
    path = args[0]
    data = open(path, "rb").read()
    s = Stream(data)
    proptable = load_property_tables(tables_dirs) if tables_dirs else {}
    print(f"# file {path} size {len(data)} (0x{len(data):x})", file=sys.stderr)
    print(f"# property table entries: {len(proptable)}", file=sys.stderr)

    # ---- locate the state section -------------------------------------
    # CWorld::Read_t: ExpectID WRLD, ReadBrushes_t (skipped here; the state
    # dictionary DPOS is the second DPOS in the file and WSTA follows it).
    # We find WSTA directly and validate the whole state header below.
    wsta = data.find(b"WSTA")
    assert wsta > 0, "WSTA not found"
    # state dictionary: the DPOS immediately before WSTA
    dpos = data.rfind(b"DPOS", 0, wsta)
    s.seek(dpos + 4)
    dict_target = s.i32("state dictionary offset")
    dictionary, dict_end = parse_dictionary_at(s, dict_target)
    print(f"# state dictionary: DPOS@0x{dpos:x} -> DICT@0x{dict_target:x}, "
          f"{len(dictionary)} entries, ends 0x{dict_end:x}", file=sys.stderr)
    ctx = Ctx(dictionary, proptable)

    # ---- ReadState_t / ReadState_new_t header --------------------------
    s.seek(wsta)
    s.expect_id(b"WSTA", "world state")
    version = s.i32("world state version")
    assert version == 9, f"WORLDSTATEVERSION {version} != 9 (CURRENT)"
    # ReadInfo_t(bMaybeDescription=TRUE): WLIF + DTRS + name + flags + desc
    hdr = {}
    if s.peek_id() == b"WLIF":
        s.expect_id(b"WLIF", "world info")
        if s.peek_id() == b"DTRS":
            s.expect_id(b"DTRS", "world name translation")
        hdr["name"], _, _ = s.ctstring("world name")
        hdr["spawn_flags"] = s.u32("world spawn flags")
        hdr["description"], _, _ = s.ctstring("world description")
    else:
        hdr["description"], _, _ = s.ctstring("world description")
    s.read(4, "background color")
    if s.peek_id() == b"NFID":
        s.expect_id(b"NFID", "next entity id")
        hdr["next_entity_id"] = s.u32("next entity id")
    s.expect_id(b"BGVW", "background viewer")
    hdr["bg_viewer"] = s.i32("background viewer index")
    s.expect_id(b"BRDP", "backdrop")
    for _ in range(3):
        s.ctstring("backdrop string")
    s.read(48, "backdrop floats")
    s.expect_id(b"BDRO", "backdrop object")
    s.ctstring("backdrop object name")
    s.expect_id(b"VWPS", "viewer position")
    s.placement()
    s.read(4, "target distance")
    if s.peek_id() == b"TBPS":
        s.expect_id(b"TBPS", "thumbnail position")
        s.placement()
        s.read(4, "thumbnail target distance")
    # entity creation pass
    by_id = False
    if s.peek_id() == b"ENTs":
        s.expect_id(b"ENTs", "entities")
    else:
        s.expect_id(b"ENs2", "entities v2")
        by_id = True
    ct_entities = s.i32("entity count")
    print(f"# WSTA@0x{wsta:x} version={version} name={hdr.get('name')!r} "
          f"next_id={hdr.get('next_entity_id')} bg_viewer={hdr['bg_viewer']} "
          f"entities={ct_entities} by_id={by_id}", file=sys.stderr)
    creation = []
    for i in range(ct_entities):
        off = s.tell()
        uid = s.u32("entity id") if by_id else None
        cls, didx, _ = s.filename(dictionary, "entity class")
        pl = s.placement()
        creation.append({"index": i, "off": off, "uid": uid,
                         "class": cls, "dict_index": didx, "placement": pl})
    print(f"# creation pass ends at 0x{s.tell():x}", file=sys.stderr)

    # ---- entity Read_t pass ---------------------------------------------
    # Anchor scan: ENT4 occurs exactly ct_entities times in the state data
    # (verified: 1585 occurrences file-wide, first one exactly at the end
    # of the creation pass). The anchors are used ONLY to resolve the
    # class-dependent trailer (CEntity: 0 B; CLiveEntity: +4 B health;
    # CRationalEntity: +4 B health + 4 B timer + 4 B count + 4 B/state),
    # whose length is not self-delimiting in the stream. Every entity must
    # start exactly on its anchor and its trailer must validate against
    # the anchor gap, so a desync inside an entity is still caught.
    anchors = []
    p = data.find(b"ENT4", s.tell())
    while p != -1 and len(anchors) < ct_entities:
        anchors.append(p)
        p = data.find(b"ENT4", p + 1)
    assert len(anchors) == ct_entities, \
        f"ENT4 anchor count {len(anchors)} != entity count {ct_entities}"
    assert anchors[0] == s.tell(), "first ENT4 not at creation-pass end"
    print(f"# ENT4 anchors: {len(anchors)}, first 0x{anchors[0]:x}, "
          f"last 0x{anchors[-1]:x}", file=sys.stderr)

    entities = []
    desyncs = []
    for i in range(ct_entities):
        ent = {"index": i, "class": creation[i]["class"],
               "uid": creation[i]["uid"], "props": []}
        if s.tell() != anchors[i]:
            desyncs.append((i, s.tell(),
                            f"entity start 0x{s.tell():x} != ENT4 anchor "
                            f"0x{anchors[i]:x}", ent))
            entities.append(ent)
            print(f"DESYNC entity {i}: start != anchor", file=sys.stderr)
            break
        try:
            read_entity(s, ctx, ent)
            # trailer resolution + validation against the next anchor.
            # Grammar (all after CEntity::Read_t's properties + opt. LIGH):
            #   plain    : nothing                                   (CEntity)
            #   live     : FLOAT health                              (CLiveEntity)
            #   rational : health + TIME timer + INDEX ct + ct*SLONG (CRationalEntity)
            #   movable  : rational + [ "MENT" + INDEX stand-on
            #              + INDEX ctNear + ctNear*INDEX ]          (CMovableEntity,
            #              + BOOL bWasMoving                         MovableEntity.es:509)
            if i + 1 < ct_entities:
                nxt = anchors[i + 1]
                tstart = s.tell()
                tlen = nxt - tstart
                ent["trailer_len"] = tlen
                ent["trailer"] = data[tstart:nxt]
                if tlen == 0:
                    ent["trailer_kind"] = "plain (CEntity)"
                elif tlen == 4:
                    ent["trailer_kind"] = "live (+health)"
                elif tlen >= 12:
                    ctst = struct.unpack_from("<i", data, tstart + 8)[0]
                    base = 12 + 4 * ctst
                    if base == tlen:
                        ent["trailer_kind"] = f"rational (states={ctst})"
                    elif data[tstart + base:tstart + base + 4] == b"MENT":
                        ctnear = struct.unpack_from(
                            "<i", data, tstart + base + 8)[0]
                        total = base + 12 + 4 * ctnear + 4
                        if total != tlen:
                            raise Desync(
                                f"movable trailer mismatch: len {tlen}, "
                                f"states={ctst}, ctNear={ctnear} implies "
                                f"{total}", tstart)
                        ent["trailer_kind"] = (
                            f"movable (states={ctst}, near={ctnear})")
                    elif base + 4 == tlen:
                        ent["trailer_kind"] = \
                            f"movable, no MENT (states={ctst})"
                    else:
                        raise Desync(
                            f"trailer mismatch: len {tlen}, state count "
                            f"{ctst} implies base {base}", tstart)
                else:
                    raise Desync(f"unclassifiable trailer length {tlen}",
                                 tstart)
                s.seek(nxt)
        except Desync as e:
            desyncs.append((i, e.offset, str(e), ent))
            entities.append(ent)
            print(f"DESYNC entity {i} ({ent['class']}) at 0x{e.offset:x}: {e}",
                  file=sys.stderr)
            break
        entities.append(ent)
    if entities and "props_end" in entities[-1] and len(entities) == ct_entities:
        # last entity: parse trailer greedily (health [+ timer + stack])
        ent = entities[-1]
        s.seek(ent["props_end"])
        tail_start = s.tell()
        try:
            s.read(4, "health")
            timer = s.f32("timer")
            ctst = s.i32("state count")
            if 0 <= ctst <= 1000:
                s.read(4 * ctst, "state stack")
                ent["trailer_len"] = s.tell() - tail_start
                ent["after_last"] = (s.tell(), data[s.tell():s.tell() + 4])
        except Desync:
            pass

    # ---- output -----------------------------------------------------------
    lo = wlo if wlo is not None else 0
    hi = whi if whi is not None else ct_entities - 1
    for ent in entities:
        i = ent["index"]
        if not (lo <= i <= hi):
            continue
        print(f"ENTITY {i} uid={ent['uid']} class={ent['class']} "
              f"start=0x{ent.get('start', -1):x} rt={ent.get('render_type')} "
              f"props={ent.get('prop_count')} trailer={ent.get('trailer_len')}")
        for p in ent["props"]:
            line = (f"  prop[{p['n']}] @0x{p['off']:x} ulid=0x{p['ulid']:06x} "
                    f"type={p['type']}({p['ept']}) name={p['name']}")
            if p.get("kind") in ("string", "stringtrans"):
                line += f" len={p['len']} lenoff=0x{p['lenoff']:x} "
                if p.get("kind") == "stringtrans":
                    line += f"dtrs=0x{p['doff']:x} "
                line += f"val={p['val'][:48]!r}"
            elif p.get("kind") == "filename":
                line += f" file={p['val']!r}"
            print(line)
    ok = not desyncs and len(entities) == ct_entities
    print(f"# SYNC: {'OK through all entities' if ok else 'FAILED'}; "
          f"entities parsed={len(entities)}/{ct_entities}; "
          f"final pos=0x{s.tell():x}", file=sys.stderr)
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
