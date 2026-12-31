OUT ?= tabletfs
$(OUT): tabletfs.c
	gcc -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 $(or $(CFLAGS),-O2 -Wall -Wextra) $(shell pkg-config --cflags fuse3) -o $@ $< $(shell pkg-config --libs fuse3) -lpthread
