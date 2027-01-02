#!/usr/bin/env bash
# Verify std::gpu Metal acceleration, clean CPU fallback, --gpu option, and zero-overhead linking.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-gpu.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
host=$(uname -sm)
fail() { echo "FAIL $*" >&2; exit 1; }

# 1. Program without std::gpu must NOT link clack_gpu symbols.
cat > "$tmp/no_gpu.cl" <<'CL'
fn main() {
    let a: Vec<f32> = vec![1.0, 2.0, 3.0, 4.0];
    let c = std::ml::matmul_f32(a.clone(), a, 2, 2, 2);
    assert!(c.len() == 4);
    println!("{}", c[0]);
}
CL
"$clack" build --release --no-cache -o "$tmp/no_gpu" "$tmp/no_gpu.cl" >/dev/null
[ "$("$tmp/no_gpu")" = "7" ] || fail "no_gpu output"
if [ "$host" = "Darwin arm64" ]; then
    if nm "$tmp/no_gpu" | grep -q 'clack_gpu_'; then fail "non-GPU binary linked clack_gpu symbols"; fi
fi

# 2. --gpu flag routes std::ml::matmul_f32 through clack_gpu_matmul_f32 (auto GPU / clean CPU fallback).
"$clack" build --release --gpu --no-cache -o "$tmp/ml_gpu" "$tmp/no_gpu.cl" >/dev/null
[ "$("$tmp/ml_gpu")" = "7" ] || fail "ml_gpu output"
[ "$(CLACK_GPU=0 "$tmp/ml_gpu")" = "7" ] || fail "ml_gpu CLACK_GPU=0 output"
if [ "$host" = "Darwin arm64" ]; then
    nm "$tmp/ml_gpu" | grep -q '_clack_gpu_matmul_f32' || fail "--gpu flag did not route matmul_f32 to clack_gpu_matmul_f32"
fi

# 3. Manifest [build] gpu = true routes std::ml::matmul_f32 through GPU runtime.
mkdir -p "$tmp/pkg/src"
cat > "$tmp/pkg/clack.toml" <<'TOML'
[package]
name = "gpu_manifest"
version = "0.1.0"
[build]
gpu = true
TOML
cp "$tmp/no_gpu.cl" "$tmp/pkg/src/main.cl"
"$clack" build --release --no-cache -o "$tmp/pkg_bin" "$tmp/pkg" >/dev/null
[ "$("$tmp/pkg_bin")" = "7" ] || fail "manifest gpu=true output"
if [ "$host" = "Darwin arm64" ]; then
    nm "$tmp/pkg_bin" | grep -q '_clack_gpu_matmul_f32' || fail "manifest gpu=true did not route matmul_f32"
fi

# 4. Full std::gpu API: availability, matmul (auto/cpu/gpu), buffers, 1D/2D MSL kernels, error handling, CPU fallback.
cat > "$tmp/full_gpu.cl" <<'CL'
fn main() {
    let avail = std::gpu::available();
    let dev = std::gpu::device_name();
    let why = std::gpu::why_not();
    assert!(avail || !why.is_empty());

    let a: Vec<f32> = vec![1.0, 2.0, 3.0, 4.0, 5.0, 6.0];
    let b: Vec<f32> = vec![7.0, 8.0, 9.0, 10.0, 11.0, 12.0];
    let c_auto = std::gpu::matmul_f32(a.clone(), b.clone(), 2, 3, 2);
    assert_eq!(c_auto.len(), 4);
    assert!((c_auto[0] - 58.0).abs() < 1e-4);
    assert!((c_auto[1] - 64.0).abs() < 1e-4);
    assert!((c_auto[2] - 139.0).abs() < 1e-4);
    assert!((c_auto[3] - 154.0).abs() < 1e-4);

    let c_cpu = std::gpu::matmul_f32_on(a.clone(), b.clone(), 2, 3, 2, "cpu").unwrap();
    assert_eq!(std::gpu::last_device(), "cpu");
    assert!((c_cpu[3] - 154.0).abs() < 1e-4);

    if avail {
        assert!(!dev.is_empty());
        let c_gpu = std::gpu::matmul_f32_on(a.clone(), b.clone(), 2, 3, 2, "gpu").unwrap();
        assert_eq!(std::gpu::last_device(), "gpu");
        assert!((c_gpu[0] - 58.0).abs() < 1e-3);
        assert!((c_gpu[3] - 154.0).abs() < 1e-3);

        // Resident unified-memory buffers + MPS matmul_buf_f32
        let ba = std::gpu::buf_from_f32(a);
        let bb = std::gpu::buf_from_f32(b);
        let bc = std::gpu::buf_new(16);
        assert!(ba > 0 && bb > 0 && bc > 0);
        assert_eq!(std::gpu::buf_len(bc), 16);
        assert!(std::gpu::matmul_buf_f32(ba, bb, bc, 2, 3, 2));
        let out = std::gpu::buf_read_f32(bc, 4);
        assert!((out[0] - 58.0).abs() < 1e-3);
        assert!((out[3] - 154.0).abs() < 1e-3);
        std::gpu::buf_free(ba);
        std::gpu::buf_free(bb);
        std::gpu::buf_free(bc);
        // Freed handle must fail cleanly
        assert_eq!(std::gpu::buf_len(bc), 0);

        // Byte buffer roundtrip
        let raw: Vec<u8> = vec![10, 20, 30, 40];
        let br = std::gpu::buf_from_bytes(raw);
        assert_eq!(std::gpu::buf_len(br), 4);
        assert!(std::gpu::buf_write_bytes(br, vec![1u8, 2u8, 3u8, 4u8]));
        let rb = std::gpu::buf_read_bytes(br, 4);
        assert_eq!(rb.len(), 4);
        assert_eq!(rb[0], 1);
        assert_eq!(rb[3], 4);
        std::gpu::buf_free(br);

        // Custom MSL 1D + 2D compute kernels
        let src = "#include <metal_stdlib>\nusing namespace metal;\nkernel void saxpy(device float* x [[buffer(0)]], device float* y [[buffer(1)]], constant float& alpha [[buffer(2)]], uint id [[thread_position_in_grid]]) { y[id] = alpha * x[id] + y[id]; }\nkernel void fill2d(device float* g [[buffer(0)]], constant uint& w [[buffer(1)]], uint2 gid [[thread_position_in_grid]]) { uint idx = gid.y * w + gid.x; g[idx] = float(gid.x + gid.y * 10); }";
        let k1 = std::gpu::kernel_compile(src, "saxpy");
        let k2 = std::gpu::kernel_compile(src, "fill2d");
        assert!(k1 > 0 && k2 > 0);
        let vx: Vec<f32> = vec![1.0, 2.0, 3.0, 4.0];
        let vy: Vec<f32> = vec![10.0, 20.0, 30.0, 40.0];
        let bx = std::gpu::buf_from_f32(vx);
        let by = std::gpu::buf_from_f32(vy);
        let bufs1: Vec<i64> = vec![bx, by];
        let p1: Vec<u8> = vec![0x00u8, 0x00u8, 0x20u8, 0x40u8]; // 2.5f32 LE
        assert!(std::gpu::kernel_dispatch(k1, bufs1, p1, 4));
        let y_out = std::gpu::buf_read_f32(by, 4);
        assert!((y_out[0] - 12.5).abs() < 1e-4);
        assert!((y_out[3] - 50.0).abs() < 1e-4);
        std::gpu::buf_free(bx);
        std::gpu::buf_free(by);

        let bg = std::gpu::buf_new(24);
        let bufs2: Vec<i64> = vec![bg];
        let p2: Vec<u8> = vec![3u8, 0u8, 0u8, 0u8]; // 3u32 LE
        assert!(std::gpu::kernel_dispatch_2d(k2, bufs2, p2, 3, 2));
        let g_out = std::gpu::buf_read_f32(bg, 6);
        assert!((g_out[0] - 0.0).abs() < 1e-4);
        assert!((g_out[2] - 2.0).abs() < 1e-4);
        assert!((g_out[5] - 12.0).abs() < 1e-4);
        std::gpu::buf_free(bg);
        std::gpu::kernel_free(k1);
        std::gpu::kernel_free(k2);
    } else {
        // Clean failure when GPU forced on CPU-only / CLACK_GPU=0
        let forced = std::gpu::matmul_f32_on(a, b, 2, 3, 2, "gpu");
        assert!(forced.is_err());
    }
    println!("gpu_ok avail={}", avail);
}
CL
"$clack" build --release --no-cache -v -o "$tmp/full_gpu" "$tmp/full_gpu.cl" > "$tmp/build.log" 2>&1 || { cat "$tmp/build.log"; fail "full_gpu build"; }
if [ "$host" = "Darwin arm64" ]; then
    if grep -F "using the system's linker" "$tmp/build.log"; then fail "full_gpu fell back to system linker"; fi
    # Verify otool -L links ONLY libSystem (Metal/MPS loaded lazily via dlopen).
    non_sys=$(otool -L "$tmp/full_gpu" | tail -n +2 | grep -v '/usr/lib/libSystem.B.dylib' || true)
    [ -z "$non_sys" ] || fail "full_gpu linked extra dylibs: $non_sys"
fi
"$tmp/full_gpu" > "$tmp/out1" || fail "full_gpu run"
grep -q '^gpu_ok ' "$tmp/out1" || fail "full_gpu unexpected output: $(cat "$tmp/out1")"
# Forced CPU fallback via CLACK_GPU=0 must succeed cleanly on every platform.
out_cpu=$(CLACK_GPU=0 "$tmp/full_gpu") || fail "full_gpu CLACK_GPU=0 run"
[ "$out_cpu" = "gpu_ok avail=false" ] || fail "CLACK_GPU=0 expected avail=false, got: $out_cpu"

# 5. Also verify new Clack-first helpers (String::replace_once, fs::read_range, base64, run_timeout_stdin).
printf '0123456789abcdef' > "$tmp/range.txt"
cat > "$tmp/helpers.cl" <<CL
fn main() {
    let s = String::from("a-b-b");
    assert_eq!(s.replace_once("b", "X"), "a-X-b");
    let raw_b: Vec<u8> = vec![72u8, 105u8, 33u8];
    assert_eq!(std::encoding::base64::encode(&raw_b), "SGkh");
    let r = std::fs::read_range("$tmp/range.txt", 4, 6).unwrap();
    assert_eq!(r.len(), 6);
    assert_eq!(r[0], 52u8);
    assert_eq!(r[5], 57u8);
    // Large stdin with timeout_ms == 0 and closed stdout (regression for silent 64KB truncation)
    let big = "x".repeat(200000);
    let out_file = "$tmp/big_sink.bin";
    let args1: Vec<String> = vec![String::from("-c"), format!("exec 1>&- 2>&-; cat > '{}'", out_file)];
    let res1 = std::process::run_timeout_stdin("/bin/sh", args1, "", 0, big.clone());
    assert!(res1.ok);
    assert_eq!(std::fs::file_size(out_file), 200000);
    // Large stdin with short timeout on non-reading child must enforce timeout
    let args2: Vec<String> = vec![String::from("5")];
    let res2 = std::process::run_timeout_stdin("/bin/sleep", args2, "", 200, big);
    assert!(!res2.ok);
    assert_eq!(res2.exit_code, -1);
    println!("helpers_ok");
}
CL
"$clack" build --release --no-cache -o "$tmp/helpers" "$tmp/helpers.cl" >/dev/null
[ "$("$tmp/helpers")" = "helpers_ok" ] || fail "helpers output"
echo "ok   std::gpu Metal acceleration, CPU fallback, --gpu option, and helpers"
