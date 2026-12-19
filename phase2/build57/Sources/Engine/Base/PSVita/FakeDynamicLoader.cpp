/* Copyright (c) 2002-2012 Croteam Ltd. All rights reserved. */

#include <Engine/Engine.h>
#include <Engine/Base/DynamicLoader.h>
#include <Engine/Base/Console.h>
#include <Engine/Base/PSVita/FakeExports.h>

// this is used to statically build a map of exports
// see lib sources for more

// CFakeLib

CFakeLib::CFakeLib(const char *libname, std::initializer_list<SymPair> syms) :
    name(libname), symtab(syms)
{
    CFakeExportRegistry::AddLib(name, this);
}

void CFakeLib::AddExport(const char *sym, void *val)
{
    symtab.push_back({sym, val});
}

void *CFakeLib::GetExport(const char *sym)
{
    for (auto pair : symtab)
    {
        if (pair.first == sym)
            return pair.second;
    }
    return nullptr;
}

// CFakeExportRegistry

std::vector<CFakeExportRegistry::LibPair> CFakeExportRegistry::libmap;

void CFakeExportRegistry::AddLib(const char *libname, CFakeLib *lib)
{
    libmap.push_back({ libname, lib });
}

CFakeLib *CFakeExportRegistry::GetLib(const char *libname)
{
    for (auto pair : libmap)
    {
        if (pair.first == libname)
            return pair.second;
    }
    return nullptr;
}

// CFakeDynamicLoader

class CFakeDynamicLoader : public CDynamicLoader
{
public:
    CFakeDynamicLoader(const char *libname);
    virtual ~CFakeDynamicLoader(void);
    virtual void *FindSymbol(const char *sym);
    virtual const char *GetError(void);

protected:
    void DoOpen(const char *lib);
    void SetError(const char *err);
    CFakeLib *module;
    const char *err;
};


CDynamicLoader *CDynamicLoader::GetInstance(const char *libname)
{
    return(new CFakeDynamicLoader(libname));
}


void CFakeDynamicLoader::SetError(const char *msg)
{
    err = msg;
}


const char *CFakeDynamicLoader::GetError(void)
{
    return err;
}


void *CFakeDynamicLoader::FindSymbol(const char *sym)
{
    if (!module)
    {
        SetError("lib not loaded");
        return NULL;
    }
    return module->GetExport(sym);
}


/* SAM3DS Build 20 (patch 27): runtime game selection for the combined
 * title. One binary links BOTH library sets. The TFE set registers
 * under the canonical names the engine and the data ask for
 * ("Entities", "Game"); the MP set registers under
 * "EntitiesMP"/"GameMP". This flag, set by the game selector in
 * SeriousSam.cpp before SE_InitEngine, selects which set answers a
 * request: when the Second Encounter is selected, the "MP"-suffixed
 * registration is tried FIRST (SAM3DS B23, class 76 -- see DoOpen
 * below; the original shape retried with "MP" only on failure, which
 * let TSE names that exist in both sets resolve to TFE's). When the
 * flag is clear the behaviour is byte-for-byte the original
 * single-game lookup. */
int _sam3ds_iSecondEncounter = 0;

/* SAM3DS B23 (patch 30, class 76): flavour-FIRST resolution, plus a
 * once-per-package resolution log. Build 22's hardware verdict
 * convicted the old retry-on-failure shape: TSE's entity package is
 * NAMED "Entities" in its data (Bin\Entities.dll) but built from the
 * EntitiesMP sources, and the canonical "Entities" registration
 * EXISTS in the combined title -- it is TFE's. A lookup that retries
 * only on failure therefore resolves every TSE class against TFE's
 * library: the one class with no TFE twin threw ("Class
 * 'CEnvironmentParticlesHolder' not found in entity class package
 * file 'Entities'"), and every shared class would have silently
 * taken the TFE implementation. When the Second Encounter is
 * selected, the MP twin is now tried FIRST and the canonical name is
 * the fallback; names with no MP twin ("Internal", shader libraries,
 * mod-extension names) resolve exactly as before, at the cost of one
 * extra failed lookup. When the flag is clear the lookup is the
 * original single-game one, unchanged. Every name-based resolution
 * in the build funnels through this one function (GetInstance census
 * in phase2/patches/30-build23.md), so flavour-scoping here scopes
 * them all. Each distinct requested name is logged once:
 *   SAM3DS B23 LIBRES name=<requested> resolved=<registration|NONE> flavour=<tse|tfe>
 * making any future routing failure decidable from the log alone. */
static void Sam3DSLibresLogOnce(const char *strRequested,
                                const char *strResolved)
{
    static char astrLogged[32][64];
    static int ctLogged = 0;
    int i;
    for (i = 0; i < ctLogged; i++) {
        if (strcmp(astrLogged[i], strRequested) == 0) return;
    }
    if (ctLogged < 32) {
        strncpy(astrLogged[ctLogged], strRequested, 63);
        astrLogged[ctLogged][63] = 0;
        ctLogged++;
    }
    CPrintF("SAM3DS B23 LIBRES name=%s resolved=%s flavour=%s\n",
            strRequested, strResolved ? strResolved : "NONE",
            _sam3ds_iSecondEncounter ? "tse" : "tfe");
}

void CFakeDynamicLoader::DoOpen(const char *lib)
{
    char strResolved[64];
    strResolved[0] = 0;
    module = NULL;
    if (_sam3ds_iSecondEncounter)
    {
        char strMPName[64];
        size_t slLen = strlen(lib);
        if (slLen + 3 < sizeof(strMPName))
        {
            memcpy(strMPName, lib, slLen);
            memcpy(strMPName + slLen, "MP", 3); // includes the NUL
            module = CFakeExportRegistry::GetLib(strMPName);
            if (module) {
                strcpy(strResolved, strMPName);
            }
        }
    }
    if (!module)
    {
        module = CFakeExportRegistry::GetLib(lib);
        if (module) {
            strncpy(strResolved, lib, sizeof(strResolved) - 1);
            strResolved[sizeof(strResolved) - 1] = 0;
        }
    }
    Sam3DSLibresLogOnce(lib, module ? strResolved : NULL);
    if (!module)
    {
        SetError("unknown lib name");
        return;
    }
}


CTFileName CDynamicLoader::ConvertLibNameToPlatform(const char *libname)
{
    // for the fake loader, platform filename is just the filename
    CTFileName fnm = CTString(libname);
    return fnm.FileName();
}


CFakeDynamicLoader::CFakeDynamicLoader(const char *libname)
    : module(NULL),
      err(NULL)
{
    if (libname == NULL)
        DoOpen("Internal");
    else
    {
        CTFileName fnm = ConvertLibNameToPlatform(libname);
        DoOpen(fnm);
    }
}


CFakeDynamicLoader::~CFakeDynamicLoader(void)
{

}


// end of FakeDynamicLoader.cpp ...
