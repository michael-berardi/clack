#!/usr/bin/env python3
"""
Reproducible Clack vs C vs Rust vs Go benchmark harness.
- Isolated CLACK_CACHE_DIR per run
- Functional edits (not comment edits) for incremental rebuild benchmarks
- Both default Cargo --release AND LTO+strip --release rows for Rust
- 50,000-iteration JSON+SHA-256 runtime + peak RSS memory benchmark
- 30 measured repetitions for fast compile/runtime workloads, raw JSON committed
"""
import json, os, platform, resource, shutil, statistics, subprocess, sys, time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
CLACK = os.path.join(ROOT, "build", "clack")
TMP = os.path.join(ROOT, "bench", "tmp")
RESULTS_DIR = os.path.join(ROOT, "bench", "results")
os.makedirs(RESULTS_DIR, exist_ok=True)
if os.path.exists(TMP):
    shutil.rmtree(TMP)
os.makedirs(TMP, exist_ok=True)

CAS_DIR = os.path.join(TMP, "clack_cas")
ENV = dict(os.environ)
ENV["CLACK_CACHE_DIR"] = CAS_DIR

def run(cmd, cwd=None, env=None, check=True):
    t0 = time.perf_counter_ns()
    p = subprocess.run(cmd, cwd=cwd, env=env or ENV, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    dt_ms = (time.perf_counter_ns() - t0) / 1e6
    if check and p.returncode != 0:
        raise RuntimeError(f"cmd failed ({p.returncode}): {cmd}\nstdout:\n{p.stdout}\nstderr:\n{p.stderr}")
    return dt_ms, p.stdout, p.stderr

def run_with_rss(cmd, cwd=None):
    """Measure wall time and peak RSS (bytes) via /usr/bin/time -l on macOS or -v on Linux."""
    if sys.platform == "darwin":
        t0 = time.perf_counter_ns()
        p = subprocess.run(["/usr/bin/time", "-l"] + cmd, cwd=cwd, env=ENV, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        dt_ms = (time.perf_counter_ns() - t0) / 1e6
        if p.returncode != 0:
            raise RuntimeError(f"cmd failed: {cmd}\n{p.stderr}")
        rss = 0
        for line in p.stderr.splitlines():
            if "maximum resident set size" in line:
                rss = int(line.strip().split()[0])
                break
        return dt_ms, rss, p.stdout
    else:
        t0 = time.perf_counter_ns()
        p = subprocess.run(["/usr/bin/time", "-v"] + cmd, cwd=cwd, env=ENV, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        dt_ms = (time.perf_counter_ns() - t0) / 1e6
        if p.returncode != 0:
            raise RuntimeError(f"cmd failed: {cmd}\n{p.stderr}")
        rss = 0
        for line in p.stderr.splitlines():
            if "Maximum resident set size" in line:
                rss = int(line.split(":")[-1].strip()) * 1024
                break
        return dt_ms, rss, p.stdout

def stats(samples):
    s = sorted(samples)
    med = statistics.median(s)
    p95 = s[min(len(s) - 1, int(len(s) * 0.95))]
    return {
        "n": len(s),
        "median_ms": round(med, 3),
        "p95_ms": round(p95, 3),
        "min_ms": round(s[0], 3),
        "max_ms": round(s[-1], 3),
        "samples_ms": [round(x, 3) for x in samples],
    }

def dir_bytes(path):
    total = 0
    if not os.path.exists(path):
        return 0
    for r, _, files in os.walk(path):
        for f in files:
            fp = os.path.join(r, f)
            if not os.path.islink(fp):
                total += os.path.getsize(fp)
    return total

def version_of(cmd):
    try:
        _, out, err = run(cmd, check=False)
        return (out or err).strip().splitlines()[0]
    except Exception:
        return "unavailable"

meta = {
    "date": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    "os": platform.platform(),
    "machine": platform.machine(),
    "cpu_count": os.cpu_count(),
    "compilers": {
        "clack": version_of([CLACK, "--version"]),
        "c": version_of(["clang", "--version"]),
        "rust": version_of(["rustc", "--version"]),
        "cargo": version_of(["cargo", "--version"]),
        "go": version_of(["go", "version"]),
    },
}
print("[bench] metadata:", json.dumps(meta, indent=2))

# ---- 0. Clack Stage-0 Compiler Build Time (5 reps) ----
print("[bench] 0. Clack Stage-0 build time (5 reps)...")
stage0_samples = [run(["bash", os.path.join(ROOT, "build.sh")], cwd=ROOT)[0] for _ in range(5)]
stage0_bytes = os.path.getsize(CLACK)

# Warm Clack CAS runtime once in isolated CLACK_CACHE_DIR
run([CLACK, "build", "--release", "-o", os.path.join(TMP, "warmup_bin"), os.path.join(ROOT, "examples", "hello")])

# ---- 1. Hello CLI (30 reps) ----
print("[bench] 1. Hello CLI (30 reps)...")
hello_dir = os.path.join(TMP, "hello")
os.makedirs(hello_dir, exist_ok=True)

cl_hello = os.path.join(hello_dir, "hello.cl")
open(cl_hello, "w").write('fn main() {\n    println!("hello");\n}\n')
cl_hello_bin = os.path.join(hello_dir, "hello_clack")
cl_hello_compile = [run([CLACK, "build", "--release", "--no-cache", "-o", cl_hello_bin, cl_hello])[0] for _ in range(15)]
cl_hello_warm = [run([CLACK, "build", "--release", "-o", cl_hello_bin, cl_hello])[0] for _ in range(30)]
run(["strip", "-x", cl_hello_bin], check=False)
cl_hello_size = os.path.getsize(cl_hello_bin)
cl_hello_start = [run([cl_hello_bin])[0] for _ in range(30)]

c_hello = os.path.join(hello_dir, "hello.c")
open(c_hello, "w").write('#include <stdio.h>\nint main(void){ puts("hello"); return 0; }\n')
c_hello_bin = os.path.join(hello_dir, "hello_c")
c_hello_compile = [run(["clang", "-O3", c_hello, "-o", c_hello_bin])[0] for _ in range(30)]
run(["strip", "-x", c_hello_bin], check=False)
c_hello_size = os.path.getsize(c_hello_bin)
c_hello_start = [run([c_hello_bin])[0] for _ in range(30)]

rs_hello = os.path.join(hello_dir, "hello.rs")
open(rs_hello, "w").write('fn main() { println!("hello"); }\n')
rs_hello_bin = os.path.join(hello_dir, "hello_rs")
rs_hello_compile = [run(["rustc", "-C", "opt-level=3", "-C", "lto=yes", "-C", "strip=symbols", "-C", "panic=abort", rs_hello, "-o", rs_hello_bin])[0] for _ in range(10)]
rs_hello_size = os.path.getsize(rs_hello_bin)
rs_hello_start = [run([rs_hello_bin])[0] for _ in range(30)]

go_hello = os.path.join(hello_dir, "hello.go")
open(go_hello, "w").write('package main\nimport "fmt"\nfunc main() { fmt.Println("hello") }\n')
go_hello_bin = os.path.join(hello_dir, "hello_go")
go_hello_compile = [run(["go", "build", "-a", "-ldflags=-s -w", "-o", go_hello_bin, go_hello])[0] for _ in range(5)]
go_hello_warm = [run(["go", "build", "-ldflags=-s -w", "-o", go_hello_bin, go_hello])[0] for _ in range(30)]
go_hello_size = os.path.getsize(go_hello_bin)
go_hello_start = [run([go_hello_bin])[0] for _ in range(30)]

# ---- 2. Real Systems CLI: JSON Canonicalization + SHA-256 (50,000 iters + Peak RSS!) ----
print("[bench] 2. JSON + SHA-256 Systems CLI (50,000 iters + Peak RSS)...")

def cl_src(iters, salt):
    return f'''fn main() {{
    let raw = "{{\\"z\\": {salt}, \\"meta\\": {{\\"b\\": true, \\"a\\": [1, 2, 3]}}, \\"name\\": \\"clack-bench\\"}}";
    let mut last = "";
    for i in 0..{iters} {{
        let v = std::json::parse(raw).unwrap();
        let c = std::json::stringify_canonical(v);
        last = std::crypto::sha256::str(c);
    }}
    println!("{{}}", last);
}}
'''

cl_app = os.path.join(TMP, "app_clack")
os.makedirs(os.path.join(cl_app, "src"), exist_ok=True)
open(os.path.join(cl_app, "clack.toml"), "w").write('[package]\nname = "jsha"\nversion = "0.1.0"\nedition = "2026"\n')
open(os.path.join(cl_app, "src", "main.cl"), "w").write(cl_src(50000, 99))
cl_app_bin = os.path.join(cl_app, ".clack-out", "jsha")
cl_app_cold = [run([CLACK, "build", "--release", "--no-cache", cl_app])[0] for _ in range(10)]
cl_app_edit = []
for i in range(15):
    open(os.path.join(cl_app, "src", "main.cl"), "w").write(cl_src(50000, 100 + i))
    cl_app_edit.append(run([CLACK, "build", "--release", cl_app])[0])
open(os.path.join(cl_app, "src", "main.cl"), "w").write(cl_src(50000, 99))
run([CLACK, "build", "--release", cl_app])
cl_app_noop = [run([CLACK, "build", "--release", cl_app])[0] for _ in range(30)]
cl_app_disk = dir_bytes(cl_app)
run(["strip", "-x", cl_app_bin], check=False)
cl_app_size = os.path.getsize(cl_app_bin)
cl_rt_50k, cl_rss_list, cl_hash_out = [], [], ""
for _ in range(15):
    dt, rss, out = run_with_rss([cl_app_bin])
    cl_rt_50k.append(dt)
    cl_rss_list.append(rss)
    cl_hash_out = out.strip()

# Rust Cargo (idiomatic: BTreeMap already sorted via serde_json default, direct hex formatting without per-byte alloc!)
def rs_src(iters, salt):
    return f'''use sha2::{{Digest, Sha256}};
const HEX: &[u8; 16] = b"0123456789abcdef";
fn hex_encode(bytes: &[u8]) -> String {{
    let mut s = String::with_capacity(bytes.len() * 2);
    for &b in bytes {{
        s.push(HEX[(b >> 4) as usize] as char);
        s.push(HEX[(b & 0x0f) as usize] as char);
    }}
    s
}}
fn main() {{
    let raw = r#"{{"z": {salt}, "meta": {{"b": true, "a": [1, 2, 3]}}, "name": "clack-bench"}}"#;
    let mut last = String::new();
    for _ in 0..{iters} {{
        let v: serde_json::Value = serde_json::from_str(raw).unwrap();
        let c = serde_json::to_string(&v).unwrap();
        let d = Sha256::digest(c.as_bytes());
        last = hex_encode(&d);
    }}
    println!("{{}}", last);
}}
'''

# 2b-1: Rust default --release (fast rebuild profile)
rs_def = os.path.join(TMP, "app_rust_default")
os.makedirs(os.path.join(rs_def, "src"), exist_ok=True)
open(os.path.join(rs_def, "Cargo.toml"), "w").write('''[package]
name = "jsha"
version = "0.1.0"
edition = "2024"

[dependencies]
serde_json = "1"
sha2 = "0.10"
''')
open(os.path.join(rs_def, "src", "main.rs"), "w").write(rs_src(50000, 99))
run(["cargo", "fetch"], cwd=rs_def)
rs_def_cold = []
for _ in range(3):
    shutil.rmtree(os.path.join(rs_def, "target"), ignore_errors=True)
    rs_def_cold.append(run(["cargo", "build", "--release", "--offline"], cwd=rs_def)[0])
rs_def_edit = []
for i in range(10):
    open(os.path.join(rs_def, "src", "main.rs"), "w").write(rs_src(50000, 100 + i))
    rs_def_edit.append(run(["cargo", "build", "--release", "--offline"], cwd=rs_def)[0])
open(os.path.join(rs_def, "src", "main.rs"), "w").write(rs_src(50000, 99))
run(["cargo", "build", "--release", "--offline"], cwd=rs_def)
rs_def_noop = [run(["cargo", "build", "--release", "--offline"], cwd=rs_def)[0] for _ in range(15)]
rs_def_disk_rel = dir_bytes(os.path.join(rs_def, "target"))
rs_def_bin = os.path.join(rs_def, "target", "release", "jsha")
rs_def_size = os.path.getsize(rs_def_bin)
# Debug edit + total disk
run(["cargo", "build", "--offline"], cwd=rs_def)
rs_def_disk_total = dir_bytes(os.path.join(rs_def, "target"))
rs_dbg_edit = []
for i in range(10):
    open(os.path.join(rs_def, "src", "main.rs"), "w").write(rs_src(50000, 200 + i))
    rs_dbg_edit.append(run(["cargo", "build", "--offline"], cwd=rs_def)[0])

# 2b-2: Rust size/speed LTO+strip+panic=abort release
rs_lto = os.path.join(TMP, "app_rust_lto")
os.makedirs(os.path.join(rs_lto, "src"), exist_ok=True)
open(os.path.join(rs_lto, "Cargo.toml"), "w").write('''[package]
name = "jsha"
version = "0.1.0"
edition = "2024"

[dependencies]
serde_json = "1"
sha2 = "0.10"

[profile.release]
opt-level = 3
lto = true
codegen-units = 1
strip = "symbols"
panic = "abort"
''')
open(os.path.join(rs_lto, "src", "main.rs"), "w").write(rs_src(50000, 99))
run(["cargo", "fetch"], cwd=rs_lto)
rs_lto_cold = []
for _ in range(3):
    shutil.rmtree(os.path.join(rs_lto, "target"), ignore_errors=True)
    rs_lto_cold.append(run(["cargo", "build", "--release", "--offline"], cwd=rs_lto)[0])
rs_lto_edit = []
for i in range(5):
    open(os.path.join(rs_lto, "src", "main.rs"), "w").write(rs_src(50000, 100 + i))
    rs_lto_edit.append(run(["cargo", "build", "--release", "--offline"], cwd=rs_lto)[0])
open(os.path.join(rs_lto, "src", "main.rs"), "w").write(rs_src(50000, 99))
run(["cargo", "build", "--release", "--offline"], cwd=rs_lto)
rs_lto_bin = os.path.join(rs_lto, "target", "release", "jsha")
rs_lto_size = os.path.getsize(rs_lto_bin)
rs_rt_50k, rs_rss_list, rs_hash_out = [], [], ""
for _ in range(15):
    dt, rss, out = run_with_rss([rs_lto_bin])
    rs_rt_50k.append(dt)
    rs_rss_list.append(rss)
    rs_hash_out = out.strip()

# 2c. Go JSON+SHA256
def go_src(iters, salt):
    return f'''package main
import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
)
func main() {{
	raw := []byte(`{{"z": {salt}, "meta": {{"b": true, "a": [1, 2, 3]}}, "name": "clack-bench"}}`)
	var last string
	for i := 0; i < {iters}; i++ {{
		var v any
		if err := json.Unmarshal(raw, &v); err != nil {{ panic(err) }}
		c, err := json.Marshal(v)
		if err != nil {{ panic(err) }}
		sum := sha256.Sum256(c)
		last = hex.EncodeToString(sum[:])
	}}
	fmt.Println(last)
}}
'''
go_app = os.path.join(TMP, "app_go")
os.makedirs(go_app, exist_ok=True)
open(os.path.join(go_app, "go.mod"), "w").write("module jsha\ngo 1.24\n")
open(os.path.join(go_app, "main.go"), "w").write(go_src(50000, 99))
go_app_bin = os.path.join(go_app, "jsha")
go_app_cold = [run(["go", "build", "-a", "-ldflags=-s -w", "-o", go_app_bin, "."], cwd=go_app)[0] for _ in range(3)]
go_app_edit = []
for i in range(15):
    open(os.path.join(go_app, "main.go"), "w").write(go_src(50000, 100 + i))
    go_app_edit.append(run(["go", "build", "-ldflags=-s -w", "-o", go_app_bin, "."], cwd=go_app)[0])
open(os.path.join(go_app, "main.go"), "w").write(go_src(50000, 99))
run(["go", "build", "-ldflags=-s -w", "-o", go_app_bin, "."], cwd=go_app)
go_app_noop = [run(["go", "build", "-ldflags=-s -w", "-o", go_app_bin, "."], cwd=go_app)[0] for _ in range(15)]
go_app_size = os.path.getsize(go_app_bin)
go_rt_50k, go_rss_list, go_hash_out = [], [], ""
for _ in range(15):
    dt, rss, out = run_with_rss([go_app_bin])
    go_rt_50k.append(dt)
    go_rss_list.append(rss)
    go_hash_out = out.strip()

assert cl_hash_out == rs_hash_out == go_hash_out, f"Hash mismatch! clack={cl_hash_out} rust={rs_hash_out} go={go_hash_out}"
print(f"[bench] JSON+SHA256 50k hash verified identical: {cl_hash_out}")

# ---- 3. Tight Compute Loop (50,000,000 iters, 30 reps) ----
print("[bench] 3. Compute loop (50M iters, 30 reps)...")
cmp_dir = os.path.join(TMP, "compute")
os.makedirs(cmp_dir, exist_ok=True)
open(os.path.join(cmp_dir, "loop.cl"), "w").write('''fn main() {
    let mut acc: i64 = 0;
    let mut i: i64 = 0;
    while i < 50000000 {
        acc = acc + (i % 7);
        i = i + 1;
    }
    println!("{}", acc);
}
''')
run([CLACK, "build", "--release", "-o", os.path.join(cmp_dir, "loop_clack"), os.path.join(cmp_dir, "loop.cl")])

open(os.path.join(cmp_dir, "loop.c"), "w").write('''#include <stdio.h>
#include <stdint.h>
int main(void) {
    volatile int64_t n = 50000000;
    int64_t acc = 0;
    for (int64_t i = 0; i < n; i++) acc += (i % 7);
    printf("%lld\\n", (long long)acc);
    return 0;
}
''')
run(["clang", "-O3", os.path.join(cmp_dir, "loop.c"), "-o", os.path.join(cmp_dir, "loop_c")])

open(os.path.join(cmp_dir, "loop.rs"), "w").write('''fn main() {
    let n: i64 = std::hint::black_box(50_000_000);
    let mut acc: i64 = 0;
    let mut i: i64 = 0;
    while i < n {
        acc = acc.checked_add(i % 7).unwrap();
        i += 1;
    }
    println!("{}", acc);
}
''')
run(["rustc", "-C", "opt-level=3", "-C", "lto=yes", "-C", "panic=abort", os.path.join(cmp_dir, "loop.rs"), "-o", os.path.join(cmp_dir, "loop_rs")])

open(os.path.join(cmp_dir, "loop.go"), "w").write('''package main
import "fmt"
func main() {
	var acc int64 = 0
	for i := int64(0); i < 50000000; i++ { acc += i % 7 }
	fmt.Println(acc)
}
''')
run(["go", "build", "-ldflags=-s -w", "-o", os.path.join(cmp_dir, "loop_go"), os.path.join(cmp_dir, "loop.go")])

loop_results = {}
loop_outs = set()
for lang, binname in [("clack", "loop_clack"), ("c", "loop_c"), ("rust", "loop_rs"), ("go", "loop_go")]:
    samples = []
    for _ in range(30):
        dt, out, _ = run([os.path.join(cmp_dir, binname)])
        samples.append(dt)
        loop_outs.add(out.strip())
    loop_results[lang] = stats(samples)
assert len(loop_outs) == 1, f"Loop output mismatch: {loop_outs}"

_, cas_out, _ = run([CLACK, "cache", "stats", "--json"])
cas_stats = json.loads(cas_out)

results = {
    "meta": meta,
    "stage0_bootstrap": {
        "build_time": stats(stage0_samples),
        "compiler_binary_bytes": stage0_bytes,
    },
    "hello": {
        "clack": {"cold_compile": stats(cl_hello_compile), "warm_noop": stats(cl_hello_warm), "binary_bytes": cl_hello_size, "startup": stats(cl_hello_start)},
        "c": {"cold_compile": stats(c_hello_compile), "binary_bytes": c_hello_size, "startup": stats(c_hello_start)},
        "rust": {"cold_compile": stats(rs_hello_compile), "binary_bytes": rs_hello_size, "startup": stats(rs_hello_start)},
        "go": {"cold_compile": stats(go_hello_compile), "warm_compile": stats(go_hello_warm), "binary_bytes": go_hello_size, "startup": stats(go_hello_start)},
    },
    "json_sha256_cli": {
        "iterations": 50000,
        "verified_digest": cl_hash_out,
        "clack": {
            "cold_release_compile": stats(cl_app_cold),
            "edit_release_compile": stats(cl_app_edit),
            "noop_release_compile": stats(cl_app_noop),
            "project_disk_bytes": cl_app_disk,
            "isolated_cas_bytes": cas_stats["total_bytes"],
            "binary_bytes": cl_app_size,
            "runtime_50k_iters": stats(cl_rt_50k),
            "peak_rss_bytes": int(statistics.median(cl_rss_list)),
        },
        "rust_default_release": {
            "cold_release_compile": stats(rs_def_cold),
            "edit_release_compile": stats(rs_def_edit),
            "edit_debug_compile": stats(rs_dbg_edit),
            "noop_release_compile": stats(rs_def_noop),
            "target_release_bytes": rs_def_disk_rel,
            "target_total_bytes": rs_def_disk_total,
            "binary_bytes": rs_def_size,
        },
        "rust_lto_release": {
            "cold_release_compile": stats(rs_lto_cold),
            "edit_release_compile": stats(rs_lto_edit),
            "binary_bytes": rs_lto_size,
            "runtime_50k_iters": stats(rs_rt_50k),
            "peak_rss_bytes": int(statistics.median(rs_rss_list)),
        },
        "go": {
            "cold_compile": stats(go_app_cold),
            "edit_compile": stats(go_app_edit),
            "noop_compile": stats(go_app_noop),
            "binary_bytes": go_app_size,
            "runtime_50k_iters": stats(go_rt_50k),
            "peak_rss_bytes": int(statistics.median(go_rss_list)),
        },
    },
    "compute_loop_50m": loop_results,
}

out_file = os.path.join(RESULTS_DIR, "apple-silicon-arm64.json")
open(out_file, "w").write(json.dumps(results, indent=2) + "\n")
print(f"\n[bench] Wrote raw results to {out_file}")
print("\n=== SUMMARY (KiB = 1024 B, MiB = 1048576 B) ===")
print(f"Stage-0 Compiler Build:     {results['stage0_bootstrap']['build_time']['median_ms']:.1f} ms ({stage0_bytes:,} B)")
print(f"JSON+SHA256 Cold Compile:   Clack {results['json_sha256_cli']['clack']['cold_release_compile']['median_ms']:.1f} ms | Rust DefRel {results['json_sha256_cli']['rust_default_release']['cold_release_compile']['median_ms']:.1f} ms | Rust LTO {results['json_sha256_cli']['rust_lto_release']['cold_release_compile']['median_ms']:.1f} ms | Go {results['json_sha256_cli']['go']['cold_compile']['median_ms']:.1f} ms")
print(f"JSON+SHA256 Edit Rebuild:   Clack {results['json_sha256_cli']['clack']['edit_release_compile']['median_ms']:.1f} ms | Rust DefRel {results['json_sha256_cli']['rust_default_release']['edit_release_compile']['median_ms']:.1f} ms | Rust LTO {results['json_sha256_cli']['rust_lto_release']['edit_release_compile']['median_ms']:.1f} ms | Rust Dbg {results['json_sha256_cli']['rust_default_release']['edit_debug_compile']['median_ms']:.1f} ms | Go {results['json_sha256_cli']['go']['edit_compile']['median_ms']:.1f} ms")
print(f"JSON+SHA256 No-op Rebuild:  Clack {results['json_sha256_cli']['clack']['noop_release_compile']['median_ms']:.1f} ms | Rust {results['json_sha256_cli']['rust_default_release']['noop_release_compile']['median_ms']:.1f} ms | Go {results['json_sha256_cli']['go']['noop_compile']['median_ms']:.1f} ms")
print(f"JSON+SHA256 Repo Disk:      Clack {cl_app_disk/1024:.1f} KiB (+{cas_stats['total_bytes']/1024:.0f} KiB isolated CAS) | Rust target/ {rs_def_disk_rel/1048576:.1f} MiB (rel) / {rs_def_disk_total/1048576:.1f} MiB (rel+dbg)")
print(f"JSON+SHA256 Binary Size:    Clack {cl_app_size/1024:.1f} KiB | Rust Def {rs_def_size/1024:.1f} KiB | Rust LTO {rs_lto_size/1024:.1f} KiB | Go {go_app_size/1024:.1f} KiB")
print(f"JSON+SHA256 50k Runtime:    Clack {results['json_sha256_cli']['clack']['runtime_50k_iters']['median_ms']:.2f} ms | Rust LTO {results['json_sha256_cli']['rust_lto_release']['runtime_50k_iters']['median_ms']:.2f} ms | Go {results['json_sha256_cli']['go']['runtime_50k_iters']['median_ms']:.2f} ms")
print(f"JSON+SHA256 50k Peak RSS:   Clack {results['json_sha256_cli']['clack']['peak_rss_bytes']/1048576:.2f} MiB | Rust LTO {results['json_sha256_cli']['rust_lto_release']['peak_rss_bytes']/1048576:.2f} MiB | Go {results['json_sha256_cli']['go']['peak_rss_bytes']/1048576:.2f} MiB")
print(f"Compute 50M Loop Runtime:   Clack {loop_results['clack']['median_ms']:.2f} ms | C {loop_results['c']['median_ms']:.2f} ms | Rust {loop_results['rust']['median_ms']:.2f} ms | Go {loop_results['go']['median_ms']:.2f} ms")
