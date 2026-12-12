// SPDX-License-Identifier: MIT
//
// LD_PRELOAD helper for Qualcomm QNN on the Radxa Dragon Q8B.
// "dragon-q8b-qnn exec" preloads it and sets the variables below.
// docs/qnn-soc-id.md explains the choices, with measurements.
//
// 1. soc_id (DRAGON_Q8B_QNN_SOC_ID)
//
//    The board's SoC is an SC8280XP, which the kernel reports as soc_id 449
//    in /sys/devices/soc0/soc_id. The Linux builds of QNN's HTP backend look
//    the SoC up by that number, have no entry for 449, and refuse to start
//    ("No Snapdragon SOC detected"). Reads of that one file are answered with
//    DRAGON_Q8B_QNN_SOC_ID instead, so QNN treats the board as a SoC it knows
//    with the same Hexagon v68 HTP.
//
// 2. Graph VTCM (DRAGON_Q8B_QNN_VTCM_MB)
//
//    QNN takes the default VTCM size of a graph from its table entry for the
//    SoC. The SoC this package shows QNN (the SA8295, same silicon) defaults
//    to 8 MB, but the board's CDSP has 4 MB, so a graph prepared with the
//    default fails to run. When a library providing the QNN interface is
//    loaded with dlopen(), graphCreate in the HTP backend's function table
//    is replaced by a wrapper that adds a VTCM size of DRAGON_Q8B_QNN_VTCM_MB
//    to every graph that does not set one itself.
//
//    If the table cannot be changed (a QAIRT release with a different
//    interface), later reads of the soc_id file are answered with
//    DRAGON_Q8B_QNN_FALLBACK_SOC_ID instead, a SoC whose own VTCM size fits
//    the board. QNN's HTP backend reads the soc_id when the program creates
//    the backend, after loading it.
//
// DRAGON_Q8B_QNN_DEBUG=1 reports on stderr what was changed.
//
// Every other path, and every process that sets none of the variables, is
// passed through unchanged.

// This file defines open() and friends itself; the fortified inline
// wrappers from the system headers would collide with those definitions.
#undef _FORTIFY_SOURCE
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

#include "dragon-q8b-qnn-abi.h"

#define SOC_ID_PATH "/sys/devices/soc0/soc_id"

#define EXPORT __attribute__((visibility("default")))

static int debug_enabled(void)
{
    const char *value = getenv("DRAGON_Q8B_QNN_DEBUG");

    return value && strcmp(value, "1") == 0;
}

static void report(int always, const char *format, ...)
{
    va_list ap;

    if (!always && !debug_enabled())
        return;
    va_start(ap, format);
    fputs("dragon-q8b-qnn: ", stderr);
    vfprintf(stderr, format, ap);
    fputc('\n', stderr);
    va_end(ap);
}

// A decimal number of at most max_digits digits from the environment, or 0.
static unsigned long env_number(const char *name, size_t max_digits)
{
    const char *value = getenv(name);
    size_t len;

    if (!value || !*value)
        return 0;
    len = strlen(value);
    if (strspn(value, "0123456789") != len || len > max_digits)
        return 0;
    return strtoul(value, NULL, 10);
}

// ---------------------------------------------------------------------------
// soc_id

// Set when the HTP interface could not be given the VTCM size.
static int vtcm_unavailable;

static const char *soc_id_value(void)
{
    const char *fallback = getenv("DRAGON_Q8B_QNN_FALLBACK_SOC_ID");

    if (__atomic_load_n(&vtcm_unavailable, __ATOMIC_ACQUIRE) && fallback && *fallback)
        return fallback;
    return getenv("DRAGON_Q8B_QNN_SOC_ID");
}

// Returns a readable descriptor holding the replacement soc_id, or -1 when
// the path is not the soc_id file or no valid replacement is configured.
static int replacement_fd(const char *path, int flags)
{
    const char *value = soc_id_value();
    char text[16];
    int fd, len, saved_errno = errno;

    if (!path || strcmp(path, SOC_ID_PATH) != 0 || !value || !*value)
        return -1;
    if ((flags & O_ACCMODE) != O_RDONLY)
        return -1;
    if (strspn(value, "0123456789") != strlen(value) || strlen(value) > 10)
        return -1;

    report(0, "soc_id read: %s", value);
    len = snprintf(text, sizeof(text), "%s\n", value);
    fd = memfd_create("dragon-q8b-qnn-soc_id", (flags & O_CLOEXEC) ? MFD_CLOEXEC : 0);
    if (fd < 0) {
        errno = saved_errno;
        return -1;
    }
    if (write(fd, text, (size_t)len) != len || lseek(fd, 0, SEEK_SET) != 0) {
        close(fd);
        errno = saved_errno;
        return -1;
    }
    errno = saved_errno;
    return fd;
}

static int mode_arg(int flags, va_list ap)
{
    if (flags & (O_CREAT | O_TMPFILE))
        return va_arg(ap, int);
    return 0;
}

typedef int (*open_fn)(const char *, int, ...);
typedef int (*openat_fn)(int, const char *, int, ...);
typedef int (*open2_fn)(const char *, int);
typedef int (*openat2_fn)(int, const char *, int);
typedef FILE *(*fopen_fn)(const char *, const char *);
typedef void *(*dlopen_fn)(const char *, int);

#define NEXT(name, type) \
    static type real_##name; \
    if (!real_##name) real_##name = (type)dlsym(RTLD_NEXT, #name)

EXPORT int open(const char *path, int flags, ...)
{
    NEXT(open, open_fn);
    va_list ap;
    int mode, fd = replacement_fd(path, flags);

    if (fd >= 0)
        return fd;
    va_start(ap, flags);
    mode = mode_arg(flags, ap);
    va_end(ap);
    return real_open(path, flags, mode);
}

EXPORT int open64(const char *path, int flags, ...)
{
    NEXT(open64, open_fn);
    va_list ap;
    int mode, fd = replacement_fd(path, flags);

    if (fd >= 0)
        return fd;
    va_start(ap, flags);
    mode = mode_arg(flags, ap);
    va_end(ap);
    return real_open64(path, flags, mode);
}

EXPORT int openat(int dirfd, const char *path, int flags, ...)
{
    NEXT(openat, openat_fn);
    va_list ap;
    int mode, fd = replacement_fd(path, flags);

    if (fd >= 0)
        return fd;
    va_start(ap, flags);
    mode = mode_arg(flags, ap);
    va_end(ap);
    return real_openat(dirfd, path, flags, mode);
}

EXPORT int openat64(int dirfd, const char *path, int flags, ...)
{
    NEXT(openat64, openat_fn);
    va_list ap;
    int mode, fd = replacement_fd(path, flags);

    if (fd >= 0)
        return fd;
    va_start(ap, flags);
    mode = mode_arg(flags, ap);
    va_end(ap);
    return real_openat64(dirfd, path, flags, mode);
}

// _FORTIFY_SOURCE builds call these instead of open()/openat().
EXPORT int __open_2(const char *path, int flags)
{
    NEXT(__open_2, open2_fn);
    int fd = replacement_fd(path, flags);

    return fd >= 0 ? fd : real___open_2(path, flags);
}

EXPORT int __open64_2(const char *path, int flags)
{
    NEXT(__open64_2, open2_fn);
    int fd = replacement_fd(path, flags);

    return fd >= 0 ? fd : real___open64_2(path, flags);
}

EXPORT int __openat_2(int dirfd, const char *path, int flags)
{
    NEXT(__openat_2, openat2_fn);
    int fd = replacement_fd(path, flags);

    return fd >= 0 ? fd : real___openat_2(dirfd, path, flags);
}

EXPORT int __openat64_2(int dirfd, const char *path, int flags)
{
    NEXT(__openat64_2, openat2_fn);
    int fd = replacement_fd(path, flags);

    return fd >= 0 ? fd : real___openat64_2(dirfd, path, flags);
}

static FILE *replacement_file(const char *path, const char *mode)
{
    FILE *file;
    int fd;

    if (!mode || mode[0] != 'r' || strchr(mode, '+'))
        return NULL;
    fd = replacement_fd(path, O_RDONLY | (strchr(mode, 'e') ? O_CLOEXEC : 0));
    if (fd < 0)
        return NULL;
    file = fdopen(fd, "r");
    if (!file)
        close(fd);
    return file;
}

EXPORT FILE *fopen(const char *path, const char *mode)
{
    NEXT(fopen, fopen_fn);
    FILE *file = replacement_file(path, mode);

    return file ? file : real_fopen(path, mode);
}

EXPORT FILE *fopen64(const char *path, const char *mode)
{
    NEXT(fopen64, fopen_fn);
    FILE *file = replacement_file(path, mode);

    return file ? file : real_fopen64(path, mode);
}

// ---------------------------------------------------------------------------
// Graph VTCM

// The CDSP of the SC8280XP has 4 MB; no Hexagon v68 part has more than 8 MB.
#define MAX_VTCM_MB 8

static pthread_mutex_t patch_lock = PTHREAD_MUTEX_INITIALIZER;
static qnn_graph_create_fn real_graph_create;
static struct qnn_htp_graph_config vtcm_config;
static struct qnn_graph_config vtcm_graph_config;

static unsigned vtcm_mb(void)
{
    unsigned long mb = env_number("DRAGON_Q8B_QNN_VTCM_MB", 2);

    return mb <= MAX_VTCM_MB ? (unsigned)mb : 0;
}

static int sets_vtcm(const struct qnn_graph_config **config)
{
    const struct qnn_htp_graph_config *custom;

    for (; config && *config; config++) {
        if ((*config)->option != QNN_GRAPH_CONFIG_OPTION_CUSTOM)
            continue;
        custom = (*config)->u.custom;
        if (custom && (custom->option == QNN_HTP_GRAPH_CONFIG_OPTION_VTCM_SIZE_IN_MB ||
                       custom->option == QNN_HTP_GRAPH_CONFIG_OPTION_VTCM_SIZE_IN_BYTES))
            return 1;
    }
    return 0;
}

static qnn_error graph_create(void *context, const char *name,
                              const struct qnn_graph_config **config, void **graph)
{
    const struct qnn_graph_config **with_vtcm;
    size_t count = 0;
    qnn_error result;

    if (sets_vtcm(config))
        return real_graph_create(context, name, config, graph);
    while (config && config[count])
        count++;
    with_vtcm = calloc(count + 2, sizeof(*with_vtcm));
    if (!with_vtcm) {
        report(1, "out of memory; graph %s keeps QNN's default VTCM size", name ? name : "");
        return real_graph_create(context, name, config, graph);
    }
    if (count)
        memcpy(with_vtcm, config, count * sizeof(*with_vtcm));
    with_vtcm[count] = &vtcm_graph_config;
    report(0, "graph %s: VTCM %u MB", name ? name : "", vtcm_config.u.vtcm_size_in_mb);
    result = real_graph_create(context, name, with_vtcm, graph);
    free(with_vtcm);
    return result;
}

// Permissions of the mapping that holds addr, as PROT_* flags, or -1.
static int mapping_protection(const void *addr)
{
    uintptr_t target = (uintptr_t)addr;
    unsigned long start, end;
    char perms[5];
    char line[512];
    FILE *maps = fopen("/proc/self/maps", "re");
    int prot = -1;

    if (!maps)
        return -1;
    while (fgets(line, sizeof(line), maps)) {
        if (sscanf(line, "%lx-%lx %4s", &start, &end, perms) != 3)
            continue;
        if (target >= start && target < end) {
            prot = (perms[0] == 'r' ? PROT_READ : 0) |
                   (perms[1] == 'w' ? PROT_WRITE : 0) |
                   (perms[2] == 'x' ? PROT_EXEC : 0);
            break;
        }
    }
    fclose(maps);
    return prot;
}

static int write_pointer(void **slot, void *value)
{
    long page_size = sysconf(_SC_PAGESIZE);
    void *page = (void *)((uintptr_t)slot & ~((uintptr_t)page_size - 1));
    int prot = mapping_protection(slot);

    if (prot < 0)
        return -1;
    if (prot & PROT_WRITE) {
        *slot = value;
        return 0;
    }
    if (mprotect(page, (size_t)page_size, prot | PROT_WRITE) != 0)
        return -1;
    *slot = value;
    mprotect(page, (size_t)page_size, prot);
    return 0;
}

static void vtcm_failed(const char *why)
{
    const char *fallback = getenv("DRAGON_Q8B_QNN_FALLBACK_SOC_ID");

    __atomic_store_n(&vtcm_unavailable, 1, __ATOMIC_RELEASE);
    if (fallback && *fallback)
        report(1, "%s; QNN is shown soc_id %s instead, with that SoC's VTCM size", why, fallback);
    else
        report(1, "%s; graphs keep QNN's default VTCM size", why);
}

static int same_object(const void *a, const void *b)
{
    Dl_info info_a, info_b;

    return dladdr(a, &info_a) && dladdr(b, &info_b) &&
           info_a.dli_fbase == info_b.dli_fbase;
}

static void patch_htp_providers(qnn_get_providers_fn get_providers)
{
    const struct qnn_interface **providers = NULL;
    uint32_t count = 0, i;
    unsigned mb = vtcm_mb();
    Dl_info info;

    if (!mb || get_providers(&providers, &count) != QNN_SUCCESS || !providers)
        return;
    for (i = 0; i < count; i++) {
        struct qnn_interface *provider = (struct qnn_interface *)providers[i];
        void **slot, *current;

        if (!provider || provider->backend_id != QNN_BACKEND_ID_HTP)
            continue;
        if (provider->core_api.major != QNN_API_MAJOR) {
            vtcm_failed("QNN API version not supported");
            continue;
        }
        slot = &provider->functions[QNN_GRAPH_CREATE_INDEX];
        current = *slot;
        if (current == (void *)graph_create)
            continue;
        // graphCreate must be implemented by the backend that provided the
        // table; anything else means the table layout is not the expected one.
        if (!current || !same_object(current, (const void *)get_providers)) {
            vtcm_failed("unexpected QNN interface layout");
            continue;
        }
        if (real_graph_create && (void *)real_graph_create != current) {
            report(1, "a second QNN HTP backend was loaded; its graphs keep QNN's default VTCM size");
            continue;
        }
        vtcm_config.option = QNN_HTP_GRAPH_CONFIG_OPTION_VTCM_SIZE_IN_MB;
        vtcm_config.u.vtcm_size_in_mb = mb;
        vtcm_graph_config.option = QNN_GRAPH_CONFIG_OPTION_CUSTOM;
        vtcm_graph_config.u.custom = &vtcm_config;
        real_graph_create = (qnn_graph_create_fn)current;
        if (write_pointer(slot, (void *)graph_create) != 0) {
            vtcm_failed("cannot update the QNN interface");
            continue;
        }
        if (dladdr(current, &info))
            report(0, "HTP graphs from %s get %u MB VTCM unless they set it", info.dli_fname, mb);
    }
}

EXPORT void *dlopen(const char *file, int mode)
{
    NEXT(dlopen, dlopen_fn);
    void *handle = real_dlopen(file, mode);
    qnn_get_providers_fn get_providers;

    if (!handle || !vtcm_mb())
        return handle;
    get_providers = (qnn_get_providers_fn)dlsym(handle, "QnnInterface_getProviders");
    if (!get_providers) {
        // Most libraries are not QNN backends; do not leave that lookup's
        // failure for the program's next dlerror() call.
        dlerror();
    } else {
        pthread_mutex_lock(&patch_lock);
        patch_htp_providers(get_providers);
        pthread_mutex_unlock(&patch_lock);
    }
    return handle;
}
