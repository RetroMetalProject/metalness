# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 David Crespo Tascón
#
# nes (METALNESS, the NES and Famicom): build with `tools/rpi build nes`. A standard-library kernel
# on components/emu_platform: Nestopia (third_party/nestopia, unchanged) and our glue (machine/nes.cpp). It uses the
# C++ library's exceptions and streams. host/ runs the same machine on the PC.

COMPONENTS = rmlink rmfiles rmsettings rmapps rmui rmlook rmbrowse rminput rminputui rmvideo rmsound rmnet rmnetui emu_platform filecmd rmboot \
	     rmhttps rmunzip rmcatalog

include ../../mk/circle-stdlib.mk

NST	= third_party/nestopia/source/core
NSTOBJS	= machine/nes.o $(patsubst %.cpp,%.o,$(sort $(wildcard $(NST)/*.cpp $(NST)/api/*.cpp $(NST)/board/*.cpp $(NST)/input/*.cpp $(NST)/vssystem/*.cpp)))

OBJS	= main.o machine/database.o $(NSTOBJS) \
	  emu_kernel.o rmfan.o rmsplash.o rmsplashdraw.o emu_screens.o emu_states.o rmui.o rmlink.o rmsettings.o rmclock.o rmnet.o udpconnection.o rmnetui.o rmnetui_pi.o rmfileserver.o qrcodegen.o rmfiles.o rmapps.o rminput.o rmpadmap.o rmvideo.o \
	  rmsound.o usbdevicefactory.o usbgamepadxboxone.o \
	  emu_outer.o rminputui.o rminputui_pi.o emu_card.o emu_files.o rmlook.o rmlookvideo.o rmbrowse.o rmimage.o rmimagedevice.o fm.o fmscreen.o fmkeys.o fmhost.o machine/nes_outer.o \
	  emu_catfiles.o rmcatalog.o rmhttps.o rmunzip.o dnsclient.o tcpconnection.o	# the disks' BIOS from the catalog

C_STANDARD = -std=gnu17

EXTRAINCLUDE += -Imachine -I$(RASPMETAL)/components/emu_platform/compat
$(NSTOBJS) $(NSTOBJS:.o=.d): CPPFLAGS += -O3 -w -std=gnu++14 -DNDEBUG -DNST_NO_ZLIB -Ithird_party/nestopia

# rmnet (the cable or Wi-Fi, as the launcher) and NETWORK (rmnetui), the Wi-Fi libraries before
# circle-stdlib's own list; the DHCP fix (patches/circle/0002) through udpconnection.o
DEFINE	+= -DEMU_RMNET -DEMU_CATALOG_FILES	# the disks' BIOS from the catalog
EXTRALIBS = $(CIRCLEHOME)/addon/wlan/hostap/wpa_supplicant/libwpa_supplicant.a $(CIRCLEHOME)/addon/wlan/libwlan.a \
	    $(CIRCLEHOME)/lib/sound/libsound.a

EXTRACLEAN = machine/*.o machine/*.d machine/NstDatabase.xml $(NST)/*.o $(NST)/*.d $(NST)/*/*.o $(NST)/*/*.d

include $(CIRCLEHOME)/Rules.mk
include ../../mk/mbedtls.mk
include ../../mk/circle-stdlib-end.mk

-include $(DEPS)

# Nestopia's games database, 1 MB unpacked
machine/NstDatabase.xml: third_party/nestopia/NstDatabase.xml.xz
	python3 -c "import lzma,sys; open(sys.argv[2],'wb').write(lzma.open(sys.argv[1]).read())" $< $@
machine/database.o machine/database.d: machine/NstDatabase.xml
