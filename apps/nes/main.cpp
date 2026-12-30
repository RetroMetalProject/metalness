// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// nes: MetalNess, the NES and Famicom through Nestopia's core, on components/emu_platform.
// The machine is machine/nes.cpp.
#include <circle/startup.h>

#include "emu_platform.h"

extern "C" const emu_machine_t NES_MACHINE;

int main (void)
{
	if (emu_platform_run (&NES_MACHINE) == 1)
	{
		reboot ();
		return EXIT_REBOOT;
	}
	halt ();
	return EXIT_HALT;
}
