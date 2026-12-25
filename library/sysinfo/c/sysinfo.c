#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <sys/mount.h>
#include <sys/sysctl.h>
#else
#include <dirent.h>
#include <mntent.h>
#endif
#include "clack_rt.h"

static void push(ClackVec *v, int64_t x) { clack_vec_push_raw(v, &x); }
static void put(ClackVec *v, const char *p, size_t n) {
    clack_vec_reserve(v, n);
    memcpy(v->data + v->len, p, n);
    v->len += n;
}

/* Larger numbers would be cut to 32 bits and name another process. */
static bool real_pid(int64_t pid) { return pid > 0 && pid <= INT32_MAX; }

#ifdef __APPLE__
bool clk_si_pids(ClackVec *out) {
    int mib[3] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL};
    /* Processes that start between the two calls can make the list too long for the room. */
    for (int attempt = 0; attempt < 8; ++attempt) {
        size_t size = 0;
        if (sysctl(mib, 3, NULL, &size, NULL, 0)) return false;
        size += size / 4 + 4096;
        struct kinfo_proc *all = malloc(size);
        if (!all) return false;
        bool ok = !sysctl(mib, 3, all, &size, NULL, 0);
        int e = errno;
        for (size_t i = 0; ok && i < size / sizeof *all; ++i) if (all[i].kp_proc.p_pid > 0) push(out, all[i].kp_proc.p_pid);
        free(all);
        if (ok) return true;
        if (e != ENOMEM) return false;
    }
    return false;
}

static bool info(int64_t pid, struct kinfo_proc *k) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid};
    size_t size = sizeof *k;
    return real_pid(pid) && !sysctl(mib, 4, k, &size, NULL, 0) && size == sizeof *k;
}

/* parent, user, group, start in seconds, memory in bytes, processor time in ns, 1 if memory and time are known */
bool clk_si_stat(int64_t pid, ClackVec *out) {
    struct kinfo_proc k;
    if (!info(pid, &k)) return false;
    struct proc_taskinfo t;
    bool task = proc_pidinfo((int)pid, PROC_PIDTASKINFO, 0, &t, sizeof t) == (int)sizeof t;
    mach_timebase_info_data_t base;
    mach_timebase_info(&base);
    push(out, k.kp_eproc.e_ppid);
    push(out, k.kp_eproc.e_ucred.cr_uid);
    push(out, k.kp_eproc.e_pgid);
    push(out, k.kp_proc.p_starttime.tv_sec);
    push(out, task ? (int64_t)t.pti_resident_size : 0);
    push(out, task ? (int64_t)((t.pti_total_user + t.pti_total_system) * base.numer / base.denom) : 0);
    push(out, task);
    return true;
}

bool clk_si_name(int64_t pid, ClackVec *out) {
    char path[PROC_PIDPATHINFO_MAXSIZE];
    if (real_pid(pid) && proc_pidpath((int)pid, path, sizeof path) > 0) {
        const char *slash = strrchr(path, '/');
        const char *name = slash ? slash + 1 : path;
        put(out, name, strlen(name));
        return true;
    }
    struct kinfo_proc k;
    if (!info(pid, &k)) return false;
    put(out, k.kp_proc.p_comm, strnlen(k.kp_proc.p_comm, sizeof k.kp_proc.p_comm));
    return true;
}

bool clk_si_exe(int64_t pid, ClackVec *out) {
    char path[PROC_PIDPATHINFO_MAXSIZE];
    int n = real_pid(pid) ? proc_pidpath((int)pid, path, sizeof path) : 0;
    if (n <= 0) return false;
    put(out, path, (size_t)n);
    return true;
}

bool clk_si_cwd(int64_t pid, ClackVec *out) {
    struct proc_vnodepathinfo v;
    if (!real_pid(pid) || proc_pidinfo((int)pid, PROC_PIDVNODEPATHINFO, 0, &v, sizeof v) != (int)sizeof v) return false;
    put(out, v.pvi_cdir.vip_path, strnlen(v.pvi_cdir.vip_path, sizeof v.pvi_cdir.vip_path));
    return true;
}

static bool read_procargs(int64_t pid, ClackVec *cmd_out, ClackVec *env_out) {
    int mib[3] = {CTL_KERN, KERN_PROCARGS2, (int)pid};
    if (!real_pid(pid)) return false;
    size_t size = 0;
    char *buf = NULL;
    for (int attempt = 0; attempt < 4; ++attempt) {
        if (sysctl(mib, 3, NULL, &size, NULL, 0) || size < sizeof(int)) return false;
        size_t cap = size + 64;
        buf = malloc(cap);
        if (!buf) return false;
        size = cap;
        if (!sysctl(mib, 3, buf, &size, NULL, 0)) break;
        int e = errno;
        free(buf);
        buf = NULL;
        if (e != ENOMEM) return false;
    }
    if (!buf || size < sizeof(int)) { free(buf); return false; }
    int argc;
    memcpy(&argc, buf, sizeof argc);
    char *p = buf + sizeof argc, *end = buf + size;
    p += strnlen(p, (size_t)(end - p));
    while (p < end && !*p) ++p;
    for (int i = 0; i < argc && p < end; ++i) {
        size_t n = strnlen(p, (size_t)(end - p));
        if (cmd_out) { put(cmd_out, p, n); put(cmd_out, "", 1); }
        p += n + 1;
    }
    while (env_out && p < end && *p) {
        size_t n = strnlen(p, (size_t)(end - p));
        put(env_out, p, n);
        put(env_out, "", 1);
        p += n + 1;
    }
    free(buf);
    return true;
}

/* Arguments (or environment), each ended by a zero byte. */
bool clk_si_args(int64_t pid, bool environment, ClackVec *out) {
    return read_procargs(pid, environment ? NULL : out, environment ? out : NULL);
}

bool clk_si_args_both(int64_t pid, ClackVec *cmd_out, ClackVec *env_out) {
    return read_procargs(pid, cmd_out, env_out);
}

/* total and available bytes */
bool clk_si_memory(ClackVec *out) {
    uint64_t total = 0;
    size_t len = sizeof total;
    if (sysctlbyname("hw.memsize", &total, &len, NULL, 0)) return false;
    vm_statistics64_data_t vm;
    mach_msg_type_number_t n = HOST_VM_INFO64_COUNT;
    mach_port_t host = mach_host_self();
    vm_size_t page = 0;
    bool ok = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vm, &n) == KERN_SUCCESS &&
              host_page_size(host, &page) == KERN_SUCCESS;
    mach_port_deallocate(mach_task_self(), host);
    if (!ok) return false;
    /* What Apple's memorystatus_notify.md calls available: free (speculative pages included), active and inactive. */
    uint64_t free_pages = (uint64_t)vm.free_count + vm.active_count + vm.inactive_count;
    push(out, (int64_t)total);
    push(out, (int64_t)(free_pages * page));
    return true;
}

/* busy and total processor ticks since start, over all processors */
bool clk_si_cpu(ClackVec *out) {
    /* Per processor: the sum that the system offers has 32 bits, and 16 idle processors fill them in a month. */
    natural_t cpus = 0;
    processor_info_array_t info = NULL;
    mach_msg_type_number_t n = 0;
    mach_port_t host = mach_host_self();
    bool ok = host_processor_info(host, PROCESSOR_CPU_LOAD_INFO, &cpus, &info, &n) == KERN_SUCCESS;
    mach_port_deallocate(mach_task_self(), host);
    if (!ok) return false;
    int64_t busy = 0, idle = 0;
    const processor_cpu_load_info_data_t *c = (const processor_cpu_load_info_data_t *)(const void *)info;
    for (natural_t i = 0; i < cpus; ++i) {
        busy += (int64_t)c[i].cpu_ticks[CPU_STATE_USER] + c[i].cpu_ticks[CPU_STATE_SYSTEM] + c[i].cpu_ticks[CPU_STATE_NICE];
        idle += c[i].cpu_ticks[CPU_STATE_IDLE];
    }
    vm_deallocate(mach_task_self(), (vm_address_t)info, n * sizeof *info);
    push(out, busy);
    push(out, busy + idle);
    return true;
}

/* Bytes of the volume that holds the path. Not statvfs: its block counts have 32 bits here, 16 TB. */
bool clk_si_disk(const ClackString *path, ClackVec *out) {
    struct statfs v;
    if (!path->len || memchr(path->data, 0, path->len) || statfs(path->data, &v)) return false;
    push(out, (int64_t)(v.f_blocks * v.f_bsize));
    push(out, (int64_t)(v.f_bavail * v.f_bsize));
    return true;
}

/* For each volume the path, the device and the kind, each ended by a zero byte, and its size and room. The numbers are what
 * the system has at hand: asking a file server that is gone could take for ever. */
bool clk_si_disks(ClackVec *names, ClackVec *sizes) {
    int have = getfsstat(NULL, 0, MNT_NOWAIT);
    if (have < 0) return false;
    size_t room = ((size_t)have + 16) * sizeof(struct statfs);
    struct statfs *all = malloc(room);
    if (!all) return false;
    have = getfsstat(all, (int)room, MNT_NOWAIT);
    for (int i = 0; i < have; ++i) {
        if (all[i].f_flags & MNT_DONTBROWSE) continue;
        put(names, all[i].f_mntonname, strnlen(all[i].f_mntonname, sizeof all[i].f_mntonname));
        put(names, "", 1);
        put(names, all[i].f_mntfromname, strnlen(all[i].f_mntfromname, sizeof all[i].f_mntfromname));
        put(names, "", 1);
        put(names, all[i].f_fstypename, strnlen(all[i].f_fstypename, sizeof all[i].f_fstypename));
        put(names, "", 1);
        push(sizes, (int64_t)(all[i].f_blocks * all[i].f_bsize));
        push(sizes, (int64_t)(all[i].f_bavail * all[i].f_bsize));
    }
    free(all);
    return have >= 0;
}
#else
static size_t slurp(const char *path, char **out) {
    FILE *f = fopen(path, "rb");
    *out = NULL;
    if (!f) return 0;
    size_t len = 0, cap = 4096;
    char *buf = malloc(cap + 1);
    while (buf) {
        len += fread(buf + len, 1, cap - len, f);
        if (len < cap) break;
        cap *= 2;
        char *more = realloc(buf, cap + 1);
        if (!more) free(buf);
        buf = more;
    }
    fclose(f);
    if (!buf) return 0;
    buf[len] = 0;
    *out = buf;
    return len;
}

bool clk_si_pids(ClackVec *out) {
    DIR *d = opendir("/proc");
    if (!d) return false;
    struct dirent *e;
    while ((e = readdir(d))) {
        char *end;
        long pid = strtol(e->d_name, &end, 10);
        if (pid > 0 && !*end) push(out, pid);
    }
    closedir(d);
    return true;
}

bool clk_si_stat(int64_t pid, ClackVec *out) {
    char path[64], *text;
    snprintf(path, sizeof path, "/proc/%lld/stat", (long long)pid);
    if (!slurp(path, &text)) { free(text); return false; }
    char *p = strrchr(text, ')');
    long long ppid, pgrp, utime, stime, start, rss;
    char state;
    bool ok = p && sscanf(p + 1, " %c %lld %lld %*d %*d %*d %*u %*u %*u %*u %*u %lld %lld %*d %*d %*d %*d %*d %*d %lld %*u %lld",
                          &state, &ppid, &pgrp, &utime, &stime, &start, &rss) == 7;
    free(text);
    if (!ok) return false;
    struct stat st;
    snprintf(path, sizeof path, "/proc/%lld", (long long)pid);
    if (stat(path, &st)) return false;
    long hz = sysconf(_SC_CLK_TCK);
    long long boot = 0;
    if (slurp("/proc/stat", &text)) {
        char *b = strstr(text, "\nbtime ");
        if (b) boot = atoll(b + 7);
    }
    free(text);
    push(out, ppid);
    push(out, st.st_uid);
    push(out, pgrp);
    push(out, boot + start / hz);
    push(out, rss * sysconf(_SC_PAGESIZE));
    push(out, (utime + stime) * (1000000000 / hz));
    push(out, 1);
    return true;
}

static bool file_of(int64_t pid, const char *leaf, ClackVec *out) {
    char path[64], *text;
    snprintf(path, sizeof path, "/proc/%lld/%s", (long long)pid, leaf);
    size_t n = slurp(path, &text);
    if (!text) return false;
    put(out, text, n);
    free(text);
    return true;
}

static bool link_of(int64_t pid, const char *leaf, ClackVec *out) {
    char path[64], to[4096];
    snprintf(path, sizeof path, "/proc/%lld/%s", (long long)pid, leaf);
    ssize_t n = readlink(path, to, sizeof to);
    if (n <= 0) return false;
    put(out, to, (size_t)n);
    return true;
}

bool clk_si_name(int64_t pid, ClackVec *out) {
    if (!file_of(pid, "comm", out)) return false;
    if (out->len && out->data[out->len - 1] == '\n') --out->len;
    return true;
}
bool clk_si_exe(int64_t pid, ClackVec *out) { return link_of(pid, "exe", out); }
bool clk_si_cwd(int64_t pid, ClackVec *out) { return link_of(pid, "cwd", out); }
bool clk_si_args(int64_t pid, bool environment, ClackVec *out) { return file_of(pid, environment ? "environ" : "cmdline", out); }
bool clk_si_args_both(int64_t pid, ClackVec *cmd_out, ClackVec *env_out) {
    bool a = file_of(pid, "cmdline", cmd_out);
    bool b = file_of(pid, "environ", env_out);
    return a || b;
}

bool clk_si_memory(ClackVec *out) {
    char *text;
    if (!slurp("/proc/meminfo", &text)) { free(text); return false; }
    char *t = strstr(text, "MemTotal:"), *a = strstr(text, "MemAvailable:");
    if (t && a) { push(out, atoll(t + 9) * 1024); push(out, atoll(a + 13) * 1024); }
    free(text);
    return t && a;
}

bool clk_si_cpu(ClackVec *out) {
    char *text;
    if (!slurp("/proc/stat", &text)) { free(text); return false; }
    long long v[8] = {0};
    bool ok = sscanf(text, "cpu %lld %lld %lld %lld %lld %lld %lld %lld", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) >= 4;
    free(text);
    if (!ok) return false;
    int64_t total = 0;
    for (int i = 0; i < 8; ++i) total += v[i];
    push(out, total - v[3] - v[4]);
    push(out, total);
    return true;
}

bool clk_si_disk(const ClackString *path, ClackVec *out) {
    struct statvfs v;
    if (!path->len || memchr(path->data, 0, path->len) || statvfs(path->data, &v)) return false;
    push(out, (int64_t)((uint64_t)v.f_blocks * v.f_frsize));
    push(out, (int64_t)((uint64_t)v.f_bavail * v.f_frsize));
    return true;
}

/* For each volume the path, the device and the kind, each ended by a zero byte, and its size and room. */
bool clk_si_disks(ClackVec *names, ClackVec *sizes) {
    FILE *f = setmntent("/proc/self/mounts", "r");
    if (!f) return false;
    struct mntent m;
    char line[8192];
    while (getmntent_r(f, &m, line, sizeof line)) {
        struct statvfs v;
        /* A disk, a pool such as tank/home, or whatever is at the root. Not a file server: asking one that is gone could take
         * for ever. */
        const char *from = m.mnt_fsname;
        if (!strncmp(from, "//", 2) || strchr(from, ':') || (!strchr(from, '/') && strcmp(m.mnt_dir, "/"))) continue;
        if (statvfs(m.mnt_dir, &v) || !v.f_blocks) continue;
        put(names, m.mnt_dir, strlen(m.mnt_dir) + 1);
        put(names, m.mnt_fsname, strlen(m.mnt_fsname) + 1);
        put(names, m.mnt_type, strlen(m.mnt_type) + 1);
        push(sizes, (int64_t)((uint64_t)v.f_blocks * v.f_frsize));
        push(sizes, (int64_t)((uint64_t)v.f_bavail * v.f_frsize));
    }
    endmntent(f);
    return true;
}
#endif

/* Asks again who the process is directly before the signal: the caller may have looked long ago. */
bool clk_si_signal(int64_t pid, int64_t start, int64_t sig) {
    if (pid <= 1 || !real_pid(pid)) return false;
    ClackVec now = clack_vec_with_cap(sizeof(int64_t), 8);
    bool same = clk_si_stat(pid, &now) && ((int64_t *)(void *)now.data)[3] == start;
    clack_vec_drop(&now);
    return same && !kill((pid_t)pid, (int)sig);
}

int64_t clk_si_self(void) { return (int64_t)getpid(); }

/* Text for a name or path; bytes that are not UTF-8 become '?'. */
ClackString clk_si_text(const ClackVec *v, int64_t from, int64_t to) {
    ClackString s = clack_str_new();
    if (from < 0 || to > (int64_t)v->len || from >= to) return s;
    const unsigned char *p = v->data + from;
    size_t n = (size_t)(to - from);
    for (size_t i = 0; i < n;) {
        unsigned char c = p[i];
        size_t len = c < 0x80 ? 1 : c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
        bool ok = len && i + len <= n;
        for (size_t k = 1; ok && k < len; ++k) ok = (p[i + k] & 0xC0) == 0x80;
        if (ok && len > 2) ok = !(c == 0xE0 && p[i + 1] < 0xA0) && !(c == 0xED && p[i + 1] > 0x9F) &&
                               !(c == 0xF0 && p[i + 1] < 0x90) && !(c == 0xF4 && p[i + 1] > 0x8F);
        if (ok) clack_str_push_len(&s, (const char *)p + i, len);
        else clack_str_push_len(&s, "?", 1);
        i += ok ? len : 1;
    }
    return s;
}
