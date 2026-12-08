/* Loaded with LD_PRELOAD by bin/test: files without names (O_TMPFILE)
   can't be made, as on a FAT stick or a network share, so Qt writes beside
   a file under a temporary name. IDEA-37's test checks that name. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>

typedef int (*open_fn)(const char *, int, ...);
typedef int (*openat_fn)(int, const char *, int, ...);

static int refused(int flags) {
    if ((flags & O_TMPFILE) != O_TMPFILE)
        return 0;
    errno = EOPNOTSUPP;
    return 1;
}

static int mode_of(va_list args) { return va_arg(args, int); }

#define OPEN(name)                                                            \
    int name(const char *path, int flags, ...) {                              \
        va_list args;                                                         \
        va_start(args, flags);                                                \
        int mode = mode_of(args);                                             \
        va_end(args);                                                         \
        if (refused(flags))                                                   \
            return -1;                                                        \
        return ((open_fn)dlsym(RTLD_NEXT, #name))(path, flags, mode);         \
    }
#define OPENAT(name)                                                          \
    int name(int dir, const char *path, int flags, ...) {                     \
        va_list args;                                                         \
        va_start(args, flags);                                                \
        int mode = mode_of(args);                                             \
        va_end(args);                                                         \
        if (refused(flags))                                                   \
            return -1;                                                        \
        return ((openat_fn)dlsym(RTLD_NEXT, #name))(dir, path, flags, mode);  \
    }

OPEN(open)
OPEN(open64)
OPENAT(openat)
OPENAT(openat64)
