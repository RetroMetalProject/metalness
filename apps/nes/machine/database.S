/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 David Crespo Tascón */
/* Nestopia's games database (1 MB) in the kernel: machine/NstDatabase.xml, unpacked by the Makefile from third_party/nestopia/NstDatabase.xml.xz */
	.section .rodata
	.balign 16
	.globl nst_database, nst_database_end
nst_database:
	.incbin "machine/NstDatabase.xml"
nst_database_end:
#ifdef __ELF__
	.section .note.GNU-stack,"",%progbits
#endif
