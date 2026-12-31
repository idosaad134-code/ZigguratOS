/* One small program holding the whole desktop: zigui <part> */
#include "z16.h"

#define PARTS X(bar) X(menu) X(apps) X(power) X(calc) X(snake) X(wifi) X(sound) X(desk) X(conf) \
    X(scribe) X(nisaba) X(pigment) X(seer) X(lyre) X(utu) X(seal) X(studio) X(zs) X(ur) \
    X(watch) X(control) X(enki) X(market) X(caravan) X(ark) X(welcome) X(keep) \
    X(notes) X(say) X(saver) X(lock) X(login) X(bye) X(oops) X(ram)
#define X(n) int n##_main(int, char **);
PARTS
#undef X

int main(int argc, char **argv) {
    static const struct { const char *name; int (*run)(int, char **); } parts[] = {
#define X(n) { #n, n##_main },
        PARTS
#undef X
    };
    const char *me = strrchr(argv[0], '/');
    me = me ? me + 1 : argv[0];
    if (!strcmp(me, "zs")) return zs_main(argc, argv);
    for (unsigned i = 0; argc > 1 && i < sizeof parts / sizeof *parts; i++)
        if (!strcmp(argv[1], parts[i].name)) return parts[i].run(argc - 1, argv + 1);
    fprintf(stderr, "usage: zigui <part>\nparts:");
    for (unsigned i = 0; i < sizeof parts / sizeof *parts; i++) fprintf(stderr, " %s", parts[i].name);
    fprintf(stderr, "\n");
    return 2;
}
