# Compilacion para PlayStation 2 (ps2sdk) - Angry Birds Rio. Se usa dentro de la imagen ps2dev/ps2dev.
EE_BIN = angrybirds.elf
GSKIT ?= $(PS2DEV)/gsKit
BOX2D = third_party/box2d
B2_SRC = $(wildcard $(BOX2D)/src/collision/*.cpp) $(wildcard $(BOX2D)/src/common/*.cpp) $(wildcard $(BOX2D)/src/dynamics/*.cpp) $(wildcard $(BOX2D)/src/rope/*.cpp)
B2_OBJS = $(B2_SRC:.cpp=.o)
EE_OBJS = ps2_main.o game.o ab_atlas.o ab_font.o ab_back.o ab_mid.o ab_front.o ab_title.o ab_levels.o ab_bg.o usbd_irx.o ps2mouse_irx.o ps2kbd_irx.o $(B2_OBJS)
EE_INCS += -I$(GSKIT)/include -I$(BOX2D)/include -I$(BOX2D)/src -I.
EE_LDFLAGS += -L$(GSKIT)/lib
EE_CFLAGS += -O2
EE_CXXFLAGS += -O2 -fno-exceptions -fno-rtti -std=gnu++11 -Wno-psabi
EE_LIBS += -lgskit -ldmakit -lpad -lmc -lmouse -lkbd -lm -lstdc++

all: $(EE_BIN)

# imagenes: archivos binarios que se incrustan en el programa
%.c: %.raw
	$(PS2SDK)/bin/bin2c $< $@ $*

# modulos del procesador de entrada/salida (USB, mouse y teclado), tomados del ps2sdk
usbd_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/usbd.irx $@ usbd_irx
ps2mouse_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/ps2mouse.irx $@ ps2mouse_irx
ps2kbd_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/ps2kbd.irx $@ ps2kbd_irx

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
