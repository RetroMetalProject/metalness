/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 David Crespo Tascón */
/*
 * MetalNess's outer screen (emu_outer.h). Its keys as the guide's CONTROLS.
 */
#include "emu_outer.h"
#include "../version.h"

static const char *const s_Exts[] = {".nes", ".fds", 0};

static const emu_control_t s_Keyboard[] = {
	{"Arrows, W A S D", "the d-pad"}, {"Z, C, N", "A (INVERT)"}, {"X, V, M", "B (INVERT)"}, {"Tab, Space", "SELECT"},
	{"Enter", "START"}, {"F9", "the disk's other side"}, {"Esc, F12", "this menu"}, {"Esc held 2 s", "the launcher"}, {"F11", "the OSD"}, {0, 0}};
static const emu_control_t s_Pads[] = {
	{"D-pad, left stick", "the d-pad"}, {"South, West", "A (INVERT)"}, {"East, North", "B (INVERT)"}, {"Select", "SELECT"},
	{"Start", "START"}, {"LB, RB", "the disk's other side"}, {"Home", "this menu"}, {"Select + Start held", "the launcher"}, {0, 0}};
static const emu_control_t s_Boot[] = {{"C, H, A", "composite, HDMI, auto"}, {0, 0}};
static const emu_controls_page_t s_Controls[] = {{"KEYBOARD", s_Keyboard}, {"PADS", s_Pads}, {"AT BOOT (TAP)", s_Boot}};

const emu_outer_t nes_outer = {
	"METALNESS",
	{RMLOOK_DECO_VERTICAL, 3, {RMLOOK_RGB (0xA8, 0x1C, 0x2E), RMLOOK_RGB (0xF0, 0xE6, 0xD0), RMLOOK_RGB (0xC8, 0xA4, 0x50)}},	/* the Famicom's maroon, cream and gold */
	1, {{"GAMES", s_Exts, "NES", "No games here."}},
	{"An NES and Famicom emulator for the Raspberry Pi",
	 "Built on Circle (Rene Stange) and circle-stdlib (Stephan M\xFChlstrasser); Nestopia (Martin Freij, "
	 "the Nestopia UE contributors, Rupert Carmichael).",
	 "Put your games in the NES/ folder. Disk games need disksys.rom there: with a network it downloads by itself. NES and Famicom are Nintendo's; not affiliated with Nintendo.", 0},
	3, s_Controls,
	"MetalNess", METALNESS_VERSION, "https://github.com/RetroMetalProject/metalness", 0, ".ns", 0, "metalness"}	/* .ns1: Nestopia's states; .st1 is the ESP32 version's nofrendo's */;
