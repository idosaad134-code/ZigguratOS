/* Ziggurat Script: values, shared by the language itself (zs.c) and its built-in functions (zsapi.c). */
#pragma once
#include "z16.h"

enum { T_NIL, T_INT, T_FLOAT, T_STR, T_LIST, T_MAP, T_FUNC };
typedef struct Value Value;
typedef struct { int rc, len, cap; char s[]; } Str;
typedef struct { int rc, n, cap; Value *v; } List;
typedef struct Pair Pair;
typedef struct { int rc, n, cap, nh; Pair *p; int *h; } Map;
struct Value { int t; union { long long i; double f; Str *s; List *l; Map *m; }; };
struct Pair { Str *k; Value v; };

#define INTV(x) ((Value){ .t = T_INT, .i = (x) })
#define FLOATV(x) ((Value){ .t = T_FLOAT, .f = (x) })
#define NILV ((Value){ .t = T_NIL })

void zs_fail(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));
void zs_free(Value v);
static inline Value keep(Value v) { if (v.t >= T_STR && v.t <= T_MAP) ++*(int *)v.s; return v; }
static inline void drop(Value v) { if (v.t >= T_STR && v.t <= T_MAP && --*(int *)v.s == 0) zs_free(v); }
Value str_n(const char *s, int n);
Value str_v(const char *s);
Value list_new(void);
void list_add(Value l, Value v);                /* takes over v */
Value map_new(void);
void map_set(Value m, const char *k, Value v);  /* takes over v */
Value *map_get(Value m, const char *k);
Value to_text(Value v);                         /* new string */
int truth(Value v);
double num(Value v, const char *what);
long long whole(Value v, const char *what);
const char *textof(Value v, const char *what);
Value call_value(Value f, Value *a, int n);

typedef Value (*Fn)(Value *a, int n);
typedef struct { const char *name; Fn f; int min, max; const char *how; } Builtin;
extern const Builtin zs_api[];                  /* graphics, sound, keyboard, desktop; ends with a NULL name */
void zs_flush(void);
void zs_close(void);
void zs_finish(void);                           /* the program is over: leaves its window open until it is closed */
extern int zs_argc;
extern char **zs_argv;
