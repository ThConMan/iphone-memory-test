// Asks the system for a 4 GiB window of fixed addresses, laid out the way a GameCube game port needs it.
#include "probe.h"
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <TargetConditionals.h>
#include <unistd.h>

#define RAM_SIZE 0x02000000u

typedef struct { const char *name; int64_t at; uint32_t size, offset; int required; } View;
static const View views[] = {
    {"main memory", 0x80000000, RAM_SIZE, 0, 1},
    {"uncached view", 0xC0000000, RAM_SIZE, 0, 0},
    {"physical view", 0x00010000, RAM_SIZE - 0x10000, 0x10000, 0},
    {"mirror 2 GiB below", -0x80000000LL, RAM_SIZE, 0, 0},
    {"mirror 1 GiB below", -0x40000000LL, RAM_SIZE, 0, 0},
    {"mirror 4 GiB above", 0x100000000LL, RAM_SIZE, 0, 0},
};
static const struct { const char *name; uint32_t at, size; int prot; } blocks[] = {
    {"game data", 0x20000000, 0x04000000, PROT_READ | PROT_WRITE},
    {"thread stacks", 0x70000000, 0x10000000, PROT_NONE},
    {"hardware registers", 0xCC000000, 0x10000, PROT_READ | PROT_WRITE},
    {"locked cache", 0xE0000000, 0x10000, PROT_READ | PROT_WRITE},
};
static const uint64_t bases[] = {0x7100000000, 0x7200000000, 0x7400000000, 0x7800000000, 0x7C00000000, 0x7000000000,
                                 0x10000000000, 0x400000000, 0x800000000, 0xC00000000};
enum { SHM, FILE_BACKED, REMAP, METHODS };
static const char *const methods[] = {"shm_open", "temporary file", "vm_remap"};

#define COUNT(a) (sizeof(a) / sizeof *(a))

static char *report;
static size_t room;

static void say(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int n = vsnprintf(report, room, format, args);
    va_end(args);
    if (n < 0) return;
    size_t used = (size_t)n < room ? (size_t)n : room - 1;
    report += used;
    room -= used;
}

// Without MAP_FIXED the address is only a hint, so nothing already mapped there is replaced.
static int map_exact(uint64_t at, size_t size, int prot, int flags, int fd, off_t offset, const char **why) {
    void *p = mmap((void *)at, size, prot, flags, fd, offset);
    if (p == (void *)at) return 1;
    *why = p == MAP_FAILED ? strerror(errno) : "the system chose another address";
    if (p != MAP_FAILED) munmap(p, size);
    return 0;
}

static int open_backing(int method, const char *tmp_dir, const char **why) {
    char name[1024];
    int fd;
    if (method == SHM) {
        snprintf(name, sizeof name, "/memtest-%d", (int)getpid());
        fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd >= 0) shm_unlink(name);
    } else {
        snprintf(name, sizeof name, "%s/memtest.XXXXXX", tmp_dir);
        fd = mkstemp(name);
        if (fd >= 0) unlink(name);
    }
    if (fd >= 0 && ftruncate(fd, RAM_SIZE) == 0) return fd;
    *why = strerror(errno);
    if (fd >= 0) close(fd);
    return -1;
}

static int check_blocks(uint64_t base) {
    int ok = 1;
    for (size_t i = 0; i < COUNT(blocks); i++) {
        const char *why = "";
        uint64_t at = base + blocks[i].at;
        int got = map_exact(at, blocks[i].size, blocks[i].prot, MAP_PRIVATE | MAP_ANON, -1, 0, &why);
        if (got) {
            if (blocks[i].prot != PROT_NONE) {
                volatile uint8_t *p = (volatile uint8_t *)at;
                p[0] = 0x5A;
                p[blocks[i].size - 1] = 0xA5;
                got = p[0] == 0x5A && p[blocks[i].size - 1] == 0xA5;
            }
            munmap((void *)at, blocks[i].size);
        }
        say("  %s %s%s%s\n", got ? "ok  " : "FAIL", blocks[i].name, got ? "" : ": ", got ? "" : why);
        ok &= got;
    }
    return ok;
}

static int check_sharing(uint64_t base, int method, const char *tmp_dir) {
    const char *why = "";
    int mapped[COUNT(views)] = {0}, fd = -1, ok = 1, extras = 0;
    vm_address_t source = 0;

    say("  sharing by %s\n", methods[method]);
    if (method == REMAP) {
        kern_return_t kr = vm_allocate(mach_task_self(), &source, RAM_SIZE, VM_FLAGS_ANYWHERE);
        if (kr != KERN_SUCCESS) { say("    FAIL cannot create it: %s\n", mach_error_string(kr)); return 0; }
    } else if ((fd = open_backing(method, tmp_dir, &why)) < 0) {
        say("    FAIL cannot create it: %s\n", why);
        return 0;
    }

    for (size_t i = 0; i < COUNT(views); i++) {
        uint64_t at = base + (uint64_t)views[i].at;
        if (method == REMAP) {
            vm_address_t where = at;
            vm_prot_t current, maximum;
            kern_return_t kr = vm_remap(mach_task_self(), &where, views[i].size, 0, VM_FLAGS_FIXED, mach_task_self(),
                                        source + views[i].offset, FALSE, &current, &maximum, VM_INHERIT_NONE);
            mapped[i] = kr == KERN_SUCCESS;
            if (!mapped[i]) why = mach_error_string(kr);
        } else {
            mapped[i] = map_exact(at, views[i].size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, views[i].offset, &why);
        }
        if (!mapped[i]) {
            say("    %s %s: %s\n", views[i].required ? "FAIL" : "miss", views[i].name, why);
            ok &= !views[i].required;
        }
    }

    // A byte written through main memory has to show up in every other view.
    for (size_t i = 1; mapped[0] && i < COUNT(views); i++) {
        if (!mapped[i]) continue;
        volatile uint8_t *ram = (volatile uint8_t *)(base + (uint64_t)views[0].at);
        volatile uint8_t *view = (volatile uint8_t *)(base + (uint64_t)views[i].at);
        uint32_t last = views[i].size - 1;
        ram[views[i].offset] = (uint8_t)(0x40 + i);
        view[last] = (uint8_t)(0x80 + i);
        if (view[0] == 0x40 + i && ram[views[i].offset + last] == 0x80 + i) extras++;
        else { say("    FAIL %s does not share main memory\n", views[i].name); ok = 0; }
    }
    say("    %s main memory, with %d of %d extra views\n", ok ? "ok  " : "FAIL", extras, (int)COUNT(views) - 1);

    for (size_t i = 0; i < COUNT(views); i++)
        if (mapped[i]) munmap((void *)(base + (uint64_t)views[i].at), views[i].size);
    if (source) vm_deallocate(mach_task_self(), source, RAM_SIZE);
    if (fd >= 0) close(fd);
    return ok ? 1 + extras : 0;
}

int run_probe(const char *tmp_dir, char *out, size_t size) {
    char model[64] = "unknown";
    size_t length = sizeof model;
    report = out;
    room = size;
#if TARGET_OS_IPHONE
    sysctlbyname("hw.machine", model, &length, NULL, 0);
#else
    sysctlbyname("hw.model", model, &length, NULL, 0);
#endif
    say("Device: %s, page size %d\n", model, (int)getpagesize());

    int best = 0, best_method = 0;
    uint64_t best_base = 0;
    for (size_t b = 0; b < COUNT(bases); b++) {
        say("\nAddress 0x%llx\n", (unsigned long long)bases[b]);
        int blocks_ok = check_blocks(bases[b]);
        if (!blocks_ok) continue;
        for (int m = 0; m < METHODS; m++) {
            int score = check_sharing(bases[b], m, tmp_dir);
            if (score > best) { best = score; best_method = m; best_base = bases[b]; }
        }
    }
    if (best) say("\nRESULT: PASS at 0x%llx using %s, with %d of %d extra views\n", (unsigned long long)best_base,
                  methods[best_method], best - 1, (int)COUNT(views) - 1);
    else say("\nRESULT: FAIL, no address passed\n");
    return best > 0;
}
