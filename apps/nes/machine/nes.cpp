// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
/*
 * MetalNess: the NES and Famicom for components/emu_platform through Nestopia's core (third_party/nestopia, unchanged),
 * called by its own API, not libretro's. It draws straight into the platform's 32-bit frame; its sound is mono at 48 kHz.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sstream>
#include <string>
#include "palettes.h"		// the six palettes (retro-go's nofrendo's file)
#include "source/core/api/NstApiEmulator.hpp"
#include "source/core/api/NstApiVideo.hpp"
#include "source/core/api/NstApiSound.hpp"
#include "source/core/api/NstApiInput.hpp"
#include "source/core/api/NstApiMachine.hpp"
#include "source/core/api/NstApiUser.hpp"
#include "source/core/api/NstApiCartridge.hpp"
#include "source/core/api/NstApiFds.hpp"
#include "esp_log.h"
#include "emu_platform.h"

using namespace Nes;

extern "C" const struct emu_outer nes_outer;		// nes_outer.c
extern "C" const struct emu_ui emu_outer_ui;
extern "C" const char nst_database[], nst_database_end[];

static const char TAG[] = "nes";
#define RATE 48000
#define PALETTE_PVM 4		// the fifth, the default

static Api::Emulator s_Emulator;
static Api::Video::Output s_Video;
static Api::Sound::Output s_Sound;
static Api::Input::Controllers s_Input;
static int16_t s_Samples[RATE / 50 + 16];
static int s_nSamples;
static bool s_bLoaded, s_bPal, s_bDatabase, s_bDisk;
static char s_Error[64];
static uint8_t s_Pads[2];
static void *s_pBattery;
static unsigned long s_nBattery;
static int s_nPalette = PALETTE_PVM;

static bool NST_CALLBACK PadCallback (void *, Core::Input::Controllers::Pad &rPad, unsigned nPort)
{
	rPad.buttons = nPort < 2 ? s_Pads[nPort] : 0;		// EMU_PAD_* are its bits: A, B, Select, Start, up, down, left, right
	return true;
}

// The battery's RAM: where it is, for the platform, which reads and writes the .sav
static void NST_CALLBACK FileCallback (void *, Api::User::File &rFile)
{
	switch (rFile.GetAction ())
	{
	case Api::User::File::LOAD_BATTERY:
	case Api::User::File::LOAD_EEPROM:
	case Api::User::File::LOAD_FDS:			// the whole disk as the drive has it: a game saves by writing it
		rFile.GetRawStorage (s_pBattery, s_nBattery);
		break;
	default:
		break;
	}
}

static const char *PaletteLabel (int nValue)
{
	static const char *const Label[] = {"NOFRENDO", "COMPOSITE", "CLASSIC", "NTSC", "PVM", "SMOOTH"};
	return nValue >= 0 && nValue < 6 ? Label[nValue] : "?";
}

static const char *PaletteSet (int nValue)
{
	s_nPalette = nValue;
	Api::Video Video (s_Emulator);
	Video.GetPalette ().SetMode (Api::Video::Palette::MODE_CUSTOM);
	Video.GetPalette ().SetCustom ((const unsigned char (*)[3]) nes_palettes[nValue], Api::Video::Palette::STD_PALETTE);
	return 0;
}

static bool European (const char *pName)
{
	return strstr (pName, "(E)") || strstr (pName, "(Europe)") || strstr (pName, "(A)") || strstr (pName, "(Australia)");
}

/* ---------------------------------------------------------------- the Famicom Disk System */

// Its BIOS, the user's: NES/disksys.rom, 8 KB (on the PC, NES_BIOS). Read once: it stays with the emulator
static bool LoadBIOS (void)
{
	Api::Fds Fds (s_Emulator);
	if (Fds.HasBIOS ())
	{
		return true;
	}
	const char *pPath = getenv ("NES_BIOS");
	FILE *pFile = fopen (pPath != 0 ? pPath : "/NES/disksys.rom", "rb");
	if (pFile == 0)
	{
		return false;
	}
	char Buffer[8192];
	const size_t n = fread (Buffer, 1, sizeof Buffer, pFile);
	fclose (pFile);
	std::istringstream In (std::string (Buffer, n), std::ios::in | std::ios::binary);
	return n == sizeof Buffer && NES_SUCCEEDED (Fds.SetBIOS (&In));
}

// no BIOS on the card: the catalog's file is fetched (emu_platform, once a boot)
static const char *FilesWanted (void)
{
	FILE *pFile = fopen ("/NES/disksys.rom", "rb");
	if (pFile == 0)
	{
		return "DOWNLOADING THE BIOS";
	}
	fclose (pFile);
	return 0;
}

static int Sides (int *pNow)
{
	if (!s_bLoaded || !s_bDisk)
	{
		return 0;
	}
	Api::Fds Fds (s_Emulator);
	const int nDisk = Fds.GetCurrentDisk ();
	*pNow = nDisk < 0 ? 0 : nDisk * 2 + Fds.GetCurrentDiskSide ();
	return (int) Fds.GetNumSides ();
}

static const char *SideLabel (int nSide)
{
	static char Label[24];
	int nNow;
	if (Sides (&nNow) > 2)
	{
		snprintf (Label, sizeof Label, "DISK %d SIDE %c", nSide / 2 + 1, 'A' + nSide % 2);
	}
	else
	{
		snprintf (Label, sizeof Label, "SIDE %c", 'A' + nSide % 2);
	}
	return Label;
}

// Nestopia takes the one in out and puts this in 3 s later, as a hand would
static bool InsertSide (int nSide)
{
	if (NES_FAILED (Api::Fds (s_Emulator).InsertDisk (nSide / 2, nSide % 2)))
	{
		return false;
	}
	emu_toast ("DISK", SideLabel (nSide));
	return true;
}

// A pad's LB or RB, the keyboard's F9: the next side
static void SideKeys (void)
{
	static bool s_bHeld;
	uint8_t Held[32], Pressed[32];
	emu_key_usages (Held, Pressed);
	bool bPad = false;
	emu_analog_t Pad;
	for (int i = 0; i < 2; i++)
	{
		bPad |= emu_pad_analog (i, &Pad) && (Pad.buttons & (EMU_ANALOG_LB | EMU_ANALOG_RB)) != 0;
	}
	const bool bDown = bPad || ((Pressed[0x42 / 8] | Held[0x42 / 8]) & 1 << 0x42 % 8) != 0;	// F9's usage; the link's `hold` is Held alone
	if (bDown && !s_bHeld)
	{
		int nNow = 0;
		const int n = Sides (&nNow);
		if (n > 1)
		{
			InsertSide ((nNow + 1) % n);
		}
	}
	s_bHeld = bDown;
}

static const char *BatteryExt (void)
{
	return s_bDisk ? ".dsv" : ".sav";
}

/* ---------------------------------------------------------------- the machine */

static esp_err_t Load (const char *pName, uint8_t *pData, size_t nSize)
{
	s_Error[0] = 0;
	s_pBattery = 0;
	s_nBattery = 0;
	Api::Machine Machine (s_Emulator);
	Api::Input::Controllers::Pad::callback.Set (PadCallback, 0);
	Api::User::fileIoCallback.Set (FileCallback, 0);
	if (!s_bDatabase)					// once: it stays with the emulator
	{
		std::istringstream Xml (std::string (nst_database, nst_database_end));
		Api::Cartridge::Database Database (s_Emulator);
		Database.Load (Xml);
		Database.Enable (true);
		s_bDatabase = true;
	}

	s_bDisk = nSize > 16 && (memcmp (pData, "FDS\x1A", 4) == 0 || memcmp (pData, "\x01*NINTENDO-HVC*", 15) == 0);
	if (s_bDisk && !LoadBIOS ())
	{
		snprintf (s_Error, sizeof s_Error, "Disk games need the BIOS: put disksys.rom in NES/");
		return ESP_ERR_NOT_FOUND;
	}

	std::istringstream Rom (std::string ((const char *) pData, nSize), std::ios::in | std::ios::binary);
	const Result nResult = Machine.Load (Rom, European (pName) ? Api::Machine::FAVORED_NES_PAL : Api::Machine::FAVORED_NES_NTSC);
	if (NES_FAILED (nResult))
	{
		snprintf (s_Error, sizeof s_Error, nResult == RESULT_ERR_UNSUPPORTED_MAPPER ? "Not supported: this cartridge's mapper"
			  : nResult == RESULT_ERR_CORRUPT_FILE ? "This game's file is incomplete" : "Not a game for this machine (%d)", (int) nResult);
		ESP_LOGE (TAG, "%s: %d", pName, (int) nResult);
		return ESP_ERR_NOT_SUPPORTED;
	}

	Machine.SetMode (Machine.GetDesiredMode ());
	s_bPal = Machine.GetMode () == Api::Machine::PAL;

	Api::Video::RenderState State;
	State.filter = Api::Video::RenderState::FILTER_NONE;
	State.width = 256;
	State.height = 240;
	State.bits.count = 32;
	State.bits.mask.r = 0xFF0000;
	State.bits.mask.g = 0x00FF00;
	State.bits.mask.b = 0x0000FF;
	Api::Video (s_Emulator).SetRenderState (State);
	PaletteSet (s_nPalette);

	Api::Sound Sound (s_Emulator);
	Sound.SetSampleRate (RATE);

	Api::Input Input (s_Emulator);
	Input.AutoSelectControllers ();
	Input.ConnectController (0, Api::Input::PAD1);
	Input.ConnectController (1, Api::Input::PAD2);

	Machine.Power (true);
	if (s_bDisk)
	{
		Api::Fds (s_Emulator).InsertDisk (0, 0);
	}
	s_bLoaded = true;
	s_nSamples = 0;
	ESP_LOGI (TAG, "%s: %s, battery %lu", pName, s_bPal ? "PAL" : "NTSC", s_nBattery);
	return ESP_OK;
}

static const char *LoadError (void)
{
	return s_Error[0] ? s_Error : 0;
}

static void Unload (void)
{
	Api::Machine Machine (s_Emulator);
	Machine.Power (false);
	Machine.Unload ();
	s_bLoaded = s_bDisk = false;
	s_pBattery = 0;
	s_nBattery = 0;
}

static bool Pal (void)
{
	return s_bLoaded && s_bPal;
}

static int Mapper (void)
{
	if (!s_bLoaded)
	{
		return -1;
	}
	const Api::Cartridge::Profile *pProfile = Api::Cartridge (s_Emulator).GetProfile ();
	return pProfile != 0 ? (int) pProfile->board.mapper : -1;
}

static void PixelShape (int, int *pNum, int *pDen)
{
	*pNum = 8;
	*pDen = 7;
}

static int ScreenWidth (void)
{
	return 256;
}

static void Frame (const uint8_t Pads[EMU_PADS])
{
	s_Pads[0] = Pads[0];
	s_Pads[1] = Pads[1];
	if (s_bDisk)
	{
		SideKeys ();
	}
	s_Video.pixels = emu_framebuffer ();
	s_Video.pitch = EMU_SCREEN_W * 4;
	s_Sound.samples[0] = s_Samples;
	s_Sound.length[0] = s_bPal ? RATE / 50 : RATE / 60;	// at most; it says how many it made (798 or 799)
	s_Sound.samples[1] = 0;
	s_Sound.length[1] = 0;
	s_Emulator.Execute (emu_frame_shown () ? &s_Video : 0, &s_Sound, &s_Input);
	s_nSamples = (int) s_Sound.length[0];
}

static const int16_t *Samples (int *pCount)
{
	*pCount = s_nSamples;
	return s_Samples;
}

static void Reset (void)
{
	Api::Machine (s_Emulator).Reset (false);
}

static uint8_t *Battery (size_t *pLen)
{
	*pLen = s_bLoaded ? s_nBattery : 0;
	return *pLen != 0 ? (uint8_t *) s_pBattery : 0;
}

static int StateSave (const char *pPath)
{
	std::ostringstream Out (std::ios::out | std::ios::binary);
	if (NES_FAILED (Api::Machine (s_Emulator).SaveState (Out, Api::Machine::NO_COMPRESSION)))
	{
		return -1;
	}
	const std::string Data = Out.str ();
	FILE *pFile = fopen (pPath, "wb");
	if (pFile == 0)
	{
		return -1;
	}
	const bool bOK = fwrite (Data.data (), 1, Data.size (), pFile) == Data.size ();
	return fclose (pFile) == 0 && bOK ? 0 : -1;
}

static int StateLoad (const char *pPath)
{
	FILE *pFile = fopen (pPath, "rb");
	if (pFile == 0)
	{
		return -1;
	}
	std::string Data;
	char Buffer[4096];
	size_t n;
	while ((n = fread (Buffer, 1, sizeof Buffer, pFile)) > 0)
	{
		Data.append (Buffer, n);
	}
	fclose (pFile);
	std::istringstream In (Data, std::ios::in | std::ios::binary);
	return NES_FAILED (Api::Machine (s_Emulator).LoadState (In)) ? -1 : 0;
}

// "-" a cartridge; "2/2" the side in and how many
static const char *SideNow (void)
{
	static char Text[12];
	int nNow = 0;
	const int n = Sides (&nNow);
	if (n == 0)
	{
		return "-";
	}
	snprintf (Text, sizeof Text, "%d/%d", nNow + 1, n);
	return Text;
}

static void Stat (char *pOut, size_t n)
{
	snprintf (pOut, n, "nes_mapper %d nes_pal %d nes_battery %lu nes_side %s nes_pads 0x%02x,0x%02x", Mapper (), Pal () ? 1 : 0,
		  s_nBattery, SideNow (), s_Pads[0], s_Pads[1]);
}

static const char *PaletteLabelOne (int)	{ return "NES"; }
static cvbsfb_yuv_t Colour (uint8_t, int)	{ return {0, 0, 0}; }
static uint32_t ColourRGB (uint8_t, int)	{ return 0; }		// (rgb32: not asked for the game)

static const char *const s_Exts[] = {".nes", ".fds", 0};

static emu_machine_t Make (void)
{
	emu_machine_t M;
	memset (&M, 0, sizeof M);
	M.id = "nes";
	M.title = "NES";
	M.dir = "NES";
	M.exts = s_Exts;
	M.ui = &emu_outer_ui;
	M.outer = &nes_outer;
	M.pitch = EMU_SCREEN_W * 4;
	M.palettes = 1;
	M.palette_label = PaletteLabelOne;
	M.color = Colour;
	M.color_rgb = ColourRGB;
	M.load = Load;
	M.load_error = LoadError;
	M.unload = Unload;
	M.pal = Pal;
	M.mapper = Mapper;
	M.frame = Frame;
	M.screen_width = ScreenWidth;
	M.samples = Samples;
	M.reset = Reset;
	M.battery = Battery;
	M.battery_ext = BatteryExt;
	M.discs = Sides;
	M.insert_disc = InsertSide;
	M.disc_title = "DISK";
	M.disc_label = SideLabel;
	M.files_wanted = FilesWanted;
	M.files_done = "BIOS downloaded";
	M.state_save = StateSave;
	M.state_load = StateLoad;
	M.stat = Stat;
	M.setting = "PALETTE";
	M.settings = 6;
	M.default_setting = PALETTE_PVM;
	M.setting_label = PaletteLabel;
	M.setting_set = PaletteSet;
	M.rgb32 = true;
	M.pixel_shape = PixelShape;
	return M;
}

extern "C" const emu_machine_t NES_MACHINE = Make ();
