// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// emu_catfiles.cpp: an emulator's own files fetched from the catalog: the signed catalog's entry of this app
// may carry `file` lines (catalog-format.md); the ones the card lacks are downloaded, checked (size, SHA-256) and put in
// place. Run by the kernel once a boot, in the outer screen with the network up, when the machine asks for it
// (emu_machine_t's files_wanted). The addresses are the catalog's: none is in the program.

#include <circle/logger.h>
#include <circle/string.h>
#include <string>
#include <string.h>
#include "catalogkeys.h"
#include "emu_platform.h"
#include "rmcatalog.h"
#include "rmhttps.h"
#include "rmnet.h"
#include "rmsettings.h"

static const char From[] = "catfiles";

struct TShow
{
	const char *pHeading;
	bool bStopped;
};

static boolean Step (unsigned nIndex, unsigned nCount, const char *pPath, void *pParam)
{
	TShow *pShow = static_cast<TShow *> (pParam);
	const char *pName = strrchr (pPath, '/');
	CString Line;
	Line.Format ("FILE %u OF %u", nIndex + 1, nCount);
	const emu_progress_t Progress = {pShow->pHeading, pName != 0 ? pName + 1 : pPath, (const char *) Line, "", "ESC to stop",
					 (int) (nIndex * 100 / (nCount > 0 ? nCount : 1))};
	emu_progress (&Progress);
	if (emu_progress_cancel ())
	{
		pShow->bStopped = true;
		return FALSE;
	}
	return TRUE;
}

// How many files arrived; rSaid: a line for the outer screen, empty when there is nothing to say (no catalog reached, no
// such lines: tried again at the next boot)
unsigned EmuCatalogFiles (const char *pId, const char *pHeading, std::string &rSaid)
{
	rSaid.clear ();
	CRMNet *pNet = CRMNet::Get ();
	if (pNet == 0 || !pNet->IsRunning ())
	{
		return 0;
	}
	const emu_progress_t Connecting = {pHeading, "", "CONNECTING", "", "", 0};
	emu_progress (&Connecting);

	CRMHTTPS HTTPS (pNet->GetNet ());
	HTTPS.LoadBuiltinRoots ();
	HTTPS.SetTimeout (15);
	CRMCatalog Catalog (&HTTPS);
	for (const char *pKey : s_CatalogKeys)
	{
		if (pKey != 0)
		{
			Catalog.AddKey (pKey, strlen (pKey));
		}
	}
	Catalog.AddKeysIn (RM_CATALOG_KEYS_DIR);
	const char *pSet = CRMSettings::Get ()->GetString ("catalog");
	const std::string URL = pSet != 0 && *pSet != '\0' ? pSet : RM_CATALOG_URL;
	if (!Catalog.Fetch (URL.c_str ()))
	{
		CLogger::Get ()->Write (From, LogWarning, "catalog: %s", Catalog.GetReport ());
		return 0;
	}
	const CRMCatalog::TEntry *pEntry = Catalog.Find (pId);
	if (pEntry == 0 || pEntry->Files.empty ())
	{
		CLogger::Get ()->Write (From, LogNotice, "catalog %u: no files for %s", Catalog.GetSerial (), pId);
		return 0;
	}
	TShow Show = {pHeading, false};
	const unsigned nGot = Catalog.FetchFiles (pId, Step, &Show);
	CLogger::Get ()->Write (From, LogNotice, "catalog %u: %u fetched of %u listed for %s%s%s", Catalog.GetSerial (), nGot,
				(unsigned) pEntry->Files.size (), pId, *Catalog.GetReport () != '\0' ? ": " : "", Catalog.GetReport ());
	if (nGot > 0)
	{
		CString Said;
		Said.Format ("%u file%s downloaded", nGot, nGot == 1 ? "" : "s");
		rSaid = (const char *) Said;
	}
	else if (!Show.bStopped && *Catalog.GetReport () != '\0')
	{
		rSaid = "The download failed: tried again at the next start";
	}
	return nGot;
}
