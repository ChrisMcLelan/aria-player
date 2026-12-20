CC      ?= cc
CXX     ?= g++
HARDEN   := -fstack-protector-strong -D_FORTIFY_SOURCE=2 -fPIE
LDFLAGS  ?= -pie -Wl,-z,relro,-z,now
CFLAGS  ?= -O2 -Wall -Wextra -std=c11 $(HARDEN)
CXXFLAGS ?= -O2 -Wall -Wextra -std=c++17 $(HARDEN)
GTK_CFLAGS := $(shell pkg-config --cflags gtk+-3.0)
GTK_LIBS   := $(shell pkg-config --libs gtk+-3.0)
X11_LIBS   := $(shell pkg-config --libs x11)
VIS_CFLAGS := $(shell pkg-config --cflags sdl2 libprojectM libpulse-simple gl) -I/usr/include/libprojectM
VIS_LIBS   := $(shell pkg-config --libs sdl2 libprojectM libpulse-simple gl)

BIN := aria-player
VIS := visualizador_milkdrop

all: $(BIN) $(VIS)

$(BIN): src/main.c src/moderno.c src/moderno.h
	$(CC) $(CFLAGS) $(GTK_CFLAGS) -o $@ src/main.c src/moderno.c $(LDFLAGS) $(GTK_LIBS) $(X11_LIBS) -ldl -lm

$(VIS): src/visualizador.cpp
	$(CXX) $(CXXFLAGS) $(VIS_CFLAGS) -o $@ $< $(LDFLAGS) $(VIS_LIBS)

clean:
	rm -f $(BIN) $(VIS)

.PHONY: all clean
