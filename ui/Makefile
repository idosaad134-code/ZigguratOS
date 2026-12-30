OUT ?= zigui
SRC = main.c z16.c bar.c menu.c calc.c snake.c wifi.c sound.c wall.c
CFLAGS ?= -O2 -g -Wall -Wextra -Wno-format-truncation -Wno-stringop-truncation
$(OUT): $(SRC) z16.h font.h icons.h
	gcc -D_GNU_SOURCE $(CFLAGS) -o $@ $(SRC) -lX11 -lXext -lXrandr -lpthread -lm
font.h icons.h: mkfont.py ../art/pixelkit.py
	python3 mkfont.py
