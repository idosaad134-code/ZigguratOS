OUT ?= zigui
SRC = $(wildcard *.c)
OBJ = $(SRC:%.c=$(OUT).o/%.o)
CFLAGS ?= -O2 -g -Wall -Wextra
WARN = -Wno-format-truncation -Wno-stringop-truncation -Wno-missing-field-initializers -Wno-misleading-indentation -Wno-dangling-pointer
INC = $(shell pkg-config --cflags dbus-1 imlib2)
LIBS = -lX11 -lXext -lXrandr -lXss -lXtst -lxkbcommon -lImlib2 -ldbus-1 -lpam -lpthread -lm
$(OUT): $(OBJ)
	gcc $(CFLAGS) -o $@ $(OBJ) $(LIBS) $(LDEXTRA)
$(OUT).o/%.o: %.c z16.h bidi.h font.h icons.h themes.h
	@mkdir -p $(OUT).o
	gcc -c -D_GNU_SOURCE $(CFLAGS) $(WARN) $(INC) -o $@ $<
font.h icons.h themes.h &: mkfont.py ../art/pixelkit.py ../art/icons2.py ../art/uruk.py ../theme/palettes.py
	python3 mkfont.py
