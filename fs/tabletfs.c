/* TabletFS: a file system that works like a shelf of clay tablets. Nothing is ever changed or erased: every write adds
 * a new record at the end, with a checksum. So a crash can only spoil the very last record, damage is always noticed,
 * and the past stays readable: you can open the shelf as it was at any earlier moment.
 *
 *   tabletfs make shelf.tab                       a new, empty shelf
 *   tabletfs mount shelf.tab folder               use it (fusermount3 -u folder closes it)
 *   tabletfs mount shelf.tab folder "2026-12-30 14:00"    look at it as it was back then
 *   tabletfs history shelf.tab [/path]            what happened, and when
 *   tabletfs check shelf.tab                      reads every record and compares its checksum
 *   tabletfs compact shelf.tab                    throws the past away to save space
 *
 * This is a prototype to learn from. How it works is explained in docs/TABLETFS.md. */
#define FUSE_USE_VERSION 31
#include <errno.h>
#include <fcntl.h>
#include <fuse3/fuse.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAGIC 0x544C4254u                       /* "TBLT" */
enum { NODE = 1, DATA = 2, GONE = 3 };
typedef struct {                                /* 72 bytes in front of every record */
    uint32_t magic, crc;
    uint16_t type, namelen;
    uint32_t mode, uid, gid;
    uint64_t ino, parent, off, len, size;       /* DATA: where in the file and how much. NODE: the file's size */
    int64_t time;                               /* nanoseconds since 1970 */
} Rec;
_Static_assert(sizeof(Rec) == 72, "the record header must stay 72 bytes");

typedef struct { uint64_t off, len, at; } Part;             /* a piece of a file and where it is on the shelf */
typedef struct Node { uint64_t ino, parent, size; uint32_t mode, uid, gid; int64_t time; char *name; Part *p; int np, cap, gone, nkid, capkid; struct Node **kid; struct Node *next; } Node;
enum { HASH = 65536 };
static Node *table[HASH], *root;
static uint64_t next_ino = 2, end;              /* end: where the next record goes */
static int shelf = -1, past;                    /* past: looking at an earlier moment, so nothing can be written */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;

static uint32_t crc_table[256];
static uint32_t crc(uint32_t c, const void *b, size_t n) {
    const unsigned char *p = b;
    if (!crc_table[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t x = i; for (int k = 0; k < 8; k++) x = x & 1 ? x >> 1 ^ 0x82F63B78u : x >> 1; crc_table[i] = x; }
    c = ~c;
    while (n--) c = crc_table[(c ^ *p++) & 255] ^ c >> 8;
    return ~c;
}
static int64_t now(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 1000000000LL + t.tv_nsec; }
static uint64_t round8(uint64_t n) { return (n + 7) & ~7ULL; }

/* ------------------------------------------------------------- the picture of the shelf in memory */
static Node *find(uint64_t ino) { for (Node *n = table[ino % HASH]; n; n = n->next) if (n->ino == ino) return n; return NULL; }
static Node *make(uint64_t ino) {
    Node *n = find(ino);
    if (n) return n;
    n = calloc(1, sizeof *n);
    n->ino = ino;
    n->next = table[ino % HASH];
    table[ino % HASH] = n;
    if (ino >= next_ino) next_ino = ino + 1;
    return n;
}
static void leave_parent(Node *n) {
    Node *p = find(n->parent);
    for (int i = 0; p && i < p->nkid; i++) if (p->kid[i] == n) { p->kid[i] = p->kid[--p->nkid]; return; }
}
static void join_parent(Node *n) {
    Node *p = find(n->parent);
    if (!p || n == p) return;
    if (p->nkid == p->capkid) p->kid = realloc(p->kid, sizeof *p->kid * (p->capkid = p->capkid * 2 + 8));
    p->kid[p->nkid++] = n;
}
static void add_part(Node *n, Part x) {
    if (n->np == n->cap) n->p = realloc(n->p, sizeof *n->p * (n->cap = n->cap * 2 + 8));
    n->p[n->np++] = x;
}
/* Later pieces win over earlier ones. Cuts [off, off + len) out of what is there. */
static void cut(Node *n, uint64_t off, uint64_t len) {
    uint64_t e = off + len;
    for (int i = 0; i < n->np; i++) {
        Part *q = &n->p[i];
        uint64_t qe = q->off + q->len;
        if (qe <= off || q->off >= e) continue;
        if (q->off < off && qe > e) { Part tail = { e, qe - e, q->at + (e - q->off) }; q->len = off - q->off; add_part(n, tail); return; }
        if (q->off < off) q->len = off - q->off;
        else if (qe > e) { q->at += e - q->off; q->len = qe - e; q->off = e; }
        else { n->p[i--] = n->p[--n->np]; }
    }
}

static void learn(const Rec *r, const char *name, uint64_t data_at) {
    Node *n;
    switch (r->type) {
    case NODE:
        n = make(r->ino);
        if (n->name) leave_parent(n);
        n->parent = r->parent;
        free(n->name);
        n->name = strndup(name, r->namelen);
        n->mode = r->mode; n->uid = r->uid; n->gid = r->gid; n->time = r->time;
        if (r->size < n->size) cut(n, r->size, n->size - r->size);
        n->size = r->size;
        n->gone = 0;
        join_parent(n);
        break;
    case DATA:
        n = make(r->ino);
        cut(n, r->off, r->len);
        add_part(n, (Part){ r->off, r->len, data_at });
        if (r->off + r->len > n->size) n->size = r->off + r->len;
        n->time = r->time;
        break;
    case GONE:
        n = find(r->ino);
        if (n) { leave_parent(n); n->gone = 1; n->np = 0; n->size = 0; }
        break;
    }
}

/* Adds a record to the shelf. Only after it is written does the picture in memory change. */
static int put(Rec *r, const char *name, const void *data) {
    static const char zero[8];
    if (past) return -EROFS;
    r->magic = MAGIC;
    r->crc = 0;
    r->time = now();
    uint64_t body = r->type == DATA ? r->len : r->namelen, at = end;
    r->crc = crc(crc(0, r, sizeof *r), r->type == DATA ? data : name, body);
    if (pwrite(shelf, r, sizeof *r, at) != sizeof *r) return -EIO;
    ssize_t k = pwrite(shelf, r->type == DATA ? data : name, body, at + sizeof *r);
    if (k != (ssize_t)body) return errno == ENOSPC ? -ENOSPC : -EIO;
    if (round8(body) != body && pwrite(shelf, zero, round8(body) - body, at + sizeof *r + body) < 0) return -EIO;
    end = at + sizeof *r + round8(body);
    learn(r, name, at + sizeof *r);
    return 0;
}
static int put_node(Node *n, uint64_t parent, const char *name, uint32_t mode, uint32_t uid, uint32_t gid, uint64_t size) {
    Rec r = { .type = NODE, .namelen = strlen(name), .mode = mode, .uid = uid, .gid = gid, .ino = n ? n->ino : next_ino, .parent = parent, .size = size };
    char copy[1024];
    snprintf(copy, sizeof copy, "%s", name);
    return put(&r, copy, NULL);
}

/* Reads the shelf from the start. Stops at the first record that isn't whole: that is where a crash happened. */
typedef void (*Look)(const Rec *, const char *, uint64_t at, int good);
static int open_shelf(const char *file, int write, int64_t until, int check_data, Look look) {
    char head[16], name[1100];
    shelf = open(file, (write ? O_RDWR : O_RDONLY) | O_CLOEXEC);
    if (shelf < 0) { perror(file); return 0; }
    if (pread(shelf, head, 16, 0) != 16 || memcmp(head, "TABLETFS\0\0\0\1", 12)) { fprintf(stderr, "%s is not a TabletFS shelf\n", file); return 0; }
    root = make(1);
    root->mode = S_IFDIR | 0755;
    root->uid = getuid();
    root->gid = getgid();
    root->name = strdup("");
    struct stat st;
    fstat(shelf, &st);
    char *buf = NULL;
    size_t cap = 0;
    for (end = 16; end + sizeof(Rec) <= (uint64_t)st.st_size;) {
        Rec r;
        if (pread(shelf, &r, sizeof r, end) != sizeof r || r.magic != MAGIC || r.type < NODE || r.type > GONE || r.namelen > 1000 || r.len > (1u << 30)) break;
        uint64_t body = r.type == DATA ? r.len : r.namelen;
        if (end + sizeof r + body > (uint64_t)st.st_size) break;
        int last = end + sizeof r + round8(body) >= (uint64_t)st.st_size, good = 1;
        if (r.type != DATA || check_data || last) {
            if (body + 1 > cap) buf = realloc(buf, cap = body + 1);
            if (pread(shelf, buf, body, end + sizeof r) != (ssize_t)body) break;
            Rec q = r;
            q.crc = 0;
            good = crc(crc(0, &q, sizeof q), buf, body) == r.crc;
            if (!good && (r.type != DATA || last)) break;
        }
        if (r.type != DATA) { memcpy(name, buf, body); name[body] = 0; } else name[0] = 0;
        if (until && r.time > until) break;
        learn(&r, name, end + sizeof r);
        if (look) look(&r, name, end, good);
        end += sizeof r + round8(body);
    }
    free(buf);
    return 1;
}

/* ------------------------------------------------------------- what the kernel asks for */
static Node *child(Node *d, const char *name, size_t n) { for (int i = 0; i < d->nkid; i++) if (strlen(d->kid[i]->name) == n && !memcmp(d->kid[i]->name, name, n)) return d->kid[i]; return NULL; }
static Node *walk(const char *path) {
    Node *n = root;
    while (n) { while (*path == '/') path++; if (!*path) return n; size_t k = strcspn(path, "/"); if (!S_ISDIR(n->mode)) return NULL; n = child(n, path, k); path += k; }
    return NULL;
}
static Node *parent_of(const char *path, const char **name) {
    const char *s = strrchr(path, '/');
    char p[4096];
    snprintf(p, sizeof p, "%.*s", (int)(s - path), path);
    *name = s + 1;
    return strlen(*name) > 255 ? NULL : walk(p);
}
#define LOCKED(x) pthread_mutex_lock(&mu); int res = (x); pthread_mutex_unlock(&mu); return res

static void fill(const Node *n, struct stat *s) {
    memset(s, 0, sizeof *s);
    s->st_ino = n->ino; s->st_mode = n->mode; s->st_uid = n->uid; s->st_gid = n->gid;
    s->st_nlink = S_ISDIR(n->mode) ? 2 : 1;
    s->st_size = n->size;
    s->st_blocks = (n->size + 511) / 512;
    s->st_mtim.tv_sec = n->time / 1000000000; s->st_mtim.tv_nsec = n->time % 1000000000;
    s->st_atim = s->st_ctim = s->st_mtim;
}
static int do_getattr(const char *p, struct stat *s, struct fuse_file_info *f) { (void)f; pthread_mutex_lock(&mu); Node *n = walk(p); if (n) fill(n, s); pthread_mutex_unlock(&mu); return n ? 0 : -ENOENT; }
static int do_readdir(const char *p, void *b, fuse_fill_dir_t add, off_t o, struct fuse_file_info *f, enum fuse_readdir_flags g) {
    (void)o; (void)f; (void)g;
    pthread_mutex_lock(&mu);
    Node *n = walk(p);
    if (n) { add(b, ".", NULL, 0, 0); add(b, "..", NULL, 0, 0); for (int i = 0; i < n->nkid; i++) { struct stat s; fill(n->kid[i], &s); add(b, n->kid[i]->name, &s, 0, 0); } }
    pthread_mutex_unlock(&mu);
    return n ? 0 : -ENOENT;
}
static int create(const char *p, uint32_t mode, const char *link) {
    const char *name;
    Node *d = parent_of(p, &name);
    if (!d) return -ENOENT;
    if (child(d, name, strlen(name))) return -EEXIST;
    struct fuse_context *c = fuse_get_context();
    uint64_t ino = next_ino;
    int e = put_node(NULL, d->ino, name, mode, c->uid, c->gid, 0);
    if (!e && link) { Rec r = { .type = DATA, .ino = ino, .off = 0, .len = strlen(link) }; e = put(&r, NULL, link); }
    return e;
}
static int do_mkdir(const char *p, mode_t m) { LOCKED(create(p, S_IFDIR | m, NULL)); }
static int do_create(const char *p, mode_t m, struct fuse_file_info *f) { (void)f; LOCKED(create(p, S_IFREG | (m & 07777), NULL)); }
static int do_symlink(const char *to, const char *p) { LOCKED(create(p, S_IFLNK | 0777, to)); }

static int look_up(Node *n, char *b, size_t size, uint64_t off) {
    if (off >= n->size) return 0;
    if (off + size > n->size) size = n->size - off;
    memset(b, 0, size);                         /* places that were never written are empty */
    for (int i = 0; i < n->np; i++) {
        Part *q = &n->p[i];
        uint64_t a = q->off > off ? q->off : off, e = q->off + q->len < off + size ? q->off + q->len : off + size;
        if (a >= e) continue;
        if (pread(shelf, b + (a - off), e - a, q->at + (a - q->off)) != (ssize_t)(e - a)) return -EIO;
    }
    return size;
}
/* Before the first look at a piece its checksum is compared, so damaged data is reported instead of shown. */
static int sound(Node *n, uint64_t off, size_t size) {
    static uint64_t fine[4096];                 /* pieces that were checked lately */
    for (int i = 0; i < n->np; i++) {
        Part *q = &n->p[i];
        if (q->off + q->len <= off || q->off >= off + size) continue;
        uint64_t at = q->at;
        if (fine[at / 8 % 4096] == at) continue;
        /* a piece that was cut starts in the middle of its record: look for the record's start */
        Rec r;
        uint64_t h = at - sizeof r;
        for (int back = 0; back < 1 << 18; back++, h -= 8) { if (h < 16) return 1; if (pread(shelf, &r, sizeof r, h) == sizeof r && r.magic == MAGIC && r.type == DATA && r.ino == n->ino && h + sizeof r + r.len >= at + q->len) break; if ((at - sizeof r) & 7) return 1; }
        char *b = malloc(r.len + 1);
        Rec z = r;
        z.crc = 0;
        int ok = pread(shelf, b, r.len, h + sizeof r) == (ssize_t)r.len && crc(crc(0, &z, sizeof z), b, r.len) == r.crc;
        free(b);
        if (!ok) return 0;
        fine[at / 8 % 4096] = at;
    }
    return 1;
}
static int do_read(const char *p, char *b, size_t size, off_t off, struct fuse_file_info *f) {
    (void)f;
    pthread_mutex_lock(&mu);
    Node *n = walk(p);
    int k = !n ? -ENOENT : !sound(n, off, size) ? -EIO : look_up(n, b, size, off);
    pthread_mutex_unlock(&mu);
    return k;
}
static int do_readlink(const char *p, char *b, size_t size) { pthread_mutex_lock(&mu); Node *n = walk(p); int k = n ? look_up(n, b, size - 1, 0) : -ENOENT; if (k >= 0) { b[k] = 0; k = 0; } pthread_mutex_unlock(&mu); return k; }
static int do_write(const char *p, const char *b, size_t size, off_t off, struct fuse_file_info *f) {
    (void)f;
    pthread_mutex_lock(&mu);
    Node *n = walk(p);
    Rec r = { .type = DATA, .ino = n ? n->ino : 0, .off = off, .len = size };
    int e = n ? put(&r, NULL, b) : -ENOENT;
    pthread_mutex_unlock(&mu);
    return e ? e : (int)size;
}
static int change(const char *p, uint32_t mode, int64_t uid, int64_t gid, int64_t size) { Node *n = walk(p); if (!n) return -ENOENT; if (n == root) return past ? -EROFS : 0; return put_node(n, n->parent, n->name, mode ? (n->mode & S_IFMT) | (mode & 07777) : n->mode, uid < 0 ? n->uid : uid, gid < 0 ? n->gid : gid, size < 0 ? n->size : (uint64_t)size); }
/* Opening a file to write it from the start empties it first: the kernel leaves that to us. */
static int do_open(const char *p, struct fuse_file_info *f) { if (past && (f->flags & O_ACCMODE) != O_RDONLY) return -EROFS; if (!(f->flags & O_TRUNC)) return 0; LOCKED(change(p, 0, -1, -1, 0)); }
static int do_truncate(const char *p, off_t s, struct fuse_file_info *f) { (void)f; LOCKED(change(p, 0, -1, -1, s)); }
static int do_chmod(const char *p, mode_t m, struct fuse_file_info *f) { (void)f; LOCKED(change(p, m | 0x80000000u, -1, -1, -1)); }
static int do_chown(const char *p, uid_t u, gid_t g, struct fuse_file_info *f) { (void)f; LOCKED(change(p, 0, u == (uid_t)-1 ? -1 : (int64_t)u, g == (gid_t)-1 ? -1 : (int64_t)g, -1)); }
static int do_utimens(const char *p, const struct timespec t[2], struct fuse_file_info *f) { (void)p; (void)t; (void)f; return past ? -EROFS : 0; }     /* a tablet always carries the time it was made */
static int away(const char *p, int dir) {
    Node *n = walk(p);
    if (!n) return -ENOENT;
    if (dir != !!S_ISDIR(n->mode)) return dir ? -ENOTDIR : -EISDIR;
    if (n->nkid) return -ENOTEMPTY;
    if (n == root) return -EBUSY;
    Rec r = { .type = GONE, .namelen = strlen(n->name), .ino = n->ino, .parent = n->parent };
    char name[1024];
    snprintf(name, sizeof name, "%s", n->name);
    return put(&r, name, NULL);
}
static int do_unlink(const char *p) { LOCKED(away(p, 0)); }
static int do_rmdir(const char *p) { LOCKED(away(p, 1)); }
static int move(const char *from, const char *to, unsigned fl) {
    const char *name;
    Node *n = walk(from), *d = parent_of(to, &name), *old = walk(to);
    if (!n || !d) return -ENOENT;
    if (fl & ~1u) return -EINVAL;
    if (old && (fl & 1)) return -EEXIST;
    for (Node *q = d; q && q != root; q = find(q->parent)) if (q == n) return -EINVAL;
    if (old == n) return 0;
    if (old) { int e = away(to, S_ISDIR(old->mode)); if (e) return e; }
    return put_node(n, d->ino, name, n->mode, n->uid, n->gid, n->size);
}
static int do_rename(const char *a, const char *b, unsigned f) { LOCKED(move(a, b, f)); }
static int do_fsync(const char *p, int d, struct fuse_file_info *f) { (void)p; (void)d; (void)f; return past ? 0 : fdatasync(shelf) ? -EIO : 0; }
static int do_statfs(const char *p, struct statvfs *s) { (void)p; fstatvfs(shelf, s); s->f_namemax = 255; return 0; }
static void *do_init(struct fuse_conn_info *c, struct fuse_config *g) { (void)c; g->use_ino = 1; g->kernel_cache = 0; g->entry_timeout = g->attr_timeout = 0; return NULL; }
static void do_destroy(void *u) { (void)u; if (!past) fdatasync(shelf); }

static const struct fuse_operations ops = { .getattr = do_getattr, .readdir = do_readdir, .mkdir = do_mkdir, .create = do_create, .open = do_open, .symlink = do_symlink, .readlink = do_readlink, .read = do_read, .write = do_write, .truncate = do_truncate,
    .chmod = do_chmod, .chown = do_chown, .utimens = do_utimens, .unlink = do_unlink, .rmdir = do_rmdir, .rename = do_rename, .fsync = do_fsync, .statfs = do_statfs, .init = do_init, .destroy = do_destroy };

/* ------------------------------------------------------------- the commands */
static void when(int64_t t, char *b) { time_t s = t / 1000000000; strftime(b, 40, "%Y-%m-%d %H:%M:%S", localtime(&s)); }
static void path_of(uint64_t ino, char *b, size_t cap) {
    char t[4096];
    b[0] = 0;
    for (Node *n = find(ino); n && n != root; n = find(n->parent)) { snprintf(t, sizeof t, "/%s%s", n->name ? n->name : "?", b); snprintf(b, cap, "%s", t); }
    if (!b[0]) snprintf(b, cap, "/");
}
static long good_n, bad_n;
static const char *only;
static uint64_t said_ino, said_len;
static int64_t said_time;
static void told(const Rec *r, const char *name, uint64_t at, int good) {
    char p[4096], t[40];
    (void)name; (void)at; (void)good;
    path_of(r->ino, p, sizeof p);
    if (only && strcmp(p, only)) return;
    when(r->time, t);
    if (r->type == DATA) { if (r->ino == said_ino && r->time - said_time < 2000000000) { said_len += r->len; said_time = r->time; return; } said_ino = r->ino; said_time = r->time; said_len = r->len; printf("%s  written   %s (%llu bytes and more)\n", t, p, (unsigned long long)r->len); }
    else { said_ino = 0; printf("%s  %s   %s%s\n", t, r->type == GONE ? "removed" : "kept   ", p, r->type == NODE && S_ISDIR(r->mode) ? "/" : ""); }
}
static void judged(const Rec *r, const char *name, uint64_t at, int good) {
    (void)name;
    if (good) { good_n++; return; }
    bad_n++;
    char p[4096], t[40];
    path_of(r->ino, p, sizeof p);
    when(r->time, t);
    printf("damaged: a piece of %s from %s (at byte %llu of the shelf)\n", p, t, (unsigned long long)at);
}

static int64_t moment(const char *s) {
    struct tm t = { .tm_isdst = -1 };
    const char *e = strptime(s, "%Y-%m-%d %H:%M:%S", &t);
    if (!e) { memset(&t, 0, sizeof t); t.tm_isdst = -1; e = strptime(s, "%Y-%m-%d %H:%M", &t); if (e) t.tm_sec = 59; }
    if (!e) { memset(&t, 0, sizeof t); t.tm_isdst = -1; e = strptime(s, "%Y-%m-%d", &t); if (e) { t.tm_hour = 23; t.tm_min = t.tm_sec = 59; } }
    return e ? mktime(&t) * 1000000000LL + 999999999 : -1;
}

/* Folders go first, so that their contents always find them. */
static int copy_out(Node *n, int old, char *buf) {
    if (n != root) {
        Rec r = { .magic = MAGIC, .type = NODE, .namelen = strlen(n->name), .mode = n->mode, .uid = n->uid, .gid = n->gid, .ino = n->ino, .parent = n->parent, .size = n->size, .time = n->time };
        r.crc = crc(crc(0, &r, sizeof r), n->name, r.namelen);
        if (pwrite(shelf, &r, sizeof r, end) != sizeof r || pwrite(shelf, n->name, r.namelen, end + sizeof r) != r.namelen) return 0;
        end += sizeof r + round8(r.namelen);
    }
    for (int i = 0; i < n->np; i++) for (uint64_t o = 0; o < n->p[i].len; o += 1 << 20) {
        uint64_t len = n->p[i].len - o < 1 << 20 ? n->p[i].len - o : 1 << 20;
        if (pread(old, buf, len, n->p[i].at + o) != (ssize_t)len) return 0;
        Rec d = { .magic = MAGIC, .type = DATA, .ino = n->ino, .off = n->p[i].off + o, .len = len, .time = n->time };
        d.crc = crc(crc(0, &d, sizeof d), buf, len);
        if (pwrite(shelf, &d, sizeof d, end) != sizeof d || pwrite(shelf, buf, len, end + sizeof d) != (ssize_t)len) return 0;
        end += sizeof d + round8(len);
    }
    for (int i = 0; i < n->nkid; i++) if (!copy_out(n->kid[i], old, buf)) return 0;
    return 1;
}

static int compact(const char *file) {
    char tmp[4200];
    struct stat a, b;
    if (!open_shelf(file, 0, 0, 1, judged)) return 1;
    if (bad_n) { puts("Not done: first save the good files somewhere else."); return 1; }
    int old = shelf;
    fstat(old, &a);
    snprintf(tmp, sizeof tmp, "%s.new", file);
    shelf = open(tmp, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, a.st_mode & 0777);
    if (shelf < 0 || pwrite(shelf, "TABLETFS\0\0\0\1\0\0\0\0", 16, 0) != 16) { perror(tmp); return 1; }
    end = 16;
    char *buf = malloc(1 << 20);
    if (!copy_out(root, old, buf) || ftruncate(shelf, end) || fsync(shelf) || rename(tmp, file)) { perror("compact"); unlink(tmp); return 1; }
    fstat(shelf, &b);
    printf("%lld KB before, %lld KB now\n", (long long)a.st_size / 1024, (long long)b.st_size / 1024);
    return 0;
}

int main(int argc, char **argv) {
    const char *c = argc > 2 ? argv[1] : "";
    if (!strcmp(c, "make")) {
        int f = open(argv[2], O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (f < 0 || write(f, "TABLETFS\0\0\0\1\0\0\0\0", 16) != 16) { perror(argv[2]); return 1; }
        return close(f);
    }
    if (!strcmp(c, "check")) { if (!open_shelf(argv[2], 0, 0, 1, judged)) return 1; struct stat s; fstat(shelf, &s); if ((uint64_t)s.st_size > end) printf("the last %llu bytes are not a whole record: probably a crash. They are ignored.\n", (unsigned long long)s.st_size - end); printf("%ld records are good, %ld are damaged\n", good_n, bad_n); return bad_n != 0; }
    if (!strcmp(c, "history")) { only = argc > 3 ? argv[3] : NULL; return !open_shelf(argv[2], 0, 0, 0, told); }
    if (!strcmp(c, "compact")) return compact(argv[2]);
    if (!strcmp(c, "mount") && argc > 3) {
        int64_t t = argc > 4 ? moment(argv[4]) : 0;
        if (t < 0) { fprintf(stderr, "Write the moment like this: \"2026-12-30 14:00\"\n"); return 2; }
        past = t != 0;
        if (!open_shelf(argv[2], !past, t, 0, NULL)) return 1;
        if (!past && ftruncate(shelf, end)) {}          /* cut off what a crash left behind */
        char *a[] = { argv[0], argv[3], "-o", past ? "ro,fsname=tabletfs,subtype=tabletfs,default_permissions" : "fsname=tabletfs,subtype=tabletfs,default_permissions", NULL };
        return fuse_main(4, a, &ops, NULL);
    }
    fputs("TabletFS, a file system that never forgets\n  tabletfs make SHELF\n  tabletfs mount SHELF FOLDER [\"2026-12-30 14:00\"]\n  tabletfs history SHELF [/PATH]\n  tabletfs check SHELF\n  tabletfs compact SHELF\n  fusermount3 -u FOLDER closes it again\n", stderr);
    return 2;
}
