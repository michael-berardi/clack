#!/usr/bin/env bash
# Runtime safety regressions: races, C string helper, remainder overflow, JSON/FS/process cleanup, Duration, sorted maps, UB guards.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-rt-safety.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache" ASAN_OPTIONS=detect_leaks=0

printf 'int main(void){return 0;}\n' > "$tmp/t.c"
has_asan=; has_tsan=
if "${CC:-cc}" -fsanitize=address,undefined -fno-sanitize-recover=undefined "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
  printf '#!/bin/sh\nexec %s "$@" -fsanitize=address,undefined -fno-sanitize-recover=undefined -g\n' "${CC:-cc}" > "$tmp/cc-asan"; chmod +x "$tmp/cc-asan"
  has_asan=1
fi
if "${CC:-cc}" -fsanitize=thread "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
  printf '#!/bin/sh\nexec %s "$@" -fsanitize=thread -g\n' "${CC:-cc}" > "$tmp/cc-tsan"; chmod +x "$tmp/cc-tsan"
  has_tsan=1
fi

# 1. runtime_rust.cl vs rustc-generated runtime_rust.txt (debug, release, ASan+UBSan, TSan)
for mode in "" --release; do
  "$clack" build $mode -o "$tmp/rr" "$root/tests/trust/runtime_rust.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL runtime_rust $mode"; exit 1; }
  python3 -c 'import sys; sys.stdout.write("a" * 256)' | "$tmp/rr" | diff -u "$root/tests/trust/runtime_rust.txt" - || { echo "FAIL runtime_rust $mode output"; exit 1; }
done
if [ -n "$has_asan" ]; then
  CC="$tmp/cc-asan" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-asan" "$clack" build -o "$tmp/rr-asan" "$root/tests/trust/runtime_rust.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL runtime_rust asan build"; exit 1; }
  python3 -c 'import sys; sys.stdout.write("a" * 256)' | "$tmp/rr-asan" > "$tmp/out" 2>"$tmp/err" || { cat "$tmp/err"; echo "FAIL runtime_rust asan"; exit 1; }
  diff -u "$root/tests/trust/runtime_rust.txt" "$tmp/out" && ! grep -q 'Sanitizer\|runtime error:' "$tmp/err" || { cat "$tmp/err"; echo "FAIL runtime_rust asan diff/san"; exit 1; }
fi
if [ -n "$has_tsan" ]; then
  CC="$tmp/cc-tsan" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-tsan" "$clack" build -o "$tmp/rr-tsan" "$root/tests/trust/runtime_rust.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL runtime_rust tsan build"; exit 1; }
  python3 -c 'import sys; sys.stdout.write("a" * 256)' | "$tmp/rr-tsan" > "$tmp/out" 2>"$tmp/err" || { cat "$tmp/err"; echo "FAIL runtime_rust tsan"; exit 1; }
  diff -u "$root/tests/trust/runtime_rust.txt" "$tmp/out" && ! grep -q 'ThreadSanitizer' "$tmp/err" || { cat "$tmp/err"; echo "FAIL runtime_rust tsan diff/san"; exit 1; }
fi
echo "ok   runtime_rust"

# 2. runtime_clack.cl (debug, release, ASan+UBSan, leaks)
for mode in "" --release; do
  "$clack" build $mode -o "$tmp/rc" "$root/tests/trust/runtime_clack.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL runtime_clack $mode"; exit 1; }
  rm -rf "$tmp/work"; mkdir -p "$tmp/work"
  "$tmp/rc" "$tmp/work" | diff -u "$root/tests/trust/runtime_clack.txt" - || { echo "FAIL runtime_clack $mode output"; exit 1; }
done
if [ -n "$has_asan" ]; then
  CC="$tmp/cc-asan" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-asan" "$clack" build -o "$tmp/rc-asan" "$root/tests/trust/runtime_clack.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL runtime_clack asan build"; exit 1; }
  rm -rf "$tmp/work"; mkdir -p "$tmp/work"
  "$tmp/rc-asan" "$tmp/work" > "$tmp/out" 2>"$tmp/err" || { cat "$tmp/err"; echo "FAIL runtime_clack asan"; exit 1; }
  diff -u "$root/tests/trust/runtime_clack.txt" "$tmp/out" && ! grep -q 'Sanitizer\|runtime error:' "$tmp/err" || { cat "$tmp/err"; echo "FAIL runtime_clack asan diff/san"; exit 1; }
fi
if command -v leaks > /dev/null; then
  "$clack" build -o "$tmp/rc-leaks" "$root/tests/trust/runtime_clack.cl" > "$tmp/log" 2>&1
  rm -rf "$tmp/work"; mkdir -p "$tmp/work"
  leaks --atExit -- "$tmp/rc-leaks" "$tmp/work" > "$tmp/leaks" 2>&1 || true
  grep -q " 0 leaks for 0 total leaked bytes" "$tmp/leaks" || { grep 'leaks for' "$tmp/leaks" || tail -20 "$tmp/leaks"; echo "FAIL runtime_clack leaks"; exit 1; }
fi
echo "ok   runtime_clack"

# 3. Finding 9: i64::MIN % -1 and i128::MIN % -1 panic in both debug and release
for ty in i64 i128; do
  printf 'fn rem(a: %s, b: %s) -> %s { a %% b }\nfn main() { println!("{}", rem(%s::MIN, -1)); }\n' "$ty" "$ty" "$ty" "$ty" > "$tmp/rem_$ty.cl"
  for mode in "" --release; do
    "$clack" build $mode -o "$tmp/rem" "$tmp/rem_$ty.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL rem $ty $mode build"; exit 1; }
    if "$tmp/rem" > "$tmp/out" 2>&1; then echo "FAIL $ty::MIN % -1 did not panic ($mode)"; exit 1; fi
    grep -q "overflow" "$tmp/out" || { cat "$tmp/out"; echo "FAIL $ty::MIN % -1 message"; exit 1; }
  done
done
echo "ok   i64/i128 MIN % -1 panic"

# 4. Finding 5: embedded NUL in a slice passed to C stays refused
cat > "$tmp/nul_slice.cl" <<'CL'
extern "C" { #[axiom] #[link_name("strlen")] fn length(s: &str) -> usize; }
fn main() {
    let s = String::from("  a\0b  ");
    unsafe { println!("{}", length(s.trim())); }
}
CL
"$clack" build -o "$tmp/nul_slice" "$tmp/nul_slice.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL nul_slice build"; exit 1; }
if "$tmp/nul_slice" > "$tmp/out" 2>&1 || ! grep -q "NUL byte" "$tmp/out"; then echo "FAIL nul_slice not refused"; cat "$tmp/out"; exit 1; fi
echo "ok   embedded NUL slice refused"

# 5. C-level ASan+UBSan and TSan checks for runtime internals (Findings 1, 2, 4, 5, 10, 11, 12, 15, 19)
cat > "$tmp/c_check.c" <<'C'
#include "clack_rt.h"
#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern char **environ;
extern ClackString clack_std_pure_duration_as(uint64_t secs, uint32_t nanos, ClackString spec);
extern int64_t clack_std_pure_find(ClackString s, ClackString what, bool set, size_t from, size_t *len);
extern int64_t clack_std_proc_exec(ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir);

static int open_fds(void) { int n = 0; for (int fd = 0; fd < 256; ++fd) if (fcntl(fd, F_GETFD) >= 0) ++n; return n; }

static uint64_t sip_out[6];
static void *sip_fn(void *a) { int i = *(int *)a; sip_out[i] = clack_hash_bytes("hello", 5); return NULL; }
static void *pipe_fn(void *a) {
    (void)a;
    ClackVec empty = clack_vec_new(sizeof(ClackString));
    for (int i = 0; i < 10; ++i) {
        int64_t h = clack_proc_pipe_spawn(CLACK_STR("/usr/bin/true", 13), empty, clack_str_new());
        assert(h > 0 && clack_proc_pipe_wait(h) == 0);
    }
    clack_vec_drop(&empty);
    return NULL;
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "tsan")) {
        pthread_t st[6]; int ids[6];
        for (int i = 0; i < 6; ++i) { ids[i] = i; pthread_create(&st[i], NULL, sip_fn, &ids[i]); }
        for (int i = 0; i < 6; ++i) pthread_join(st[i], NULL);
        for (int i = 1; i < 6; ++i) assert(sip_out[i] == sip_out[0]);
        pthread_t pt[4];
        for (int i = 0; i < 4; ++i) pthread_create(&pt[i], NULL, pipe_fn, NULL);
        for (int i = 0; i < 4; ++i) pthread_join(pt[i], NULL);
        return 0;
    }
    /* Finding 5: exact malloc(5) non-NUL slice + owned zero-alloc */
    char *raw = malloc(5); memcpy(raw, "hello", 5);
    ClackString exact = {raw, 5, 0};
    ClackCStr cs;
    assert(strcmp(clack_c_str(&cs, exact, __FILE__, __LINE__), "hello") == 0 && !cs.heap);
    clack_cstr_close(&cs);
    ClackString z = clack_str_zero(exact);
    assert(z.cap > 0 && z.len == 5 && z.data[5] == 0);
    clack_str_drop(&z); free(raw);
    ClackString own = clack_str_from_cstr("owned");
    assert(clack_cstr_open(&cs, own) && cs.p == own.data && !cs.heap);
    clack_cstr_close(&cs); clack_str_drop(&own);
    /* Finding 10: empty JSON pointer segment */
    ClackString jp = CLACK_STR("/", 1); size_t at = 0;
    ClackString jk = clack_json_step(&jp, &at);
    assert(jk.len == 0 && jk.cap == 0 && at == SIZE_MAX);
    clack_str_drop(&jk);
    /* Finding 11: exec failure closes pipe FDs and restores environ */
    char **env0 = environ; int fds0 = open_fds();
    ClackVec args = clack_vec_new(sizeof(ClackString)), envs = clack_vec_new(sizeof(ClackString)), how = clack_vec_new(sizeof(int64_t));
    ClackString bin = CLACK_STR("/nonexistent_clack_bin_xyz", 26), ek = CLACK_STR("CLACK_E", 7), ev = CLACK_STR("=1", 2);
    clack_vec_push_raw(&args, &bin); clack_vec_push_raw(&envs, &ek); clack_vec_push_raw(&envs, &ev);
    int64_t hv[10] = {3, 0, 1, 0, 1, 0, -1, 0, -1, -1};
    for (int i = 0; i < 10; ++i) clack_vec_push_raw(&how, &hv[i]);
    assert(clack_std_proc_exec(bin, &args, &envs, &how, clack_str_new()) < 0);
    assert(environ == env0 && open_fds() == fds0);
    clack_vec_drop(&args); clack_vec_drop(&envs); clack_vec_drop(&how);
    /* Finding 12: long precision does not overflow */
    ClackString d = clack_std_pure_duration_as(1, 0, CLACK_STR(".99999999999999999999?", 22));
    assert(d.len > 65536); clack_str_drop(&d);
    /* Finding 15: parsed JSON arena strings have cap == 0 */
    const char *js = "{\"a\":\"s\",\"b\":\"e\\n\",\"c\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"}";
    ClackJson *j = clack_json_parse(CLACK_STR(js, strlen(js)), NULL);
    assert(j && j->u.obj.len == 3);
    for (size_t i = 0; i < j->u.obj.len; ++i) assert(j->u.obj.pairs[i].key.cap == 0 && j->u.obj.pairs[i].val->u.s.cap == 0);
    clack_json_free(j);
    /* Finding 19: pure_find OOB, edge > len, push_len(NULL, 0) */
    size_t ml = 0;
    assert(clack_std_pure_find(CLACK_STR("abc", 3), CLACK_STR("a", 1), false, 9, &ml) == -1);
    assert(!clack_str_edge(CLACK_STR("abc", 3), 4));
    ClackString s = clack_str_with_cap(8);
    clack_str_push_len(&s, "x", 1); clack_str_push_len(&s, NULL, 0);
    assert(clack_str_eq(s, CLACK_STR("x", 1)));
    clack_str_drop(&s);
    return 0;
}
C
if [ -n "$has_asan" ]; then
  "${CC:-cc}" -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$root/runtime" "$tmp/c_check.c" "$root/runtime/clack_rt.c" "$root/runtime/clack_std.c" -lm -lpthread -o "$tmp/c_asan" 2>"$tmp/err"
  "$tmp/c_asan" 2>"$tmp/err" || { cat "$tmp/err"; echo "FAIL c_check asan"; exit 1; }
  echo "ok   C runtime ASan+UBSan"
fi
if [ -n "$has_tsan" ]; then
  "${CC:-cc}" -std=c11 -O1 -g -fsanitize=thread -I"$root/runtime" "$tmp/c_check.c" "$root/runtime/clack_rt.c" "$root/runtime/clack_std.c" -lm -lpthread -o "$tmp/c_tsan" 2>"$tmp/err"
  for _ in 1 2 3; do "$tmp/c_tsan" tsan 2>"$tmp/err" || { cat "$tmp/err"; echo "FAIL c_check tsan"; exit 1; }; done
  echo "ok   C runtime TSan"
fi
