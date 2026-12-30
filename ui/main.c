/* One small program holding the whole desktop: zigui <part> */
#include "z16.h"

int bar_main(int, char **), menu_main(int, char **), apps_main(int, char **), power_main(int, char **), calc_main(int, char **),
    snake_main(int, char **), wifi_main(int, char **), sound_main(int, char **), wall_main(int, char **);

int main(int argc, char **argv) {
    static const struct { const char *name; int (*run)(int, char **); } parts[] = {
        { "bar", bar_main }, { "menu", menu_main }, { "apps", apps_main }, { "power", power_main }, { "calc", calc_main },
        { "snake", snake_main }, { "wifi", wifi_main }, { "sound", sound_main }, { "wall", wall_main } };
    for (unsigned i = 0; argc > 1 && i < sizeof parts / sizeof *parts; i++)
        if (!strcmp(argv[1], parts[i].name)) return parts[i].run(argc - 1, argv + 1);
    fprintf(stderr, "usage: zigui bar|menu|apps|power|calc|snake|wifi|sound|wall\n");
    return 2;
}
