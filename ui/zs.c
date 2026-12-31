/* Ziggurat Script: reads a program, turns it into a tree and walks it.   zs hello.zs
 * The language is described in docs/ZIGGURAT-SCRIPT.md */
#include "zs.h"
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------- values */
static int at_line;                             /* where the program is right now; imported files count from 1 << 20 */
static char *imported[256];
static int nimported, file_no;
static jmp_buf *catcher;
static char message[800];
int zs_argc;
char **zs_argv;

void zs_fail(const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vsnprintf(message, sizeof message, fmt, a);
    va_end(a);
    longjmp(*catcher, 1);
}

static void *mem(size_t n) { void *p = malloc(n ? n : 1); if (!p) zs_fail("out of memory"); return p; }

Value str_n(const char *s, int n) {
    Str *q = mem(sizeof *q + n + 1);
    q->rc = 1;
    q->len = q->cap = n;
    if (s) memcpy(q->s, s, n);
    q->s[n] = 0;
    return (Value){ .t = T_STR, .s = q };
}
Value str_v(const char *s) { return str_n(s, strlen(s)); }

Value list_new(void) { List *l = calloc(1, sizeof *l); l->rc = 1; return (Value){ .t = T_LIST, .l = l }; }
void list_add(Value v, Value x) {
    List *l = v.l;
    if (l->n == l->cap) { l->cap = l->cap * 2 + 8; l->v = realloc(l->v, sizeof(Value) * l->cap); if (!l->v) zs_fail("out of memory"); }
    l->v[l->n++] = x;
}

Value map_new(void) { Map *m = calloc(1, sizeof *m); m->rc = 1; return (Value){ .t = T_MAP, .m = m }; }
static unsigned hash(const char *s) { unsigned h = 2166136261u; while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return h; }
static void map_index(Map *m) {
    free(m->h);
    m->nh = 16;
    while (m->nh < m->cap * 2) m->nh *= 2;
    m->h = mem(sizeof(int) * m->nh);
    for (int i = 0; i < m->nh; i++) m->h[i] = -1;
    for (int i = 0; i < m->n; i++) { unsigned k = hash(m->p[i].k->s); while (m->h[k & (m->nh - 1)] >= 0) k++; m->h[k & (m->nh - 1)] = i; }
}
static int map_find(Map *m, const char *k) {
    if (!m->nh) return -1;
    for (unsigned h = hash(k);; h++) {
        int i = m->h[h & (m->nh - 1)];
        if (i < 0) return -1;
        if (!strcmp(m->p[i].k->s, k)) return i;
    }
}
Value *map_get(Value m, const char *k) { int i = map_find(m.m, k); return i < 0 ? NULL : &m.m->p[i].v; }
void map_set(Value v, const char *k, Value x) {
    Map *m = v.m;
    int i = map_find(m, k);
    if (i >= 0) { drop(m->p[i].v); m->p[i].v = x; return; }
    if (m->n == m->cap) { m->cap = m->cap * 2 + 8; m->p = realloc(m->p, sizeof(Pair) * m->cap); }
    m->p[m->n].k = str_v(k).s;
    m->p[m->n++].v = x;
    if (m->cap * 2 > m->nh) map_index(m);
    else { unsigned h = hash(k); while (m->h[h & (m->nh - 1)] >= 0) h++; m->h[h & (m->nh - 1)] = m->n - 1; }
}
static void map_cut(Map *m, int i) {
    drop((Value){ .t = T_STR, .s = m->p[i].k });
    drop(m->p[i].v);
    memmove(m->p + i, m->p + i + 1, sizeof(Pair) * (--m->n - i));
    map_index(m);
}

void zs_free(Value v) {
    if (v.t == T_LIST) { for (int i = 0; i < v.l->n; i++) drop(v.l->v[i]); free(v.l->v); free(v.l); }
    else if (v.t == T_MAP) { for (int i = 0; i < v.m->n; i++) { drop((Value){ .t = T_STR, .s = v.m->p[i].k }); drop(v.m->p[i].v); } free(v.m->p); free(v.m->h); free(v.m); }
    else free(v.s);
}

static const char *kind(int t) { static const char *const n[] = { "NIL", "INT", "FLOAT", "STR", "LIST", "MAP", "FUNC" }; return n[t]; }
int truth(Value v) { return v.t == T_INT ? v.i != 0 : v.t == T_FLOAT ? v.f != 0 : v.t == T_STR ? v.s->len > 0 : v.t == T_LIST ? v.l->n > 0 : v.t == T_MAP ? v.m->n > 0 : v.t == T_FUNC; }
double num(Value v, const char *w) { if (v.t == T_INT) return v.i; if (v.t == T_FLOAT) return v.f; zs_fail("%s has to be a number, not %s", w, kind(v.t)); }
long long whole(Value v, const char *w) { if (v.t == T_INT) return v.i; if (v.t == T_FLOAT) return isfinite(v.f) ? (long long)v.f : 0; zs_fail("%s has to be a number, not %s", w, kind(v.t)); }
const char *textof(Value v, const char *w) { if (v.t == T_STR) return v.s->s; zs_fail("%s has to be text, not %s", w, kind(v.t)); }

/* growing text */
typedef struct { char *s; int n, cap; } Buf;
static void put_n(Buf *b, const char *s, int n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n) * 2 + 64; b->s = realloc(b->s, b->cap); if (!b->s) zs_fail("out of memory"); }
    memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = 0;
}
static void put_s(Buf *b, const char *s) { put_n(b, s, strlen(s)); }

static const char *func_name(int i);
static void show(Buf *b, Value v, int inside, int deep) {
    char t[64];
    if (deep > 40) { put_s(b, "..."); return; }
    switch (v.t) {
    case T_NIL: put_s(b, "NIL"); break;
    case T_INT: snprintf(t, sizeof t, "%lld", v.i); put_s(b, t); break;
    case T_FLOAT:
        snprintf(t, sizeof t, "%.14g", v.f);
        if (isfinite(v.f) && !strpbrk(t, ".e")) strcat(t, ".0");
        put_s(b, t);
        break;
    case T_STR:
        if (!inside) { put_n(b, v.s->s, v.s->len); break; }
        put_s(b, "\"");
        for (int i = 0; i < v.s->len; i++) { char c = v.s->s[i]; if (c == '\n') put_s(b, "\\n"); else if (c == '"') put_s(b, "\\\""); else put_n(b, &c, 1); }
        put_s(b, "\"");
        break;
    case T_LIST:
        put_s(b, "[");
        for (int i = 0; i < v.l->n; i++) { if (i) put_s(b, ", "); show(b, v.l->v[i], 1, deep + 1); }
        put_s(b, "]");
        break;
    case T_MAP:
        put_s(b, "{");
        for (int i = 0; i < v.m->n; i++) { if (i) put_s(b, ", "); put_s(b, v.m->p[i].k->s); put_s(b, ": "); show(b, v.m->p[i].v, 1, deep + 1); }
        put_s(b, "}");
        break;
    case T_FUNC: put_s(b, "FUNC "); put_s(b, func_name(v.i)); break;
    }
}
Value to_text(Value v) {
    if (v.t == T_STR) return keep(v);
    Buf b = { 0 };
    show(&b, v, 0, 0);
    Value r = str_n(b.s, b.n);
    free(b.s);
    return r;
}

/* ------------------------------------------------------------- reading the program */
enum { K_END, K_NUM, K_STR, K_NAME, K_KEY, K_OP };
typedef struct { int k, line, op; Value v; char *s; } Tok;
static const char *const keys[] = { "PRINT", "IF", "ELSE", "WHILE", "FOR", "IN", "TO", "STEP", "REPEAT", "FUNC", "RETURN", "BREAK", "CONTINUE", "INT", "FLOAT", "STR", "LIST", "MAP",
    "VAR", "TRUE", "FALSE", "NIL", "AND", "OR", "NOT", "IMPORT", "TRY", "CATCH", NULL };
enum { PRINT, IF, ELSE, WHILE, FOR, IN, TO, STEP, REPEAT, FUNC, RETURN, BREAK, CONTINUE, KINT, KFLOAT, KSTR, KLIST, KMAP, VAR, KTRUE, KFALSE, KNIL, AND, OR, NOT, IMPORT, TRY, CATCH };
static const char *const ops[] = { "<<=", ">>=", "...", "==", "!=", "<=", ">=", "&&", "||", "<<", ">>", "++", "--", "+=", "-=", "*=", "/=", "%=", "+", "-", "*", "/", "%", "^", "<", ">", "=", "!",
    "(", ")", "[", "]", "{", "}", ",", ";", ":", ".", "&", "|", "~", "?", NULL };
enum { O_SHLA, O_SHRA, O_DOTS, O_EQ, O_NE, O_LE, O_GE, O_AND, O_OR, O_SHL, O_SHR, O_INC, O_DEC, O_ADDA, O_SUBA, O_MULA, O_DIVA, O_MODA, O_ADD, O_SUB, O_MUL, O_DIV, O_MOD, O_POW, O_LT, O_GT, O_SET, O_NOT,
    O_LP, O_RP, O_LB, O_RB, O_LC, O_RC, O_COMMA, O_SEMI, O_COLON, O_DOT, O_BAND, O_BOR, O_BNOT, O_ASK };

static Tok *tok;
static int ntok, at;
static char *script_dir;

static void add_tok(Tok t) {
    if (ntok % 256 == 0) tok = realloc(tok, sizeof(Tok) * (ntok + 256));
    tok[ntok++] = t;
}

static void scan(const char *s) {
    ntok = 0;
    int line = 1 + (file_no << 20);
    if (s[0] == '#' && s[1] == '!') while (*s && *s != '\n') s++;
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') if (*s++ == '\n') line++;
        if (s[0] == '/' && s[1] == '/') { while (*s && *s != '\n') s++; continue; }
        if (s[0] == '/' && s[1] == '*') {
            int from = line;
            for (s += 2; *s && !(s[0] == '*' && s[1] == '/'); s++) if (*s == '\n') line++;
            if (!*s) { at_line = from; zs_fail("this /* comment never ends"); }
            s += 2;
            continue;
        }
        Tok t = { .line = line };
        at_line = line;
        if (!*s) { t.k = K_END; add_tok(t); return; }
        if (isdigit((unsigned char)*s) || (*s == '.' && isdigit((unsigned char)s[1]))) {
            char *e, *f;
            t.k = K_NUM;
            if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) t.v = INTV(strtoll(s, &e, 16));
            else if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) t.v = INTV(strtoll(s + 2, &e, 2));
            else {
                double d = strtod(s, &f);
                long long i = strtoll(s, &e, 10);
                if (f > e) { t.v = FLOATV(d); e = f; } else t.v = INTV(i);
            }
            if (isalpha((unsigned char)*e) || *e == '_') zs_fail("a name can't start with a number: %.12s", s);
            s = e;
        } else if (*s == '"' || *s == '\'') {
            char q = *s++;
            Buf b = { 0 };
            put_n(&b, "", 0);
            while (*s != q) {
                if (!*s || *s == '\n') zs_fail("this text is missing its closing %c", q);
                if (*s == '\\') {
                    static const char from[] = "ntre0\\\"'", to[] = "\n\t\r\033\0\\\"'";
                    const char *p = *++s ? strchr(from, *s) : NULL;
                    if (!p) zs_fail("there is no \\%c inside text", *s);
                    put_n(&b, &to[p - from], 1);
                    s++;
                } else put_n(&b, s++, 1);
            }
            s++;
            t.k = K_STR;
            t.v = str_n(b.s, b.n);
            free(b.s);
        } else if (isalpha((unsigned char)*s) || *s == '_' || (*s & 0x80)) {
            const char *e = s;
            while (isalnum((unsigned char)*e) || *e == '_' || (*e & 0x80)) e++;
            t.s = strndup(s, e - s);
            t.k = K_NAME;
            for (int i = 0; keys[i]; i++) if (!strcmp(keys[i], t.s)) { t.k = K_KEY; t.op = i; }
            s = e;
        } else {
            int i = 0;
            while (ops[i] && strncmp(s, ops[i], strlen(ops[i]))) i++;
            if (!ops[i]) zs_fail("I don't understand the character %.1s here", s);
            t.k = K_OP;
            t.op = i;
            s += strlen(ops[i]);
        }
        add_tok(t);
    }
}

/* ------------------------------------------------------------- the tree */
enum { N_CONST, N_LOCAL, N_GLOBAL, N_BIN, N_AND, N_OR, N_NOT, N_NEG, N_BNOT, N_INDEX, N_CALL, N_NATIVE, N_CALLV, N_LIST, N_MAP, N_COND, N_CAST,
    N_EXPR, N_PRINT, N_SET, N_IF, N_WHILE, N_FORC, N_FORTO, N_FORIN, N_REPEAT, N_BLOCK, N_RETURN, N_BREAK, N_CONT, N_TRY, N_STEPONE };
typedef struct Node Node;
struct Node { int op, line, x, slot, type, n; Value v; Node *a, *b, *c, *d, **l; const char *s; Fn f; };

typedef struct { char *name; int slot, type, made, depth, gone; } Name;     /* gone: its { } block has ended */
typedef struct { char *name; Name *vars; int nvars, nslots, nparam, need, line; Node *body, **def; int type[16]; } Func;
static Func *funcs;
static int nfuncs, cur = -1, loop_deep, depth;  /* cur: the function being read, -1 outside; depth: how many { } deep */
static Name *globals;
static int nglobals;
static Value *gval;
static signed char *gset;
static Node **calls;
static int ncalls;

static const char *func_name(int i) { return funcs[i].name; }
static int func_find(const char *s) { for (int i = 0; i < nfuncs; i++) if (!strcmp(funcs[i].name, s)) return i; return -1; }

static Node *node(int op) { Node *n = calloc(1, sizeof *n); n->op = op; n->line = tok[at].line; return n; }
static void grow(Node *p, Node *kid) { if (p->n % 8 == 0) p->l = realloc(p->l, sizeof(Node *) * (p->n + 8)); p->l[p->n++] = kid; }
static int is_op(int o) { return tok[at].k == K_OP && tok[at].op == o; }
static int is_key(int k) { return tok[at].k == K_KEY && tok[at].op == k; }
static int take(int o) { if (!is_op(o)) return 0; at++; return 1; }
static int take_key(int k) { if (!is_key(k)) return 0; at++; return 1; }

static const char *here(void) {
    static char b[80];
    const Tok *t = &tok[at];
    if (t->k == K_END) return "the end of the program";
    if (t->k == K_NUM) return "a number";
    if (t->k == K_STR) { snprintf(b, sizeof b, "\"%.30s\"", t->v.s->s); return b; }
    if (t->k == K_OP) return ops[t->op];
    snprintf(b, sizeof b, "%.60s", t->s);
    return b;
}

static void want(int o, const char *where) {
    if (take(o)) return;
    at_line = at && o == O_SEMI ? tok[at - 1].line : tok[at].line;
    zs_fail("expected %s %s, but found %s", ops[o], where, here());
}

static int global_new(const char *s, int type, int made) {
    if (nglobals % 64 == 0) {
        globals = realloc(globals, sizeof(Name) * (nglobals + 64));
        gval = realloc(gval, sizeof(Value) * (nglobals + 64));
        gset = realloc(gset, nglobals + 64);
        memset(gset + nglobals, 0, 64);
    }
    globals[nglobals] = (Name){ strdup(s), nglobals, type, made, made ? depth : 0, 0 };
    gval[nglobals] = NILV;
    return nglobals++;
}
static int global_find(const char *s) { for (int i = nglobals - 1; i >= 0; i--) if (!globals[i].gone && !strcmp(globals[i].name, s)) return i; return -1; }
static int global(const char *s) { int i = global_find(s); return i >= 0 ? i : global_new(s, 0, 0); }

static int local(const char *s) {
    if (cur < 0) return -1;
    Func *f = &funcs[cur];
    for (int i = f->nvars - 1; i >= 0; i--) if (!f->vars[i].gone && !strcmp(f->vars[i].name, s)) return i;
    return -1;
}

/* Makes a variable in the function being read, or a global one outside functions. It lives until its { } block ends. */
static void declare(Node *n, const char *s, int type) {
    n->type = type;
    n->s = strdup(s);
    if (cur < 0) {
        int i = global_find(s);
        if (i < 0 || (globals[i].made && globals[i].depth != depth) || (!globals[i].made && depth)) i = global_new(s, type, 1);
        globals[i].type = type;
        globals[i].made = 1;
        n->op = N_GLOBAL;
        n->slot = i;
        return;
    }
    int i = local(s);
    if (i < 0 || funcs[cur].vars[i].depth != depth) {
        Func *f = &funcs[cur];
        if (f->nvars % 16 == 0) f->vars = realloc(f->vars, sizeof(Name) * (f->nvars + 16));
        i = f->nvars++;
        f->vars[i] = (Name){ strdup(s), f->nslots++, type, 1, depth, 0 };
    } else funcs[cur].vars[i].type = type;
    n->op = N_LOCAL;
    n->slot = funcs[cur].vars[i].slot;
}
/* The counter of FOR: uses a variable that is there already, or makes one that lives as long as the loop. Also if there is one
 * that can't count: STR k = KEY(); FOR k = 1 TO 3 { } leaves the text alone. */
static void counter(Node *n, const char *s) {
    int i = cur < 0 ? global_find(s) : local(s);
    int type = i < 0 ? 0 : cur < 0 ? globals[i].type : funcs[cur].vars[i].type;
    if (i < 0 || (cur < 0 && !globals[i].made) || type == T_STR || type == T_LIST || type == T_MAP) { declare(n, s, 0); return; }
    n->s = strdup(s);
    n->op = cur < 0 ? N_GLOBAL : N_LOCAL;
    n->type = type;
    n->slot = cur < 0 ? i : funcs[cur].vars[i].slot;
}
static void enter(void) { depth++; }
static void leave(void) {
    if (cur < 0) { for (int i = 0; i < nglobals; i++) if (globals[i].depth == depth && globals[i].made) globals[i].gone = 1; }
    else for (int i = 0; i < funcs[cur].nvars; i++) if (funcs[cur].vars[i].depth == depth) funcs[cur].vars[i].gone = 1;
    depth--;
}

static Node *expr(void);
static Node *binary(int);
static Node *stmt(void);
static Node *block(void);
static void read_code(const char *text, Node *into);

static Node *name_node(const char *s) {
    Node *n = node(N_GLOBAL);
    n->s = s;
    int i = local(s);
    if (i >= 0) { n->op = N_LOCAL; n->slot = funcs[cur].vars[i].slot; n->type = funcs[cur].vars[i].type; }
    else n->slot = global(s);
    return n;
}

static void arguments(Node *c) {
    while (!is_op(O_RP)) {
        grow(c, expr());
        if (!take(O_COMMA)) break;
    }
    want(O_RP, "after the values");
}

static Node *primary(void) {
    Tok *t = &tok[at];
    Node *n;
    if (t->k == K_NUM || t->k == K_STR) { n = node(N_CONST); n->v = t->v; at++; return n; }
    if (t->k == K_NAME) {
        n = name_node(t->s);
        at++;
        if (is_op(O_LP)) {
            at++;
            Node *c = node(N_CALL);
            c->line = t->line;
            c->s = t->s;
            c->a = n;                           /* in case it is a variable that holds a function */
            arguments(c);
            if (ncalls % 64 == 0) calls = realloc(calls, sizeof(Node *) * (ncalls + 64));
            calls[ncalls++] = c;
            return c;
        }
        return n;
    }
    if (t->k == K_KEY) {
        if (t->op == KTRUE || t->op == KFALSE) { n = node(N_CONST); n->v = INTV(t->op == KTRUE); at++; return n; }
        if (t->op == KNIL) { n = node(N_CONST); at++; return n; }
        if (t->op >= KINT && t->op <= KMAP) {   /* INT("12") turns one kind of value into another */
            n = node(N_CAST);
            n->type = T_INT + t->op - KINT;
            at++;
            want(O_LP, "after the kind");
            n->a = is_op(O_RP) ? NULL : expr();
            want(O_RP, "after the value");
            return n;
        }
    }
    if (take(O_LP)) { n = expr(); want(O_RP, "to close the bracket"); return n; }
    if (take(O_LB)) {
        n = node(N_LIST);
        while (!is_op(O_RB)) { grow(n, expr()); if (!take(O_COMMA)) break; }
        want(O_RB, "to end the list");
        return n;
    }
    if (take(O_LC)) {
        n = node(N_MAP);
        while (!is_op(O_RC)) {
            Node *k = node(N_CONST);
            if (tok[at].k == K_NAME || tok[at].k == K_KEY) k->v = str_v(tok[at++].s);
            else k = expr();
            grow(n, k);
            want(O_COLON, "after the name in this map");
            grow(n, expr());
            if (!take(O_COMMA)) break;
        }
        want(O_RC, "to end the map");
        return n;
    }
    at_line = t->line;
    zs_fail("expected a value here, but found %s", here());
}

static Node *postfix(void) {
    Node *n = primary();
    for (;;) {
        if (take(O_LB)) { Node *i = node(N_INDEX); i->a = n; i->b = expr(); want(O_RB, "after the index"); n = i; }
        else if (is_op(O_DOT) && (tok[at + 1].k == K_NAME || tok[at + 1].k == K_KEY)) {
            at++;
            Node *i = node(N_INDEX);
            i->a = n;
            i->b = node(N_CONST);
            i->b->v = str_v(tok[at++].s);
            n = i;
        } else if (is_op(O_LP) && n->op == N_INDEX) { Node *c = node(N_CALLV); at++; c->a = n; arguments(c); n = c; }
        else return n;
    }
}

static Node *unary(void);
static Node *power(void) {
    Node *a = postfix();
    if (is_op(O_POW)) { Node *n = node(N_BIN); at++; n->x = O_POW; n->a = a; n->b = unary(); return n; }
    return a;
}
static Node *unary(void) {
    if (is_op(O_SUB) || is_op(O_NOT) || is_op(O_BNOT) || is_key(NOT)) {
        Node *n = node(is_op(O_SUB) ? N_NEG : is_op(O_BNOT) ? N_BNOT : N_NOT);
        int no = n->op == N_NOT && is_key(NOT);
        at++;
        n->a = no ? NULL : unary();
        if (no) {                               /* NOT a == b means NOT (a == b) */
            n->a = binary(3);
        }
        if (n->op == N_NEG && n->a->op == N_CONST && n->a->v.t == T_INT) { n->a->v.i = -n->a->v.i; return n->a; }
        if (n->op == N_NEG && n->a->op == N_CONST && n->a->v.t == T_FLOAT) { n->a->v.f = -n->a->v.f; return n->a; }
        return n;
    }
    if (is_op(O_ADD)) { at++; return unary(); }
    return power();
}

static int level(int o) {
    switch (o) {
    case O_OR: return 1;
    case O_AND: return 2;
    case O_EQ: case O_NE: case O_LT: case O_GT: case O_LE: case O_GE: return 3;
    case O_BOR: return 4;
    case O_BAND: return 5;
    case O_SHL: case O_SHR: return 6;
    case O_ADD: case O_SUB: return 7;
    case O_MUL: case O_DIV: case O_MOD: return 8;
    }
    return 0;
}
static Node *binary(int min) {
    Node *a = unary();
    for (;;) {
        int o = tok[at].k == K_OP ? tok[at].op : is_key(AND) ? O_AND : is_key(OR) ? O_OR : -1, l = o < 0 ? 0 : level(o);
        if (!l || l < min) return a;
        Node *n = node(o == O_AND ? N_AND : o == O_OR ? N_OR : N_BIN);
        at++;
        n->x = o;
        n->a = a;
        n->b = binary(l + 1);
        a = n;
    }
}
static Node *expr(void) {
    Node *c = binary(1);
    if (!is_op(O_ASK)) return c;
    Node *n = node(N_COND);
    at++;
    n->a = c;
    n->b = expr();
    want(O_COLON, "between the two answers of ?");
    n->c = expr();
    return n;
}

/* x = 1   x += 1   x++   list[2] = 5   or just a call */
static Node *simple(void) {
    if (tok[at].k == K_KEY && ((tok[at].op >= KINT && tok[at].op <= VAR)) && tok[at + 1].k == K_NAME) {
        int k = tok[at].op, type = k == VAR ? 0 : T_INT + k - KINT;
        at++;
        Node *all = NULL, *n;
        do {
            if (tok[at].k != K_NAME) zs_fail("expected a name for the variable, but found %s", here());
            const char *s = tok[at].s;
            n = node(N_SET);
            at++;
            n->x = O_SET;
            if (take(O_SET)) n->b = expr();
            n->a = node(N_GLOBAL);
            declare(n->a, s, type);
            n->type = type;
            n->slot = 1;                        /* this line makes the variable */
            if (is_op(O_COMMA)) { if (!all) all = node(N_BLOCK); grow(all, n); }
            else if (all) grow(all, n);
        } while (take(O_COMMA));
        return all ? all : n;
    }
    Node *e = expr();
    if (is_op(O_INC) || is_op(O_DEC)) {
        Node *n = node(N_STEPONE);
        n->x = is_op(O_INC) ? 1 : -1;
        at++;
        n->a = e;
        if (e->op != N_LOCAL && e->op != N_GLOBAL && e->op != N_INDEX) zs_fail("only a variable can count up or down");
        return n;
    }
    if (tok[at].k == K_OP) {
        static const int to[][2] = { { O_SET, O_SET }, { O_ADDA, O_ADD }, { O_SUBA, O_SUB }, { O_MULA, O_MUL }, { O_DIVA, O_DIV }, { O_MODA, O_MOD }, { O_SHLA, O_SHL }, { O_SHRA, O_SHR } };
        for (int i = 0; i < 8; i++)
            if (is_op(to[i][0])) {
                if (e->op != N_LOCAL && e->op != N_GLOBAL && e->op != N_INDEX) zs_fail("the left side of = has to be a variable");
                Node *n = node(N_SET);
                at++;
                n->x = to[i][1];
                n->a = e;
                n->b = expr();
                n->type = e->type;
                return n;
            }
    }
    Node *n = node(N_EXPR);
    n->line = e->line;
    n->a = e;
    if (e->op != N_CALL && e->op != N_CALLV) n->x = 1;  /* a value on its own: only shown when typing line by line */
    if (e->op == N_GLOBAL && tok[at].k != K_OP) {
        for (int i = 0; keys[i]; i++) if (!strcasecmp(keys[i], e->s)) zs_fail("%s has to be written in capitals: %s", e->s, keys[i]);
        if (tok[at].k != K_END) zs_fail("I don't know the word %s", e->s);
    }
    return n;
}

static Node *body(void) { loop_deep++; Node *b = block(); loop_deep--; return b; }

static Node *block(void) {
    if (!is_op(O_LC)) return stmt();
    Node *n = node(N_BLOCK);
    int from = tok[at].line;
    at++;
    enter();
    while (!is_op(O_RC)) {
        if (tok[at].k == K_END) { at_line = from; zs_fail("this { is never closed with }"); }
        Node *s = stmt();
        if (s) grow(n, s);
    }
    at++;
    leave();
    return n;
}

static void function(void) {
    int line = tok[at].line, was = cur, loops = loop_deep, deep_was = depth;
    if (cur >= 0) zs_fail("a FUNC can't be inside another FUNC");
    if (tok[at].k != K_NAME) zs_fail("expected the function's name, but found %s", here());
    int me = func_find(tok[at].s);
    if (me < 0) {
        if (nfuncs % 32 == 0) funcs = realloc(funcs, sizeof(Func) * (nfuncs + 32));
        me = nfuncs++;
    }
    Func *f = &funcs[me];
    *f = (Func){ .name = tok[at].s, .line = line };
    at++;
    cur = me;
    loop_deep = depth = 0;
    want(O_LP, "after the function's name");
    f->def = calloc(16, sizeof(Node *));
    while (!is_op(O_RP)) {
        int type = 0;
        if (tok[at].k == K_KEY && tok[at].op >= KINT && tok[at].op <= VAR) { type = tok[at].op == VAR ? 0 : T_INT + tok[at].op - KINT; at++; }
        if (tok[at].k != K_NAME) zs_fail("expected a name for the value, but found %s", here());
        if (f->nparam == 16) zs_fail("a function can take at most 16 values");
        Node *p = node(N_LOCAL);
        declare(p, tok[at++].s, type);
        f = &funcs[me];
        f->type[f->nparam] = type;
        if (take(O_SET)) f->def[f->nparam] = expr();
        else f->need = f->nparam + 1;
        f->nparam++;
        if (!take(O_COMMA)) break;
    }
    want(O_RP, "after the names");
    Node *b = block();
    funcs[me].body = b;
    cur = was;
    loop_deep = loops;
    depth = deep_was;
}

static Node *stmt(void) {
    Node *n;
    int k = tok[at].k == K_KEY ? tok[at].op : -1;
    at_line = tok[at].line;
    if (take(O_SEMI)) return NULL;
    if (is_op(O_LC)) return block();
    switch (k) {
    case PRINT:
        n = node(N_PRINT);
        at++;
        while (!is_op(O_SEMI) && tok[at].k != K_END) { grow(n, expr()); if (!take(O_COMMA)) break; }
        want(O_SEMI, "at the end of this line");
        return n;
    case IF:
        n = node(N_IF);
        at++;
        n->a = expr();
        n->b = block();
        if (take_key(ELSE)) n->c = block();
        return n;
    case WHILE: n = node(N_WHILE); at++; n->a = expr(); n->b = body(); return n;
    case REPEAT: n = node(N_REPEAT); at++; n->a = expr(); n->b = body(); return n;
    case FOR: {
        n = node(N_FORC);
        at++;
        enter();
        int br = is_op(O_LP) ? (at++, 1) : 0, at0 = at, i = at + (tok[at].k == K_KEY);     /* i > at0: FOR INT i = ... */
        if (tok[i].k == K_NAME && tok[i + 1].k == K_KEY && tok[i + 1].op == IN) {       /* FOR x IN list */
            n->op = N_FORIN;
            const char *s = tok[i].s;
            at = i + 2;
            n->b = expr();
            n->a = node(N_GLOBAL);
            if (i > at0) declare(n->a, s, 0); else counter(n->a, s);
        } else {
            int j = i + 1, deep = 0;            /* FOR i = 1 TO 10 STEP 2 */
            while (tok[j].k != K_END && !(tok[j].k == K_OP && (tok[j].op == O_SEMI || tok[j].op == O_LC)) && !(!deep && tok[j].k == K_KEY && tok[j].op == TO)) j++;
            if (tok[i].k == K_NAME && tok[j].k == K_KEY && tok[j].op == TO) {
                n->op = N_FORTO;
                const char *s = tok[i].s;
                at = i + 1;
                want(O_SET, "after the counter");
                n->b = expr();
                at++;
                n->c = expr();
                if (take_key(STEP)) n->d = expr();
                n->a = node(N_GLOBAL);
                if (i > at0) declare(n->a, s, 0); else counter(n->a, s);
            } else {
                if (!br) zs_fail("FOR looks like: FOR i = 1 TO 10 { }   or   FOR x IN list { }   or   FOR (INT i = 0; i < 10; i++) { }");
                if (!is_op(O_SEMI)) n->a = simple();
                want(O_SEMI, "after the first part of FOR");
                if (!is_op(O_SEMI)) n->b = expr();
                want(O_SEMI, "after the second part of FOR");
                if (!is_op(O_RP)) n->c = simple();
                want(O_RP, "after FOR");
                n->d = body();
                leave();
                return n;
            }
        }
        if (br) want(O_RP, "after FOR");
        Node *b = body();
        if (n->op == N_FORIN) n->c = b; else { n->l = malloc(sizeof(Node *)); n->l[0] = b; }
        leave();
        return n;
    }
    case FUNC: at++; function(); return NULL;
    case RETURN:
        n = node(N_RETURN);
        at++;
        if (!is_op(O_SEMI)) n->a = expr();
        want(O_SEMI, "after RETURN");
        return n;
    case BREAK: case CONTINUE:
        n = node(k == BREAK ? N_BREAK : N_CONT);
        if (!loop_deep) zs_fail("%s only works inside a loop", keys[k]);
        at++;
        want(O_SEMI, "here");
        return n;
    case TRY:
        n = node(N_TRY);
        at++;
        n->a = block();
        if (!take_key(CATCH)) zs_fail("TRY needs a CATCH after it");
        enter();
        if (tok[at].k == K_NAME) { n->c = node(N_GLOBAL); declare(n->c, tok[at].s, 0); at++; }
        n->b = block();
        leave();
        return n;
    case IMPORT: {
        at++;
        if (tok[at].k != K_STR) zs_fail("IMPORT needs the name of a file");
        char p[1200];
        const char *f = tok[at].v.s->s;
        snprintf(p, sizeof p, "%s/%s", f[0] == '/' ? "" : script_dir ? script_dir : ".", f);
        if (access(p, R_OK)) snprintf(p, sizeof p, "/usr/local/share/ziggurat/zs/%s", f);
        Doc d;
        doc_new(&d);
        if (!doc_load(&d, p)) zs_fail("can't find the file %s", f);
        char *text = doc_text(&d);
        at++;
        want(O_SEMI, "after IMPORT");
        Tok *t = tok;
        int nt = ntok, a = at, was = file_no;
        if (nimported > 250) zs_fail("too many files");
        imported[++nimported] = strdup(f);
        file_no = nimported;
        n = node(N_BLOCK);
        tok = NULL;
        read_code(text, n);
        tok = t;
        ntok = nt;
        at = a;
        file_no = was;
        free(text);
        return n;
    }
    case ELSE: zs_fail("this ELSE has no IF in front of it");
    }
    n = simple();
    want(O_SEMI, "at the end of this line");
    return n;
}

static void read_code(const char *text, Node *into) {
    scan(text);
    at = 0;
    while (tok[at].k != K_END) {
        if (is_op(O_RC)) { at_line = tok[at].line; zs_fail("there is a } too many"); }
        Node *s = stmt();
        if (s) grow(into, s);
    }
}

/* ------------------------------------------------------------- running it */
enum { GO, BRK, CNT, RET };
static Value *stack, *sp, *stack_end, result;
static int deep;

static Value eval(Node *n);
static int run(Node *n);

static Value convert(Value v, int type, const char *name) {
    if (!type || v.t == type) return v;
    Value r;
    if (type == T_INT && v.t == T_FLOAT) return INTV(isfinite(v.f) ? (long long)v.f : 0);
    if (type == T_FLOAT && v.t == T_INT) return FLOATV(v.i);
    if (type == T_STR && (v.t == T_INT || v.t == T_FLOAT)) { r = to_text(v); return r; }
    int t = v.t;
    drop(v);
    zs_fail("%s is %s, so it can't hold %s", name, kind(type), t == T_NIL ? "NIL (nothing)" : kind(t));
}

static Value zero(int type) {
    return type == T_INT ? INTV(0) : type == T_FLOAT ? FLOATV(0) : type == T_STR ? str_n("", 0) : type == T_LIST ? list_new() : type == T_MAP ? map_new() : NILV;
}

static int same(Value a, Value b) {
    if ((a.t == T_INT || a.t == T_FLOAT) && (b.t == T_INT || b.t == T_FLOAT)) return a.t == T_INT && b.t == T_INT ? a.i == b.i : num(a, "") == num(b, "");
    if (a.t != b.t) return 0;
    if (a.t == T_STR) return a.s->len == b.s->len && !memcmp(a.s->s, b.s->s, a.s->len);
    if (a.t == T_LIST) { if (a.l == b.l) return 1; if (a.l->n != b.l->n) return 0; for (int i = 0; i < a.l->n; i++) if (!same(a.l->v[i], b.l->v[i])) return 0; return 1; }
    if (a.t == T_MAP) { if (a.m == b.m) return 1; if (a.m->n != b.m->n) return 0; for (int i = 0; i < a.m->n; i++) { Value *x = map_get(b, a.m->p[i].k->s); if (!x || !same(a.m->p[i].v, *x)) return 0; } return 1; }
    return a.t == T_NIL || a.i == b.i;
}

static int compare(Value a, Value b) {
    if (a.t == T_STR && b.t == T_STR) { int c = strcmp(a.s->s, b.s->s); return c < 0 ? -1 : c > 0; }
    if ((a.t != T_INT && a.t != T_FLOAT) || (b.t != T_INT && b.t != T_FLOAT)) zs_fail("can't compare %s with %s", kind(a.t), kind(b.t));
    double x = num(a, ""), y = num(b, "");
    return x < y ? -1 : x > y;
}

static Value join_text(Value a, Value b) {
    Value x = to_text(a), y = to_text(b), r = str_n(NULL, x.s->len + y.s->len);
    memcpy(r.s->s, x.s->s, x.s->len);
    memcpy(r.s->s + x.s->len, y.s->s, y.s->len);
    drop(x);
    drop(y);
    return r;
}

static Value math(int o, Value a, Value b) {
    if (a.t == T_INT && b.t == T_INT) {
        long long x = a.i, y = b.i;
        switch (o) {
        case O_ADD: return INTV((long long)((unsigned long long)x + y));
        case O_SUB: return INTV((long long)((unsigned long long)x - y));
        case O_MUL: return INTV((long long)((unsigned long long)x * y));
        case O_DIV: if (!y) zs_fail("can't divide by zero"); return y != -1 && x % y ? FLOATV((double)x / y) : INTV(y == -1 ? -x : x / y);
        case O_MOD: if (!y) zs_fail("can't divide by zero"); { long long r = y == -1 ? 0 : x % y; return INTV(r && (r < 0) != (y < 0) ? r + y : r); }
        case O_LT: return INTV(x < y);
        case O_GT: return INTV(x > y);
        case O_LE: return INTV(x <= y);
        case O_GE: return INTV(x >= y);
        case O_EQ: return INTV(x == y);
        case O_NE: return INTV(x != y);
        case O_BAND: return INTV(x & y);
        case O_BOR: return INTV(x | y);
        case O_SHL: return INTV(y < 0 || y > 63 ? 0 : (long long)((unsigned long long)x << y));
        case O_SHR: return INTV(y < 0 || y > 63 ? 0 : x >> y);
        case O_POW:
            if (y >= 0) { double p = pow(x, y); if (fabs(p) < 9e15) return INTV((long long)p); return FLOATV(p); }
            return FLOATV(pow(x, y));
        }
    }
    if (o == O_EQ) return INTV(same(a, b));
    if (o == O_NE) return INTV(!same(a, b));
    if (o >= O_LT && o <= O_GT) return INTV(o == O_LT ? compare(a, b) < 0 : compare(a, b) > 0);
    if (o == O_LE || o == O_GE) return INTV(o == O_LE ? compare(a, b) <= 0 : compare(a, b) >= 0);
    if (o == O_ADD && (a.t == T_STR || b.t == T_STR)) return join_text(a, b);
    if (o == O_ADD && a.t == T_LIST && b.t == T_LIST) {
        Value r = list_new();
        for (int i = 0; i < a.l->n; i++) list_add(r, keep(a.l->v[i]));
        for (int i = 0; i < b.l->n; i++) list_add(r, keep(b.l->v[i]));
        return r;
    }
    if (o == O_MUL && a.t == T_STR && b.t == T_INT) {
        long long k = b.i < 0 ? 0 : b.i;
        if (k * a.s->len > 200000000) zs_fail("that text would be too long");
        Value r = str_n(NULL, a.s->len * k);
        for (int i = 0; i < k; i++) memcpy(r.s->s + i * a.s->len, a.s->s, a.s->len);
        return r;
    }
    if ((a.t != T_INT && a.t != T_FLOAT) || (b.t != T_INT && b.t != T_FLOAT)) zs_fail("can't do %s %s %s", kind(a.t), ops[o], kind(b.t));
    double x = num(a, ""), y = num(b, "");
    switch (o) {
    case O_ADD: return FLOATV(x + y);
    case O_SUB: return FLOATV(x - y);
    case O_MUL: return FLOATV(x * y);
    case O_DIV: if (y == 0) zs_fail("can't divide by zero"); return FLOATV(x / y);
    case O_MOD: if (y == 0) zs_fail("can't divide by zero"); { double r = fmod(x, y); return FLOATV(r && (r < 0) != (y < 0) ? r + y : r); }
    case O_POW: return FLOATV(pow(x, y));
    }
    return math(o, INTV((long long)x), INTV((long long)y));
}

static int plain(const Str *s) { for (int i = 0; i < s->len; i++) if (s->s[i] & 0x80) return 0; return 1; }
static int text_len(const Str *s) { int n = 0; for (int i = 0; i < s->len; i++) n += (s->s[i] & 0xC0) != 0x80; return n; }
static int byte_at(const Str *s, int k) {       /* where character number k starts */
    if (plain(s)) return k > s->len ? s->len : k;
    int i = 0;
    while (k-- > 0 && i < s->len) { i++; while ((s->s[i] & 0xC0) == 0x80) i++; }
    return i;
}

static long long spot(Value i, int n, const char *what) {
    long long k = whole(i, "the index");
    long long q = k < 0 ? k + n : k;
    if (q < 0 || q >= n) { if (n) zs_fail("%lld is outside the %s: it goes from 0 to %d", k, what, n - 1); zs_fail("the %s is empty, so there is no number %lld", what, k); }
    return q;
}

static Value get_index(Value a, Value i) {
    if (a.t == T_LIST) return keep(a.l->v[spot(i, a.l->n, "list")]);
    if (a.t == T_STR) { int k = spot(i, text_len(a.s), "text"), b = byte_at(a.s, k), e = b + 1; while ((a.s->s[e] & 0xC0) == 0x80) e++; return str_n(a.s->s + b, e - b); }
    if (a.t == T_MAP) {
        Value k = to_text(i), *v = map_get(a, k.s->s);
        if (!v) { char b[100]; snprintf(b, sizeof b, "%s", k.s->s); drop(k); zs_fail("there is nothing called \"%s\" in this map", b); }
        drop(k);
        return keep(*v);
    }
    zs_fail("%s has no parts to look up with [ ]", kind(a.t));
}

static Value *place(Node *n) {
    if (n->op == N_LOCAL) return &sp[n->slot];
    if (!gset[n->slot]) { at_line = n->line; zs_fail("there is no variable called %s yet. Make it first: VAR %s = ...", n->s, n->s); }
    return &gval[n->slot];
}

static void store(Node *t, Value v, int make) {
    if (t->op == N_LOCAL) { v = convert(v, t->type, t->s); Value *p = &sp[t->slot], old = *p; *p = v; drop(old); return; }
    if (t->op == N_GLOBAL) {
        if (!make && !gset[t->slot]) { drop(v); zs_fail("there is no variable called %s yet. Make it first: VAR %s = ...", t->s, t->s); }
        v = convert(v, globals[t->slot].type, t->s);
        Value old = gval[t->slot];
        gval[t->slot] = v;
        gset[t->slot] = 1;
        drop(old);
        return;
    }
    Value a = eval(t->a), i = eval(t->b);
    if (a.t == T_LIST) {
        long long k = whole(i, "the index");
        if (k == a.l->n) list_add(a, v);
        else { Value *p = &a.l->v[spot(i, a.l->n, "list")], old = *p; *p = v; drop(old); }
    } else if (a.t == T_MAP) { Value k = to_text(i); map_set(a, k.s->s, v); drop(k); }
    else zs_fail("only a LIST or a MAP can be changed with [ ], this is %s", kind(a.t));
    drop(a);
    drop(i);
}

static Value call(int f, Value *a, int n) {
    Func *q = &funcs[f];
    if (n < q->need || n > q->nparam) {
        if (q->need == q->nparam) zs_fail("%s needs %d value%s, but got %d", q->name, q->nparam, q->nparam == 1 ? "" : "s", n);
        zs_fail("%s needs %d to %d values, but got %d", q->name, q->need, q->nparam, n);
    }
    if (++deep > 20000) zs_fail("%s calls itself too many times", q->name);
    Value *old = sp, *base = stack_end;
    if (base + q->nslots > stack + 2000000) zs_fail("%s calls itself too many times", q->name);
    for (int i = 0; i < q->nslots; i++) base[i] = NILV;
    for (int i = 0; i < n; i++) base[i] = convert(keep(a[i]), q->type[i], q->vars[i].name);
    stack_end = base + q->nslots;
    sp = base;
    for (int i = n; i < q->nparam; i++) base[i] = convert(eval(q->def[i]), q->type[i], q->vars[i].name);
    result = NILV;
    int line = at_line;
    run(q->body);
    at_line = line;
    for (int i = 0; i < q->nslots; i++) drop(base[i]);
    stack_end = base;
    sp = old;
    deep--;
    Value r = result;
    result = NILV;
    return r;
}

Value call_value(Value f, Value *a, int n) { if (f.t != T_FUNC) zs_fail("this needs a function, not %s", kind(f.t)); return call(f.i, a, n); }

static Value cast(Value v, int type) {
    Value r;
    if (v.t == type) return keep(v);
    if (type == T_STR) return to_text(v);
    if (type == T_INT || type == T_FLOAT) {
        if (v.t == T_STR) {
            char *e;
            const char *s = v.s->s;
            while (isspace((unsigned char)*s)) s++;
            double d = strtod(s, &e);
            while (isspace((unsigned char)*e)) e++;
            if (e == s || *e) zs_fail("\"%.40s\" is not a number", v.s->s);
            if (type == T_FLOAT) return FLOATV(d);
            long long i = strtoll(s, &e, 10);
            return INTV(*e == '.' || *e == 'e' || *e == 'E' ? (long long)d : i);
        }
        if (v.t == T_INT || v.t == T_FLOAT) return convert(v, type, "");
    }
    if (type == T_LIST) {
        r = list_new();
        if (v.t == T_STR) for (int i = 0; i < v.s->len;) { int e = i + 1; while ((v.s->s[e] & 0xC0) == 0x80) e++; list_add(r, str_n(v.s->s + i, e - i)); i = e; }
        else if (v.t == T_MAP) for (int i = 0; i < v.m->n; i++) list_add(r, keep(v.m->p[i].v));
        else zs_fail("%s can't become a list", kind(v.t));
        return r;
    }
    zs_fail("%s can't become %s", kind(v.t), kind(type));
}

static Value eval(Node *n) {
    Value a, b, r;
    switch (n->op) {
    case N_CONST: return keep(n->v);
    case N_LOCAL: return keep(sp[n->slot]);
    case N_GLOBAL:
        if (!gset[n->slot]) {
            int f = func_find(n->s);
            if (f >= 0) return (Value){ .t = T_FUNC, .i = f };
            at_line = n->line;
            zs_fail("there is no variable called %s", n->s);
        }
        return keep(gval[n->slot]);
    case N_BIN:
        a = eval(n->a);
        b = eval(n->b);
        if (a.t <= T_FLOAT && b.t <= T_FLOAT) { at_line = n->line; return math(n->x, a, b); }
        at_line = n->line;
        r = math(n->x, a, b);
        drop(a);
        drop(b);
        return r;
    case N_AND: a = eval(n->a); if (!truth(a)) { drop(a); return INTV(0); } drop(a); a = eval(n->b); r = INTV(truth(a)); drop(a); return r;
    case N_OR: a = eval(n->a); if (truth(a)) { drop(a); return INTV(1); } drop(a); a = eval(n->b); r = INTV(truth(a)); drop(a); return r;
    case N_NOT: a = eval(n->a); r = INTV(!truth(a)); drop(a); return r;
    case N_NEG: a = eval(n->a); at_line = n->line; if (a.t == T_INT) return INTV(-a.i); return FLOATV(-num(a, "the value after -"));
    case N_BNOT: a = eval(n->a); return INTV(~whole(a, "the value after ~"));
    case N_INDEX: a = eval(n->a); b = eval(n->b); at_line = n->line; r = get_index(a, b); drop(a); drop(b); return r;
    case N_COND: a = eval(n->a); { int t = truth(a); drop(a); return eval(t ? n->b : n->c); }
    case N_CAST: if (!n->a) return zero(n->type); a = eval(n->a); at_line = n->line; r = cast(a, n->type); drop(a); return r;
    case N_LIST: r = list_new(); for (int i = 0; i < n->n; i++) list_add(r, eval(n->l[i])); return r;
    case N_MAP: r = map_new(); for (int i = 0; i < n->n; i += 2) { a = eval(n->l[i]); b = to_text(a); map_set(r, b.s->s, eval(n->l[i + 1])); drop(a); drop(b); } return r;
    case N_CALL: case N_NATIVE: case N_CALLV: {
        Value v[17];
        if (n->n > 16 && n->op != N_NATIVE) zs_fail("too many values for %s", n->s ? n->s : "this function");
        Value *q = n->n > 16 ? mem(sizeof(Value) * n->n) : v;
        for (int i = 0; i < n->n; i++) q[i] = eval(n->l[i]);
        at_line = n->line;
        if (n->op == N_NATIVE) r = n->f(q, n->n);
        else if (n->op == N_CALL) r = call(n->slot, q, n->n);
        else { Value f = eval(n->a); r = call_value(f, q, n->n); }
        for (int i = 0; i < n->n; i++) drop(q[i]);
        if (q != v) free(q);
        return r;
    }
    }
    zs_fail("inner error %d", n->op);
}

static int run(Node *n) {
    Value v;
    int k;
    if (!n) return GO;
    at_line = n->line;
    switch (n->op) {
    case N_BLOCK: for (int i = 0; i < n->n; i++) if ((k = run(n->l[i]))) return k; return GO;
    case N_EXPR: v = eval(n->a); drop(v); return GO;
    case N_PRINT:
        for (int i = 0; i < n->n; i++) {
            v = eval(n->l[i]);
            Value t = to_text(v);
            if (i) putchar(' ');
            fwrite(t.s->s, 1, t.s->len, stdout);
            drop(t);
            drop(v);
        }
        putchar('\n');
        return GO;
    case N_SET:
        if (!n->b) { store(n->a, zero(n->type), 1); return GO; }
        if (n->x == O_SET) { v = eval(n->b); at_line = n->line; store(n->a, v, n->slot); return GO; }
        if (n->a->op != N_INDEX) {
            Value *p = place(n->a), b = eval(n->b), r;
            p = place(n->a);
            at_line = n->line;
            if (n->x == O_ADD && p->t == T_INT && b.t == T_INT) { p->i += b.i; return GO; }
            if (n->x == O_ADD && p->t == T_STR && b.t == T_STR && p->s->rc == 1) {      /* grow in place, so building long text stays fast */
                int len = p->s->len, more = b.s->len;
                Str *s = p->s;
                if (len + more > s->cap) { s = realloc(s, sizeof *s + (size_t)(len + more) * 2 + 1); if (!s) zs_fail("out of memory"); s->cap = (len + more) * 2; p->s = s; }
                memcpy(s->s + len, b.s->s, more);
                s->len = len + more;
                s->s[s->len] = 0;
                drop(b);
                return GO;
            }
            r = math(n->x, *p, b);
            drop(b);
            store(n->a, r, 0);
            return GO;
        }
        {
            Value old = eval(n->a), b = eval(n->b);
            at_line = n->line;
            Value r = math(n->x, old, b);
            drop(old);
            drop(b);
            store(n->a, r, 0);
            return GO;
        }
    case N_STEPONE:
        if (n->a->op != N_INDEX) { Value *p = place(n->a); if (p->t == T_INT) { p->i += n->x; return GO; } }
        v = eval(n->a);
        store(n->a, math(O_ADD, v, INTV(n->x)), 0);
        return GO;
    case N_IF:
        v = eval(n->a);
        k = truth(v);
        drop(v);
        return run(k ? n->b : n->c);
    case N_WHILE:
        for (;;) {
            v = eval(n->a);
            k = truth(v);
            drop(v);
            if (!k) return GO;
            k = run(n->b);
            if (k == BRK) return GO;
            if (k == RET) return k;
        }
    case N_REPEAT:
        v = eval(n->a);
        for (long long i = whole(v, "the number after REPEAT"); i > 0; i--) { k = run(n->b); if (k == BRK) return GO; if (k == RET) return k; }
        return GO;
    case N_FORC:
        run(n->a);
        for (;;) {
            if (n->b) { v = eval(n->b); k = truth(v); drop(v); if (!k) return GO; }
            k = run(n->d);
            if (k == BRK) return GO;
            if (k == RET) return k;
            run(n->c);
        }
    case N_FORTO: {
        Value from = eval(n->b), to = eval(n->c), by = n->d ? eval(n->d) : INTV(1);
        double end = num(to, "the end of FOR"), st = num(by, "STEP");
        if (st == 0) zs_fail("STEP can't be 0");
        num(from, "the start of FOR");
        for (Value i = from; st > 0 ? num(i, "") <= end : num(i, "") >= end; i = math(O_ADD, i, by)) {
            store(n->a, i, 1);
            k = run(n->l[0]);
            if (k == BRK) return GO;
            if (k == RET) return k;
        }
        return GO;
    }
    case N_FORIN: {
        Value l = eval(n->b);
        int len = l.t == T_LIST ? l.l->n : l.t == T_STR ? text_len(l.s) : l.t == T_MAP ? l.m->n : -1;
        if (len < 0) zs_fail("FOR ... IN needs a list, a map or text, not %s", kind(l.t));
        for (int i = 0; i < (l.t == T_LIST ? l.l->n : l.t == T_MAP ? l.m->n : len); i++) {
            store(n->a, l.t == T_MAP ? keep((Value){ .t = T_STR, .s = l.m->p[i].k }) : get_index(l, INTV(i)), 1);
            k = run(n->c);
            if (k == BRK) break;
            if (k == RET) { drop(l); return k; }
        }
        drop(l);
        return GO;
    }
    case N_RETURN: v = n->a ? eval(n->a) : NILV; result = v; return RET;
    case N_BREAK: return BRK;
    case N_CONT: return CNT;
    case N_TRY: {
        jmp_buf here_, *was = catcher;
        Value *s = sp, *se = stack_end;
        volatile int d = deep;
        if (setjmp(here_) == 0) {
            catcher = &here_;
            k = run(n->a);
            catcher = was;
            return k;
        }
        catcher = was;
        sp = s;
        stack_end = se;
        deep = d;
        if (n->c) store(n->c, str_v(message), 1);
        return run(n->b);
    }
    }
    v = eval(n);
    drop(v);
    return GO;
}

/* ------------------------------------------------------------- built-in functions: numbers, text, lists, files */
#define F(name) static Value name(Value *a, int n)
#define U (void)a; (void)n
static unsigned long long rs = 88172645463325252ULL;
static double rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (rs >> 11) / 9007199254740992.0; }

F(f_abs) { U; return a[0].t == T_INT ? INTV(llabs(a[0].i)) : FLOATV(fabs(num(a[0], "the value"))); }
F(f_min) { if (n == 1 && a[0].t == T_LIST) { n = a[0].l->n; a = a[0].l->v; if (!n) zs_fail("the list is empty"); } Value r = a[0]; for (int i = 1; i < n; i++) if (compare(a[i], r) < 0) r = a[i]; return keep(r); }
F(f_max) { if (n == 1 && a[0].t == T_LIST) { n = a[0].l->n; a = a[0].l->v; if (!n) zs_fail("the list is empty"); } Value r = a[0]; for (int i = 1; i < n; i++) if (compare(a[i], r) > 0) r = a[i]; return keep(r); }
F(f_round) { double k = n > 1 ? pow(10, whole(a[1], "the number of digits")) : 1, v = round(num(a[0], "the value") * k) / k; return n > 1 && whole(a[1], "") > 0 ? FLOATV(v) : INTV((long long)v); }
F(f_floor) { U; return INTV((long long)floor(num(a[0], "the value"))); }
F(f_ceil) { U; return INTV((long long)ceil(num(a[0], "the value"))); }
F(f_sqrt) { U; double v = num(a[0], "the value"); if (v < 0) zs_fail("there is no root of a negative number"); return FLOATV(sqrt(v)); }
F(f_sin) { U; return FLOATV(sin(num(a[0], "the angle"))); }
F(f_cos) { U; return FLOATV(cos(num(a[0], "the angle"))); }
F(f_tan) { U; return FLOATV(tan(num(a[0], "the angle"))); }
F(f_atan) { return FLOATV(n > 1 ? atan2(num(a[0], "y"), num(a[1], "x")) : atan(num(a[0], "the value"))); }
F(f_log) { U; return FLOATV(log(num(a[0], "the value"))); }
F(f_log10) { U; return FLOATV(log10(num(a[0], "the value"))); }
F(f_exp) { U; return FLOATV(exp(num(a[0], "the value"))); }
F(f_div) { U; long long y = whole(a[1], "the second number"); if (!y) zs_fail("can't divide by zero"); return INTV((long long)floor((double)whole(a[0], "the first number") / y)); }
F(f_xor) { U; return INTV(whole(a[0], "the first number") ^ whole(a[1], "the second number")); }
F(f_sign) { U; double v = num(a[0], "the value"); return INTV(v > 0 ? 1 : v < 0 ? -1 : 0); }
F(f_clamp) { U; return keep(compare(a[0], a[1]) < 0 ? a[1] : compare(a[0], a[2]) > 0 ? a[2] : a[0]); }
F(f_rand) {
    if (!n) return FLOATV(rnd());
    long long lo = n > 1 ? whole(a[0], "the first number") : 0, hi = n > 1 ? whole(a[1], "the last number") : whole(a[0], "the number") - 1;
    if (hi < lo) zs_fail(n > 1 ? "the last number is smaller than the first" : "RAND needs a number bigger than 0");
    return INTV(lo + (long long)(rnd() * (hi - lo + 1)));
}
F(f_seed) { U; rs = whole(a[0], "the seed") * 2654435761ULL + 88172645463325252ULL; if (!rs) rs = 1; return NILV; }

F(f_len) { U; if (a[0].t == T_STR) return INTV(text_len(a[0].s)); if (a[0].t == T_LIST) return INTV(a[0].l->n); if (a[0].t == T_MAP) return INTV(a[0].m->n); zs_fail("LEN needs text, a list or a map"); }
F(f_upper) { U; Value r = str_v(textof(a[0], "the value")); for (char *p = r.s->s; *p; p++) *p = toupper((unsigned char)*p); return r; }
F(f_lower) { U; Value r = str_v(textof(a[0], "the value")); for (char *p = r.s->s; *p; p++) *p = tolower((unsigned char)*p); return r; }
F(f_trim) { U; const char *s = textof(a[0], "the value"), *e = s + strlen(s); while (isspace((unsigned char)*s)) s++; while (e > s && isspace((unsigned char)e[-1])) e--; return str_n(s, e - s); }
F(f_split) {
    const char *s = textof(a[0], "the text"), *by = n > 1 ? textof(a[1], "the separator") : NULL;
    Value r = list_new();
    if (!by) { for (;;) { while (isspace((unsigned char)*s)) s++; if (!*s) return r; const char *e = s; while (*e && !isspace((unsigned char)*e)) e++; list_add(r, str_n(s, e - s)); s = e; } }
    if (!*by) { drop(r); return cast(a[0], T_LIST); }
    for (const char *e; (e = strstr(s, by)); s = e + strlen(by)) list_add(r, str_n(s, e - s));
    list_add(r, str_v(s));
    return r;
}
F(f_join) {
    if (a[0].t != T_LIST) zs_fail("JOIN needs a list");
    const char *by = n > 1 ? textof(a[1], "the separator") : "";
    Buf b = { 0 };
    put_s(&b, "");
    for (int i = 0; i < a[0].l->n; i++) { if (i) put_s(&b, by); show(&b, a[0].l->v[i], 0, 0); }
    Value r = str_n(b.s, b.n);
    free(b.s);
    return r;
}
static int find_in(Value *a, int n) {
    int from = n > 2 ? whole(a[2], "the start") : 0;
    if (a[0].t == T_LIST) { for (int i = from; i < a[0].l->n; i++) if (same(a[0].l->v[i], a[1])) return i; return -1; }
    const char *s = textof(a[0], "the text"), *p = strstr(s + byte_at(a[0].s, from), textof(a[1], "the text to find"));
    if (!p) return -1;
    int k = 0;
    for (const char *q = s; q < p; q++) k += (*q & 0xC0) != 0x80;
    return k;
}
F(f_find) { return INTV(find_in(a, n)); }
F(f_has) { if (a[0].t == T_MAP) { Value k = to_text(a[1]); int y = map_get(a[0], k.s->s) != NULL; drop(k); return INTV(y); } return INTV(find_in(a, n) >= 0); }
F(f_replace) {
    U;
    const char *s = textof(a[0], "the text"), *x = textof(a[1], "the old text"), *y = textof(a[2], "the new text");
    if (!*x) return keep(a[0]);
    Buf b = { 0 };
    put_s(&b, "");
    for (const char *e; (e = strstr(s, x)); s = e + strlen(x)) { put_n(&b, s, e - s); put_s(&b, y); }
    put_s(&b, s);
    Value r = str_n(b.s, b.n);
    free(b.s);
    return r;
}
F(f_slice) {
    int len = a[0].t == T_LIST ? a[0].l->n : text_len((textof(a[0], "the first value"), a[0].s)), from = whole(a[1], "the start"), count = n > 2 ? whole(a[2], "the length") : 1 << 30;
    if (from < 0) from += len;
    if (from < 0) from = 0;
    if (from > len) from = len;
    if (count < 0) count = 0;
    if (count > len - from) count = len - from;
    if (a[0].t == T_LIST) { Value r = list_new(); for (int i = 0; i < count; i++) list_add(r, keep(a[0].l->v[from + i])); return r; }
    int b = byte_at(a[0].s, from), e = byte_at(a[0].s, from + count);
    return str_n(a[0].s->s + b, e - b);
}
F(f_chr) { U; unsigned c = whole(a[0], "the number"); char b[5] = ""; if (c < 0x80) b[0] = c; else if (c < 0x800) { b[0] = 0xC0 | c >> 6; b[1] = 0x80 | (c & 63); } else if (c < 0x10000) { b[0] = 0xE0 | c >> 12; b[1] = 0x80 | (c >> 6 & 63); b[2] = 0x80 | (c & 63); } else { b[0] = 0xF0 | (c >> 18 & 7); b[1] = 0x80 | (c >> 12 & 63); b[2] = 0x80 | (c >> 6 & 63); b[3] = 0x80 | (c & 63); } return str_v(b); }
F(f_ord) { U; const char *s = textof(a[0], "the text"); if (!*s) zs_fail("the text is empty"); return INTV(utf8_next(&s)); }
F(f_starts) { U; const char *x = textof(a[1], "the start"); return INTV(!strncmp(textof(a[0], "the text"), x, strlen(x))); }
F(f_ends) { U; const char *s = textof(a[0], "the text"), *x = textof(a[1], "the end"); size_t p = strlen(s), q = strlen(x); return INTV(p >= q && !strcmp(s + p - q, x)); }
F(f_format) { U; char b[80]; int d = whole(a[1], "the number of digits"); snprintf(b, sizeof b, "%.*f", d < 0 ? 0 : d > 15 ? 15 : d, num(a[0], "the value")); return str_v(b); }
F(f_pad) {
    Value t = to_text(a[0]);
    long long w = whole(a[1], "the width");
    const char *with = n > 2 ? textof(a[2], "the filling") : " ";
    int miss = llabs(w) - text_len(t.s);
    if (miss <= 0 || !*with || miss > 1000000) return t;
    Buf b = { 0 };
    if (w > 0) put_n(&b, t.s->s, t.s->len);
    for (int i = 0; i < miss; i++) put_n(&b, with, 1);
    if (w < 0) put_n(&b, t.s->s, t.s->len);
    drop(t);
    Value r = str_n(b.s, b.n);
    free(b.s);
    return r;
}

static List *lst(Value v) { if (v.t != T_LIST) zs_fail("this needs a list, not %s", kind(v.t)); return v.l; }
static Map *mp(Value v) { if (v.t != T_MAP) zs_fail("this needs a map, not %s", kind(v.t)); return v.m; }
F(f_push) { lst(a[0]); for (int i = 1; i < n; i++) list_add(a[0], keep(a[i])); return keep(a[0]); }
F(f_pop) { U; List *l = lst(a[0]); if (!l->n) zs_fail("the list is empty, so there is nothing to POP"); return l->v[--l->n]; }
F(f_insert) { U; List *l = lst(a[0]); long long i = whole(a[1], "the index"); if (i < 0 || i > l->n) zs_fail("%lld is outside the list", i); list_add(a[0], NILV); memmove(l->v + i + 1, l->v + i, sizeof(Value) * (l->n - 1 - i)); l->v[i] = keep(a[2]); return keep(a[0]); }
F(f_remove) {
    U;
    if (a[0].t == T_MAP) { Value k = to_text(a[1]); int i = map_find(a[0].m, k.s->s); drop(k); if (i < 0) return NILV; Value v = keep(a[0].m->p[i].v); map_cut(a[0].m, i); return v; }
    List *l = lst(a[0]);
    int i = spot(a[1], l->n, "list");
    Value v = l->v[i];
    memmove(l->v + i, l->v + i + 1, sizeof(Value) * (--l->n - i));
    return v;
}
static Value sorter;
static int by_value(const void *x, const void *y) {
    if (sorter.t != T_FUNC) return compare(*(const Value *)x, *(const Value *)y);
    Value v[2] = { *(const Value *)x, *(const Value *)y }, r = call_value(sorter, v, 2);
    double d = num(r, "what the sort function gives back");
    return d < 0 ? -1 : d > 0;
}
static void merge(Value *v, Value *t, int n) {          /* keeps equal things in order */
    if (n < 2) return;
    int h = n / 2, i = 0, j = h, k = 0;
    merge(v, t, h);
    merge(v + h, t, n - h);
    while (i < h && j < n) t[k++] = by_value(&v[j], &v[i]) < 0 ? v[j++] : v[i++];
    while (i < h) t[k++] = v[i++];
    memcpy(v, t, sizeof(Value) * k);
}
F(f_sort) { List *l = lst(a[0]); sorter = n > 1 ? a[1] : NILV; Value *t = mem(sizeof(Value) * l->n); merge(l->v, t, l->n); free(t); return keep(a[0]); }
F(f_reverse) { U; List *l = lst(a[0]); for (int i = 0, j = l->n - 1; i < j; i++, j--) { Value t = l->v[i]; l->v[i] = l->v[j]; l->v[j] = t; } return keep(a[0]); }
F(f_shuffle) { U; List *l = lst(a[0]); for (int i = l->n - 1; i > 0; i--) { int j = rnd() * (i + 1); Value t = l->v[i]; l->v[i] = l->v[j]; l->v[j] = t; } return keep(a[0]); }
F(f_pick) { U; List *l = lst(a[0]); if (!l->n) zs_fail("the list is empty"); return keep(l->v[(int)(rnd() * l->n)]); }
F(f_range) {
    double from = n > 1 ? num(a[0], "the start") : 0, to = num(a[n > 1], "the end"), st = n > 2 ? num(a[2], "the step") : 1;
    if (st == 0 || (to - from) / st > 50000000) zs_fail("that range is too long");
    Value r = list_new(), s = n > 2 ? a[2] : INTV(1);
    for (Value i = n > 1 ? a[0] : INTV(0); st > 0 ? num(i, "") < to : num(i, "") > to; i = math(O_ADD, i, s)) list_add(r, i);
    return r;
}
F(f_sum) { U; List *l = lst(a[0]); Value r = INTV(0); for (int i = 0; i < l->n; i++) { num(l->v[i], "everything in the list"); r = math(O_ADD, r, l->v[i]); } return r; }
static Value copy(Value v);
F(f_fill) { U; long long k = whole(a[0], "the length"); if (k > 50000000) zs_fail("that list is too long"); Value r = list_new(); for (long long i = 0; i < k; i++) list_add(r, copy(a[1])); return r; }
static Value copy(Value v) {
    Value r;
    if (v.t == T_LIST) { r = list_new(); for (int i = 0; i < v.l->n; i++) list_add(r, copy(v.l->v[i])); return r; }
    if (v.t == T_MAP) { r = map_new(); for (int i = 0; i < v.m->n; i++) map_set(r, v.m->p[i].k->s, copy(v.m->p[i].v)); return r; }
    return keep(v);
}
F(f_copy) { U; return copy(a[0]); }
F(f_keys) { U; Map *m = mp(a[0]); Value r = list_new(); for (int i = 0; i < m->n; i++) list_add(r, keep((Value){ .t = T_STR, .s = m->p[i].k })); return r; }
F(f_typeof) { U; return str_v(kind(a[0].t)); }

static const char *path_of(Value v) {
    static char b[4][1200];
    static int k;
    const char *s = textof(v, "the file name");
    k = (k + 1) & 3;
    if (s[0] == '~' && (s[1] == '/' || !s[1])) snprintf(b[k], sizeof b[k], "%s%s", home_dir(), s + 1);
    else snprintf(b[k], sizeof b[k], "%s", s);
    return b[k];
}
static Value read_all(const char *p) {
    FILE *f = fopen(p, "rb");
    struct stat st;
    if (!f || (fstat(fileno(f), &st) == 0 && S_ISDIR(st.st_mode))) { if (f) fclose(f); zs_fail("can't read the file %s", p); }
    Buf b = { 0 };
    char t[16384];
    size_t k;
    put_s(&b, "");
    while ((k = fread(t, 1, sizeof t, f)) > 0) put_n(&b, t, k);
    fclose(f);
    Value r = str_n(b.s, b.n);
    free(b.s);
    return r;
}
F(f_read) { U; return read_all(path_of(a[0])); }
F(f_lines) { U; Value t = read_all(path_of(a[0])), r = list_new(); char *s = t.s->s; while (*s) { char *e = strchr(s, '\n'); int k = e ? e - s : (int)strlen(s); list_add(r, str_n(s, k && s[k - 1] == '\r' ? k - 1 : k)); if (!e) break; s = e + 1; } drop(t); return r; }
static Value put_file(Value *a, const char *mode) { const char *p = path_of(a[0]); FILE *f = fopen(p, mode); if (!f) zs_fail("can't write the file %s", p); Value t = to_text(a[1]); fwrite(t.s->s, 1, t.s->len, f); drop(t); if (fclose(f)) zs_fail("could not finish writing %s (is the disk full?)", p); return NILV; }
F(f_write) { U; return put_file(a, "wb"); }
F(f_append) { U; return put_file(a, "ab"); }
F(f_exists) { U; return INTV(!access(path_of(a[0]), F_OK)); }
F(f_isdir) { U; struct stat s; return INTV(!stat(path_of(a[0]), &s) && S_ISDIR(s.st_mode)); }
F(f_size) { U; struct stat s; if (stat(path_of(a[0]), &s)) zs_fail("there is no file %s", path_of(a[0])); return INTV(s.st_size); }
F(f_files) {
    DIR *d = opendir(n ? path_of(a[0]) : ".");
    struct dirent *e;
    if (!d) zs_fail("can't open the folder %s", n ? path_of(a[0]) : ".");
    Value r = list_new();
    while ((e = readdir(d))) if (e->d_name[0] != '.') list_add(r, str_v(e->d_name));
    closedir(d);
    sorter = NILV;
    Value *t = mem(sizeof(Value) * r.l->n);
    merge(r.l->v, t, r.l->n);
    free(t);
    return r;
}
F(f_mkdir) { U; const char *p = path_of(a[0]); struct stat s; if (mkdir(p, 0755) && (stat(p, &s) || !S_ISDIR(s.st_mode))) zs_fail("can't make the folder %s", p); return NILV; }
F(f_trash) { U; char full[1200]; const char *p = path_of(a[0]); if (!full_path(p, full, sizeof full) || !file_trash(full)) zs_fail("can't put %s in the trash", p); return NILV; }
F(f_move) { U; if (rename(path_of(a[0]), path_of(a[1]))) zs_fail("can't move %s to %s", path_of(a[0]), path_of(a[1])); return NILV; }
F(f_copyfile) { U; Value t = read_all(path_of(a[0])); const char *p = path_of(a[1]); FILE *f = fopen(p, "wb"); if (!f) zs_fail("can't write the file %s", p); fwrite(t.s->s, 1, t.s->len, f); fclose(f); drop(t); return NILV; }

void zs_flush(void) { fflush(stdout); }
F(f_out) { for (int i = 0; i < n; i++) { Value t = to_text(a[i]); fwrite(t.s->s, 1, t.s->len, stdout); drop(t); } fflush(stdout); return NILV; }
F(f_input) {
    if (n) { Value t = to_text(a[0]); fwrite(t.s->s, 1, t.s->len, stdout); drop(t); }
    fflush(stdout);
    char *l = NULL;
    size_t cap = 0;
    ssize_t k = getline(&l, &cap, stdin);
    if (k < 0) { free(l); return NILV; }
    while (k && (l[k - 1] == '\n' || l[k - 1] == '\r')) k--;
    Value r = str_n(l, k);
    free(l);
    return r;
}
F(f_clear) { U; fputs("\033[2J\033[H", stdout); fflush(stdout); return NILV; }
F(f_color) {
    static const int ansi[] = { 30, 34, 32, 36, 31, 35, 33, 37, 90, 94, 92, 96, 91, 95, 93, 97 };
    if (!n) { fputs("\033[0m", stdout); return NILV; }
    printf("\033[%dm", ansi[whole(a[0], "the colour") & 15]);
    if (n > 1) printf("\033[%dm", ansi[whole(a[1], "the background") & 15] + 10);
    return NILV;
}
F(f_at) { U; printf("\033[%lld;%lldH", whole(a[1], "y") + 1, whole(a[0], "x") + 1); return NILV; }
F(f_time) { U; return INTV(time(NULL)); }
F(f_clock) { U; static long t0; long t = z_ms(); if (!t0) t0 = t; return INTV(t - t0); }
F(f_date) { char b[200]; time_t t = n > 1 ? whole(a[1], "the time") : time(NULL); if (!strftime(b, sizeof b, n ? textof(a[0], "the pattern") : "%Y-%m-%d %H:%M:%S", localtime(&t))) b[0] = 0; return str_v(b); }
F(f_run) {
    U;
    fflush(stdout);
    FILE *p = popen(textof(a[0], "the command"), "r");
    if (!p) zs_fail("can't run that");
    Buf b = { 0 };
    char t[4096];
    size_t k;
    put_s(&b, "");
    while ((k = fread(t, 1, sizeof t, p)) > 0) put_n(&b, t, k);
    pclose(p);
    while (b.n && b.s[b.n - 1] == '\n') b.n--;
    Value r = str_n(b.s, b.n);
    free(b.s);
    return r;
}
F(f_exit) { fflush(stdout); exit(n ? (int)whole(a[0], "the code") : 0); }
F(f_env) { U; const char *s = getenv(textof(a[0], "the name")); return s ? str_v(s) : str_v(""); }
F(f_fail) { U; Value t = to_text(a[0]); zs_fail("%s", t.s->s); }

static const Builtin core[] = {
    { "ABS", f_abs, 1, 1, "ABS(number)" }, { "MIN", f_min, 1, 99, "MIN(a, b, ...) or MIN(list)" }, { "MAX", f_max, 1, 99, "MAX(a, b, ...) or MAX(list)" }, { "ROUND", f_round, 1, 2, "ROUND(number) or ROUND(number, digits)" },
    { "FLOOR", f_floor, 1, 1, "FLOOR(number)" }, { "CEIL", f_ceil, 1, 1, "CEIL(number)" }, { "SQRT", f_sqrt, 1, 1, "SQRT(number)" }, { "SIN", f_sin, 1, 1, "SIN(angle)" }, { "COS", f_cos, 1, 1, "COS(angle)" },
    { "TAN", f_tan, 1, 1, "TAN(angle)" }, { "ATAN", f_atan, 1, 2, "ATAN(number) or ATAN(y, x)" }, { "LOG", f_log, 1, 1, "LOG(number)" }, { "LOG10", f_log10, 1, 1, "LOG10(number)" }, { "EXP", f_exp, 1, 1, "EXP(number)" },
    { "DIV", f_div, 2, 2, "DIV(a, b)" }, { "XOR", f_xor, 2, 2, "XOR(a, b)" }, { "SIGN", f_sign, 1, 1, "SIGN(number)" }, { "CLAMP", f_clamp, 3, 3, "CLAMP(value, lowest, highest)" },
    { "RAND", f_rand, 0, 2, "RAND(), RAND(n) or RAND(from, to)" }, { "SEED", f_seed, 1, 1, "SEED(number)" },
    { "LEN", f_len, 1, 1, "LEN(text, list or map)" }, { "UPPER", f_upper, 1, 1, "UPPER(text)" }, { "LOWER", f_lower, 1, 1, "LOWER(text)" }, { "TRIM", f_trim, 1, 1, "TRIM(text)" }, { "SPLIT", f_split, 1, 2, "SPLIT(text) or SPLIT(text, separator)" },
    { "JOIN", f_join, 1, 2, "JOIN(list, separator)" }, { "FIND", f_find, 2, 3, "FIND(text or list, what)" }, { "HAS", f_has, 2, 2, "HAS(text, list or map, what)" }, { "REPLACE", f_replace, 3, 3, "REPLACE(text, old, new)" },
    { "SLICE", f_slice, 2, 3, "SLICE(text or list, start, count)" }, { "CHR", f_chr, 1, 1, "CHR(number)" }, { "ORD", f_ord, 1, 1, "ORD(letter)" }, { "STARTS", f_starts, 2, 2, "STARTS(text, start)" }, { "ENDS", f_ends, 2, 2, "ENDS(text, end)" },
    { "FORMAT", f_format, 2, 2, "FORMAT(number, digits)" }, { "PAD", f_pad, 2, 3, "PAD(value, width)" },
    { "PUSH", f_push, 2, 99, "PUSH(list, value)" }, { "POP", f_pop, 1, 1, "POP(list)" }, { "INSERT", f_insert, 3, 3, "INSERT(list, index, value)" }, { "REMOVE", f_remove, 2, 2, "REMOVE(list, index) or REMOVE(map, name)" },
    { "SORT", f_sort, 1, 2, "SORT(list) or SORT(list, function)" }, { "REVERSE", f_reverse, 1, 1, "REVERSE(list)" }, { "SHUFFLE", f_shuffle, 1, 1, "SHUFFLE(list)" }, { "PICK", f_pick, 1, 1, "PICK(list)" },
    { "RANGE", f_range, 1, 3, "RANGE(n), RANGE(from, to) or RANGE(from, to, step)" }, { "SUM", f_sum, 1, 1, "SUM(list)" }, { "FILL", f_fill, 2, 2, "FILL(count, value)" }, { "COPY", f_copy, 1, 1, "COPY(value)" }, { "KEYS", f_keys, 1, 1, "KEYS(map)" },
    { "TYPEOF", f_typeof, 1, 1, "TYPEOF(value)" },
    { "READ", f_read, 1, 1, "READ(file)" }, { "LINES", f_lines, 1, 1, "LINES(file)" }, { "WRITE", f_write, 2, 2, "WRITE(file, text)" }, { "APPEND", f_append, 2, 2, "APPEND(file, text)" }, { "EXISTS", f_exists, 1, 1, "EXISTS(file)" },
    { "ISFOLDER", f_isdir, 1, 1, "ISFOLDER(name)" }, { "SIZE", f_size, 1, 1, "SIZE(file)" }, { "FILES", f_files, 0, 1, "FILES(folder)" }, { "MAKEFOLDER", f_mkdir, 1, 1, "MAKEFOLDER(name)" }, { "TRASH", f_trash, 1, 1, "TRASH(file)" },
    { "MOVEFILE", f_move, 2, 2, "MOVEFILE(from, to)" }, { "COPYFILE", f_copyfile, 2, 2, "COPYFILE(from, to)" },
    { "OUT", f_out, 1, 99, "OUT(value)" }, { "INPUT", f_input, 0, 1, "INPUT(question)" }, { "CLEAR", f_clear, 0, 0, "CLEAR()" }, { "COLOR", f_color, 0, 2, "COLOR(text colour, background)" }, { "AT", f_at, 2, 2, "AT(x, y)" },
    { "TIME", f_time, 0, 0, "TIME()" }, { "CLOCK", f_clock, 0, 0, "CLOCK()" }, { "DATE", f_date, 0, 2, "DATE(pattern)" }, { "RUN", f_run, 1, 1, "RUN(command)" }, { "EXIT", f_exit, 0, 1, "EXIT(code)" }, { "ENV", f_env, 1, 1, "ENV(name)" },
    { "FAIL", f_fail, 1, 1, "FAIL(message)" }, { NULL, NULL, 0, 0, NULL } };

static const Builtin *builtin(const char *s) {
    for (int k = 0; k < 2; k++) for (const Builtin *b = k ? zs_api : core; b->name; b++) if (!strcmp(b->name, s)) return b;
    return NULL;
}

/* How different two words are, for "did you mean". */
static int apart(const char *a, const char *b) {
    int d[40][40], p = strlen(a), q = strlen(b);
    if (p > 38 || q > 38) return 99;
    for (int i = 0; i <= p; i++) for (int j = 0; j <= q; j++) {
        if (!i || !j) { d[i][j] = i + j; continue; }
        int c = d[i - 1][j - 1] + (toupper((unsigned char)a[i - 1]) != toupper((unsigned char)b[j - 1]));
        if (d[i - 1][j] + 1 < c) c = d[i - 1][j] + 1;
        if (d[i][j - 1] + 1 < c) c = d[i][j - 1] + 1;
        d[i][j] = c;
    }
    return d[p][q];
}

static void connect_calls(void) {
    for (int i = 0; i < ncalls; i++) {
        Node *c = calls[i];
        int f = func_find(c->s);
        at_line = c->line;
        if (c->a->op == N_LOCAL) { c->op = N_CALLV; continue; }
        if (f >= 0) { c->op = N_CALL; c->slot = f; continue; }
        const Builtin *b = builtin(c->s);
        if (b) {
            if (c->n < b->min || c->n > b->max) zs_fail("%s is used like this: %s", b->name, b->how);
            c->op = N_NATIVE;
            c->f = b->f;
            continue;
        }
        if (globals[c->a->slot].made || gset[c->a->slot]) { c->op = N_CALLV; continue; }
        const char *best = NULL;
        int bd = 3;
        for (int k = 0; k < nfuncs; k++) { int d = apart(funcs[k].name, c->s); if (d < bd) { bd = d; best = funcs[k].name; } }
        for (int k = 0; k < 2; k++) for (const Builtin *q = k ? zs_api : core; q->name; q++) { int d = apart(q->name, c->s); if (d < bd) { bd = d; best = q->name; } }
        if (best) zs_fail("there is no function called %s. Did you mean %s?", c->s, best);
        zs_fail("there is no function called %s", c->s);
    }
    ncalls = 0;
}

static void constant(const char *s, Value v) { int i = global_new(s, 0, 1); gval[i] = v; gset[i] = 1; }

static void prepare(void) {
    static const char *const col[] = { "BLACK", "BLUE", "GREEN", "CYAN", "RED", "PURPLE", "BROWN", "LGRAY", "DGRAY", "LBLUE", "LGREEN", "LCYAN", "LRED", "LPURPLE", "YELLOW", "WHITE" };
    stack = malloc(sizeof(Value) * 2010000);
    sp = stack_end = stack;
    rs ^= (unsigned long long)time(NULL) * 1000003ULL ^ ((unsigned long long)getpid() << 32) ^ (unsigned long long)z_ms();
    if (!rs) rs = 1;
    for (int i = 0; i < 16; i++) constant(col[i], INTV(i));
    constant("NONE", INTV(-1));
    constant("PI", FLOATV(M_PI));
    Value l = list_new();
    for (int i = 0; i < zs_argc; i++) list_add(l, str_v(zs_argv[i]));
    constant("ARGS", l);
    Value none[1];
    f_clock(none, 0);
}

static void tell(const char *file, const char *text) {
    fflush(stdout);
    if (!isatty(2) && !isatty(1) && getenv("DISPLAY") && getenv("ZIG_FROM_MENU")) {
        char m[1000];
        snprintf(m, sizeof m, "%s stopped at line %d:\n\n%s", file, at_line & 0xFFFFF, message);
        zs_close();
        ask("Ziggurat Script", "studio", m, "OK", NULL, NULL);
    }
    int colour = isatty(2), f = at_line >> 20;
    if (f) { file = imported[f]; at_line &= 0xFFFFF; text = NULL; }
    fprintf(stderr, "%s%s:%d: %s%s\n", colour ? "\033[31m" : "", file, at_line, message, colour ? "\033[0m" : "");
    if (!text) return;
    for (int i = 1; i < at_line && text; i++) { text = strchr(text, '\n'); if (text) text++; }
    if (text && *text) fprintf(stderr, "    %.*s\n", (int)strcspn(text, "\n"), text);
}

/* Typing line by line: zs without a file. */
static int talk(void) {
    char *l = NULL;
    size_t cap = 0;
    Buf b = { 0 };
    int tty = isatty(0);
    if (tty) printf("\033[33mZiggurat Script\033[0m  Type a line and press Enter. EXIT(); leaves.\n");
    put_s(&b, "");
    for (;;) {
        if (tty) { printf(b.n ? "\033[90m... \033[0m" : "\033[34mzs> \033[0m"); fflush(stdout); }
        if (getline(&l, &cap, stdin) < 0) { if (tty) puts(""); return 0; }
        size_t e = strlen(l);                   /* here the ; at the end of a line may be left out */
        while (e && isspace((unsigned char)l[e - 1])) e--;
        static const char *const heads[] = { "IF", "ELSE", "WHILE", "FOR", "REPEAT", "FUNC", "TRY", "CATCH" };
        int head = 0;
        const char *w = l;
        while (*w == ' ' || *w == '\t' || *w == '}') w++;
        for (int i = 0; i < 8; i++) head |= !strncmp(w, heads[i], strlen(heads[i]));
        put_n(&b, l, e);
        if (e && !head && (isalnum((unsigned char)l[e - 1]) || strchr("\"')]_", l[e - 1]))) put_s(&b, ";");
        put_s(&b, "\n");
        int open = 0, quote = 0;
        for (char *p = b.s; *p; p++) { if (quote) { if (*p == '\\' && p[1]) p++; else if (*p == quote || *p == '\n') quote = 0; } else if (*p == '"') quote = *p; else if (*p == '{' || *p == '(' || *p == '[') open++; else if (*p == '}' || *p == ')' || *p == ']') open--; }
        if (open > 0) continue;
        int k = b.n;
        while (k && isspace((unsigned char)b.s[k - 1])) k--;
        if (!k) { b.n = 0; b.s[0] = 0; continue; }
        if (b.s[k - 1] != ';' && b.s[k - 1] != '}') { b.n = k; b.s[k] = 0; put_s(&b, ";"); }
        jmp_buf j;
        catcher = &j;
        if (!setjmp(j)) {
            Node *top = calloc(1, sizeof *top);
            top->op = N_BLOCK;
            cur = -1;
            loop_deep = ncalls = deep = depth = 0;
            sp = stack_end = stack;
            tok = NULL;
            read_code(b.s, top);
            connect_calls();
            for (int i = 0; i < top->n; i++) {
                Node *s = top->l[i];
                if (s->op == N_EXPR) { Value v = eval(s->a); if (v.t != T_NIL) { Buf o = { 0 }; show(&o, v, 1, 0); puts(o.s); free(o.s); } drop(v); }
                else run(s);
            }
            fflush(stdout);
        } else { fflush(stdout); fprintf(stderr, "\033[31m%s\033[0m\n", message); }
        b.n = 0;
        b.s[0] = 0;
    }
}

static int start(int argc, char **argv);
static struct { int argc; char **argv; int code; } job;
static void *start_thread(void *u) { (void)u; job.code = start(job.argc, job.argv); zs_finish(); return NULL; }

int zs_main(int argc, char **argv) {            /* on a thread with a big stack, for functions that call themselves a lot */
    pthread_attr_t at_;
    pthread_t t;
    job.argc = argc;
    job.argv = argv;
    pthread_attr_init(&at_);
    pthread_attr_setstacksize(&at_, (size_t)400 << 20);
    if (pthread_create(&t, &at_, start_thread, NULL)) return start(argc, argv);
    pthread_join(t, NULL);
    return job.code;
}

static int start(int argc, char **argv) {
    const char *volatile file = NULL;
    char *volatile text = NULL;
    volatile int check = 0;
    jmp_buf j;
    if (argc > 1 && (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h"))) {
        puts("zs program.zs [values]   run a program\nzs                       type line by line\nzs -e 'PRINT 1 + 2;'     run one line\nzs --check program.zs    look for mistakes without running it\nzs --list                all built-in functions");
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--list")) { for (int k = 0; k < 2; k++) for (const Builtin *b = k ? zs_api : core; b->name; b++) puts(b->how); return 0; }
    if (argc > 1 && !strcmp(argv[1], "--check")) { check = 1; argv++; argc--; }
    if (argc < 2) { zs_argc = 0; catcher = &j; if (!setjmp(j)) prepare(); return talk(); }
    if (!strcmp(argv[1], "-e") && argc > 2) { file = "line"; text = strdup(argv[2]); zs_argc = argc - 3; zs_argv = argv + 3; }
    else {
        file = argv[1];
        zs_argc = argc - 2;
        zs_argv = argv + 2;
        FILE *f = fopen(file, "rb");
        if (!f) { fprintf(stderr, "zs: can't open %s\n", file); return 2; }
        size_t n = 0, cap = 65536, r;
        char *t = malloc(cap + 1);
        while ((r = fread(t + n, 1, cap - n, f)) > 0) { n += r; if (n == cap) t = realloc(t, (cap *= 2) + 1); }
        t[n] = 0;
        text = t;
        fclose(f);
        const char *s = strrchr(file, '/');
        script_dir = s ? strndup(file, s - file) : strdup(".");
    }
    catcher = &j;
    if (setjmp(j)) { const char *s = strrchr(file, '/'); tell(s ? s + 1 : file, text); return 1; }
    prepare();
    Node *top = calloc(1, sizeof *top);
    top->op = N_BLOCK;
    read_code(text, top);
    connect_calls();
    if (check) { puts("No mistakes found."); return 0; }
    run(top);
    fflush(stdout);
    return 0;
}

/* For Ziggurat Studio: colours for a line, and how a function is used. */
const char *zs_usage(const char *name) { const Builtin *b = builtin(name); return b ? b->how : NULL; }
const char *zs_function(int i) {
    int n = sizeof core / sizeof *core - 1, k = 0;
    if (i < n) return core[i].how;
    while (zs_api[k].name && k < i - n) k++;
    return zs_api[k].name ? zs_api[k].how : NULL;
}
void zs_paint(const char *s, int n, uint8_t *c, int *state) {
    for (int i = 0; i < n;) {
        if (*state) { c[i] = GREEN; if (s[i] == '*' && s[i + 1] == '/') { c[i + 1] = GREEN; i += 2; *state = 0; } else i++; continue; }
        if (s[i] == '/' && s[i + 1] == '/') { memset(c + i, GREEN, n - i); return; }
        if (s[i] == '/' && s[i + 1] == '*') { c[i] = c[i + 1] = GREEN; i += 2; *state = 1; continue; }
        if (s[i] == '"') { int j = i + 1; while (j < n && s[j] != '"') j += s[j] == '\\' && j + 1 < n ? 2 : 1; if (j < n) j++; if (j > n) j = n; memset(c + i, BROWN, j - i); i = j; continue; }
        if (isdigit((unsigned char)s[i])) { while (i < n && (isalnum((unsigned char)s[i]) || s[i] == '.')) c[i++] = RED; continue; }
        if (isalpha((unsigned char)s[i]) || s[i] == '_') {
            char w[40];
            int j = i, k = 0;
            while (j < n && (isalnum((unsigned char)s[j]) || s[j] == '_')) { if (k < 39) w[k++] = s[j]; j++; }
            w[k] = 0;
            int col = BLUE;
            for (k = 0; keys[k]; k++) if (!strcmp(keys[k], w)) col = PURPLE;
            if (col == BLUE && isupper((unsigned char)w[0]) && builtin(w)) col = CYAN;
            memset(c + i, col, j - i);
            i = j;
            continue;
        }
        c[i++] = BLUE;
    }
}
