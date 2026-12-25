struct Pt { x: f64, y: f64, z: f64, vx: f64, vy: f64, vz: f64, mass: f64 }

fn step_pts(b: &mut Vec<Pt>, dt: f64) {
    let n = b.len();
    for i in 0..n {
        for j in (i + 1)..n {
            let dx = b[i].x - b[j].x;
            let dy = b[i].y - b[j].y;
            let dz = b[i].z - b[j].z;
            let d2 = dx * dx + dy * dy + dz * dz;
            let mag = dt / (d2 * std::math::sqrt(d2));
            let mj = b[j].mass;
            let mi = b[i].mass;
            b[i].vx -= dx * mj * mag;
            b[i].vy -= dy * mj * mag;
            b[i].vz -= dz * mj * mag;
            b[j].vx += dx * mi * mag;
            b[j].vy += dy * mi * mag;
            b[j].vz += dz * mi * mag;
        }
    }
    for i in 0..n {
        b[i].x += dt * b[i].vx;
        b[i].y += dt * b[i].vy;
        b[i].z += dt * b[i].vz;
    }
}

/* Must NOT fission because x is both read before sqrt and written after sqrt! */
fn step_overlap(b: &mut Vec<Pt>, dt: f64) {
    let n = b.len();
    for i in 0..n {
        for j in (i + 1)..n {
            let dx = b[i].x - b[j].x;
            let d2 = dx * dx + 1.0;
            let mag = dt / std::math::sqrt(d2);
            b[i].x += mag * 0.01;
            b[j].x -= mag * 0.01;
        }
    }
}

fn lockstep_count(lo: i64, hi: i64) -> i64 {
    let mut acc: i64 = 0;
    for px in lo..hi {
        let cr: f64 = 0.05 * (px as f64) - 0.8;
        let mut zr: f64 = 0.0;
        let mut zi: f64 = 0.0;
        let mut i: i64 = 0;
        while i < 50 && zr * zr + zi * zi <= 4.0 {
            let t = zr * zr - zi * zi + cr;
            zi = 2.0 * zr * zi + 0.15;
            zr = t;
            i += 1;
        }
        if i == 50 { acc += 1; }
    }
    acc
}

fn matmul_case(ni: usize, nk: usize, nj: usize, sc: usize) -> f64 {
    let mut a: Vec<f64> = vec![0.0; ni * nk];
    let mut b: Vec<f64> = vec![0.0; nk * nj];
    let mut c: Vec<f64> = vec![0.0; (if ni > 0 { (ni - 1) * sc + nj } else { 0 }) + 4];
    for i in 0..(ni * nk) { a[i] = ((i % 7) as f64) * 0.25 + 0.5; }
    for i in 0..(nk * nj) { b[i] = ((i % 5) as f64) * 0.5 - 0.75; }
    for i in 0..ni {
        for k in 0..nk {
            let s = a[i * nk + k];
            for j in 0..nj {
                c[i * sc + j] += s * b[k * nj + j];
            }
        }
    }
    let mut total: f64 = 0.0;
    for i in 0..c.len() { total += c[i]; }
    total
}

fn dp_swap_case(n: usize) -> (i64, i64) {
    let mut a: Vec<u8> = Vec::new();
    let mut b: Vec<u8> = Vec::new();
    for i in 0..n {
        a.push((97 + (i * 3) % 4) as u8);
        b.push((97 + (i * 5 + 1) % 4) as u8);
    }
    let mut prev: Vec<i64> = Vec::new();
    let mut cur: Vec<i64> = Vec::new();
    for j in 0..(n + 1) { prev.push(j as i64); cur.push(0); }
    for i in 1..(n + 1) {
        cur[0] = i as i64;
        for j in 1..(n + 1) {
            let cost: i64 = if a[i - 1] == b[j - 1] { 0 } else { 1 };
            let mut best = prev[j - 1] + cost;
            let del = prev[j] + 1;
            if del < best { best = del; }
            let ins = cur[j - 1] + 1;
            if ins < best { best = ins; }
            cur[j] = best;
        }
        for j in 0..(n + 1) {
            prev[j] = cur[j];
        }
    }
    /* Both prev and cur must hold the exact final row! */
    (prev[n], cur[n])
}

fn scan_case(vals: &mut Vec<usize>, start: usize) -> usize {
    let side = vals.len();
    let mut at = start;
    let mut i: usize = 0;
    while i < side {
        let sz = vals[i];
        vals[i] = at;
        at += sz;
        i += 1;
    }
    at
}

fn insertion(a: &mut Vec<i64>, lo: usize, hi: usize) {
    let mut i = lo + 1;
    while i < hi {
        let x = a[i];
        let mut j = i;
        while j > lo && a[j - 1] > x {
            a[j] = a[j - 1];
            j -= 1;
        }
        a[j] = x;
        i += 1;
    }
}

fn merge_two(a: &mut Vec<i64>, t: &mut Vec<i64>, lo: usize, mid: usize, hi: usize) {
    for i in lo..hi { t[i] = a[i]; }
    let mut i = lo;
    let mut j = mid;
    let mut k = lo;
    while i < mid && j < hi {
        if t[j] < t[i] { a[k] = t[j]; j += 1; } else { a[k] = t[i]; i += 1; }
        k += 1;
    }
    while i < mid { a[k] = t[i]; i += 1; k += 1; }
    while j < hi { a[k] = t[j]; j += 1; k += 1; }
}

fn key_of(i: i64) -> String {
    format!("{}", (i * 1000003) % 999983)
}

fn hist_and_scatter(data: &Vec<u64>, pos: &mut Vec<usize>, out: &mut Vec<u64>) {
    let side = pos.len();
    let mut i: usize = 0;
    while i < side { pos[i] = 0; i += 1; }
    i = 0;
    while i < data.len() {
        let k = (data[i] >> 34) as usize;
        pos[k] += 1;
        i += 1;
    }
    let mut at: usize = 0;
    i = 0;
    while i < side { let sz = pos[i]; pos[i] = at; at += sz; i += 1; }
    i = 0;
    while i < data.len() {
        let px = data[i];
        let k = (px >> 34) as usize;
        out[pos[k]] = px;
        pos[k] += 1;
        i += 1;
    }
}


/* 9. Both-ends merge on >= 16-element halves (sorted, all-equal, disjoint L>R, unsorted fallback) */
fn merge_big(a: &mut Vec<i64>, t: &mut Vec<i64>, lo: usize, mid: usize, hi: usize) -> usize {
    for q in lo..hi { t[q] = a[q]; }
    let mut i = lo; let mut j = mid; let mut k = lo;
    while i < mid && j < hi {
        if t[j] < t[i] { a[k] = t[j]; j += 1; } else { a[k] = t[i]; i += 1; }
        k += 1;
    }
    while i < mid { a[k] = t[i]; i += 1; k += 1; }
    while j < hi { a[k] = t[j]; j += 1; k += 1; }
    i + j + k
}

/* 10. Lockstep_for MUST NOT fire when suffix mutates outer state read by pre */
fn lockstep_carried() -> i64 {
    let mut acc: i64 = 1;
    for x in 0..20i64 {
        let start = acc + x;
        let mut k: i64 = 0;
        let mut s: i64 = start;
        while k < 5 {
            s += k;
            k += 1;
        }
        acc = (s % 97) + 1;
    }
    acc
}

/* 11. copy_swap_loop with 0 outer iterations */
fn copy_swap_zero() -> i64 {
    let mut prev: Vec<i64> = vec![10, 20, 30, 40];
    let mut curr: Vec<i64> = vec![1, 2, 3, 4];
    let m: usize = 4;
    for i in 5..5usize {
        curr[0] = i as i64;
        for j in 1..m {
            let v = prev[j] + curr[j - 1];
            curr[j] = v;
        }
        for j in 0..m { prev[j] = curr[j]; }
    }
    prev[0] + prev[3] + curr[0] + curr[3]
}


/* 12. Segmented sieve (large n >= 262144, custom initial Vec<bool>, and small fallback) */
fn run_sieve(n: usize, start_i: usize, clear_three: bool) -> i64 {
    let mut is_prime: Vec<bool> = vec![true; n + 1];
    is_prime[0] = false;
    is_prime[1] = false;
    if clear_three && n >= 3 { is_prime[3] = false; }
    let mut i: usize = start_i;
    while i * i <= n {
        if is_prime[i] {
            let mut j = i * i;
            while j <= n {
                is_prime[j] = false;
                j += i;
            }
        }
        i += 1;
    }
    let mut cnt: i64 = 0;
    for k in 0..(n + 1) { if is_prime[k] { cnt += 1; } }
    cnt * 10000 + (i as i64)
}

/* 13. Opus #3: zeroing with .len() and two Vecs in a row */
fn zero_two_len() -> u64 {
    let mut p1: Vec<u64> = vec![5; 8];
    let mut p2: Vec<u64> = vec![7; 8];
    let data: Vec<usize> = vec![0, 1, 2, 1, 3, 2, 1, 0];
    let mut i: usize = 0;
    while i < p1.len() { p1[i] = 0; i += 1; }
    i = 0;
    while i < p2.len() { p2[i] = 0; i += 1; }
    i = 0;
    while i < data.len() { let k = data[i]; p2[k] += 1; i += 1; }
    p1[0] + p2[1] * 10 + p2[2]
}

/* 14. Opus #4: copy_swap_loop edge cases (push, struct literal, shadow j, bound i) */
struct PairVal { a: i64 }
fn copy_swap_push() -> i64 {
    let mut prev: Vec<i64> = vec![1, 2, 3, 4];
    let mut cur: Vec<i64> = vec![0, 0, 0, 0];
    for i in 0..3usize {
        cur[0] = i as i64;
        for j in 1..4usize {
            let v = prev[j] + cur[j - 1];
            if j == 1 { prev.push(v); }
            cur[j] = v;
        }
        for j in 0..4usize { prev[j] = cur[j]; }
    }
    (prev.len() as i64) * 100 + (cur.len() as i64)
}
fn copy_swap_struct_read() -> i64 {
    let mut prev: Vec<i64> = vec![1, 2, 3, 4];
    let mut cur: Vec<i64> = vec![9, 8, 7, 6];
    let mut acc: i64 = 0;
    for i in 0..3usize {
        cur[0] = i as i64;
        for j in 1..4usize {
            let p = PairVal { a: cur[j] };
            acc += p.a;
            cur[j] = prev[j] + cur[j - 1];
        }
        for j in 0..4usize { prev[j] = cur[j]; }
    }
    acc + prev[3]
}
fn copy_swap_shadow_j() -> i64 {
    let mut prev: Vec<i64> = vec![1, 2, 3, 4];
    let mut cur: Vec<i64> = vec![0, 0, 0, 0];
    for i in 0..3usize {
        cur[0] = i as i64;
        for j in 1..4usize {
            let v = prev[j] + cur[j - 1];
            let j: usize = 1;
            let _ = j;
            cur[1] = v;
        }
        for j in 0..4usize { prev[j] = cur[j]; }
    }
    prev[1] + prev[2] + prev[3]
}
fn copy_swap_outer_i() -> i64 {
    let mut prev: Vec<i64> = vec![1, 2, 3, 4];
    let mut cur: Vec<i64> = vec![0, 0, 0, 0];
    let i: usize = 4;
    let _ = i;
    for i in 1..4usize {
        cur[0] = i as i64;
        for j in 1..i {
            cur[j] = prev[j] + cur[j - 1];
        }
        for j in 0..i { prev[j] = cur[j]; }
    }
    prev[0] + prev[1] + prev[2] + prev[3]
}

/* 15. Opus #5 & #12: triangular matmul with outer `i` in scope, and nj == 0 */
fn matmul_triangular() -> f64 {
    let a: Vec<f64> = vec![1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0];
    let b: Vec<f64> = vec![1.0, 1.0, 1.0, 2.0, 2.0, 2.0, 3.0, 3.0, 3.0];
    let mut c: Vec<f64> = vec![0.0; 9];
    let n: usize = 3;
    let i: usize = 3;
    let _ = i;
    for i in 0..n {
        for k in 0..i {
            let s = a[i * n + k];
            for j in 0..n { c[i * n + j] += s * b[k * n + j]; }
        }
    }
    let mut sum: f64 = 0.0;
    for q in 0..9usize { sum += c[q]; }
    /* Also nj == 0 (UBSan check) */
    let zero: usize = 0;
    for i in 0..n {
        for k in 0..n {
            let s = a[i * n + k];
            for j in 0..zero { c[i * n + j] += s * b[k * n + j]; }
        }
    }
    sum
}

/* 16. Opus #6: affine index `v[j * n + j]` with outer `j` in scope */
fn affine_outer_j(v: &Vec<i64>, n: usize, j: usize) -> i64 {
    let _ = j;
    let mut s: i64 = 0;
    for j in 0..n { s += v[j * n + j]; }
    s
}

/* 17. Opus #9: dual-cursor short-circuit `while i < n && j < m - 1` with n = 0, m = 0 */
fn dual_short_circuit(n: usize, m: usize) -> usize {
    let mut i: usize = 0;
    let mut j: usize = 0;
    let mut k: usize = 0;
    while i < n && j < m - 1 {
        if i < j { j += 1; } else { i += 1; }
        k += 1;
    }
    k
}

fn main() {
    /* 1. Pairwise fission across n = 0, 1, 2, 3, 5, 8, 9 */
    for n in [0usize, 1, 2, 3, 5, 8, 9] {
        let mut pts: Vec<Pt> = Vec::new();
        for i in 0..n {
            let f = (i as f64) + 1.0;
            pts.push(Pt { x: f * 1.1, y: -f * 0.7, z: f * 0.3, vx: 0.01 * f, vy: -0.02 * f, vz: 0.005 * f, mass: 0.1 * f });
        }
        step_pts(&mut pts, 0.01);
        step_pts(&mut pts, 0.01);
        let mut s: f64 = 0.0;
        for i in 0..pts.len() { s += pts[i].x + pts[i].y + pts[i].z + pts[i].vx + pts[i].vy + pts[i].vz; }
        println!("pw({})={:.12}", n, s);
    }
    /* Overlapping read/write field must stay exact */
    let mut ov: Vec<Pt> = Vec::new();
    for i in 0..4usize {
        let f = (i as f64) + 1.0;
        ov.push(Pt { x: f, y: 0.0, z: 0.0, vx: 0.0, vy: 0.0, vz: 0.0, mass: 1.0 });
    }
    step_overlap(&mut ov, 0.5);
    println!("ov={:.12}", ov[0].x + ov[1].x + ov[2].x + ov[3].x);

    /* 2. Lockstep 4-lane across remainders 0, 1, 2, 3 and negative bounds */
    println!("ls={} {} {} {} {}", lockstep_count(0, 0), lockstep_count(0, 1), lockstep_count(0, 2), lockstep_count(-7, 20), lockstep_count(0, 32));

    /* 3. Matmul unroll-and-jam across ni = 0,1,3,4,5,7,8 AND overlapping stride sc < nj! */
    println!("mm={:.6} {:.6} {:.6} {:.6} {:.6}",
        matmul_case(0, 4, 4, 4), matmul_case(3, 5, 6, 6), matmul_case(5, 7, 8, 8),
        matmul_case(8, 6, 5, 5), matmul_case(5, 4, 6, 3));

    /* 4. DP copy-swap across n = 0, 1, 2, 7, 15 (check BOTH prev[n] and cur[n]!) */
    for n in [0usize, 1, 2, 7, 15] {
        let (p, c) = dp_swap_case(n);
        println!("dp({})={} {}", n, p, c);
    }

    /* 5. 8-wide exclusive prefix scan across lengths 0, 1, 7, 8, 9, 17 + huge value >= 2^60 */
    for len in [0usize, 1, 7, 8, 9, 17] {
        let mut v: Vec<usize> = Vec::new();
        for i in 0..len { v.push((i * 3 + 1) % 11); }
        let end = scan_case(&mut v, 5);
        let mut s: usize = end;
        for i in 0..v.len() { s += v[i]; }
        println!("scan({})={}", len, s);
    }
    let mut big: Vec<usize> = vec![1, 2, 3, 4, 1152921504606846976, 5, 6, 7, 8, 9];
    let bend = scan_case(&mut big, 10);
    println!("scan_big={} {}", bend, big[5]);

    /* 6. Insertion + dual-cursor merge */
    let mut arr: Vec<i64> = vec![9, 3, 7, 1, 8, 2, 6, 4, 5, 0, -3, 12, 11, -1, 4, 2];
    let mut tmp: Vec<i64> = vec![0; arr.len()];
    insertion(&mut arr, 0, 8);
    insertion(&mut arr, 8, 16);
    merge_two(&mut arr, &mut tmp, 0, 8, 16);
    println!("sort={} {} {}", arr[0], arr[7], arr[15]);

    /* 7. Stack map key (direct format!, helper fn, non-int format!, get/contains/remove) */
    let mut m: Map<String, i64> = Map::new();
    for i in 0..100i64 { m.insert(key_of(i), i * 10); }
    m.insert(format!("{}", -42i64), 999);
    m.insert(format!("{}", "hello"), 777);
    let mut hits: i64 = 0;
    for i in 0..100i64 {
        if m.contains(&format!("{}", (i * 1000003) % 999983)) { hits += 1; }
    }
    let g1 = match m.get(&format!("{}", -42i64)) { Some(v) => v, None => -1 };
    let g2 = match m.get(&format!("{}", "hello")) { Some(v) => v, None => -1 };
    println!("map={} {} {} {}", m.len(), hits, g1, g2);

    /* 8. Histogram zero_vec + scatter bounded */
    let mut data: Vec<u64> = Vec::new();
    for i in 0..64u64 { data.push(((i * 7) % 16) * 17179869184 + i); }
    let mut pos: Vec<usize> = vec![99; 16];
    let mut out: Vec<u64> = vec![0; 64];
    hist_and_scatter(&data, &mut pos, &mut out);
    println!("hist={} {}", out[0] >> 34, out[63] >> 34);

    /* 9. Both-ends merge: sorted, disjoint L>R (i==0), all-equal, and UNSORTED fallback! */
    let mut ba: Vec<i64> = Vec::new();
    let mut bt: Vec<i64> = vec![0; 48];
    for q in 0..24i64 { ba.push(q * 3 - 20); }
    for q in 0..24i64 { ba.push(q * 2 - 10); }
    let s1 = merge_big(&mut ba, &mut bt, 0, 24, 48);
    let mut ok_b = true;
    for q in 1..48usize { if ba[q - 1] > ba[q] { ok_b = false; } }
    let mut da: Vec<i64> = Vec::new();
    for q in 0..20i64 { da.push(1000 + q); }
    for q in 0..20i64 { da.push(-1000 + q); }
    let s2 = merge_big(&mut da, &mut bt, 0, 20, 40);
    let mut ea: Vec<i64> = vec![7; 36];
    let s3 = merge_big(&mut ea, &mut bt, 0, 18, 36);
    /* Unsorted left half: both-ends MUST fall back to exact forward merge! */
    let mut ua: Vec<i64> = Vec::new();
    for q in 0..20i64 { ua.push(20 - q); }
    for q in 0..20i64 { ua.push(q); }
    let s4 = merge_big(&mut ua, &mut bt, 0, 20, 40);
    println!("bmerge={} {} {} {} {} {} {} {}", ok_b, s1, da[0], da[39], s2, s3, s4, ua[0] * 100 + ua[19] * 10 + ua[39]);

    /* 10 & 11. Hardened edge cases */
    println!("carried={} csz={}", lockstep_carried(), copy_swap_zero());

    /* 12..17: Segmented sieve + Opus review regression cases */
    println!("sieve={} {} {} {}", run_sieve(300000, 2, false), run_sieve(300000, 2, true), run_sieve(300000, 3, false), run_sieve(100, 2, false));
    println!("zt={} csp={} css={} csj={} csi={}", zero_two_len(), copy_swap_push(), copy_swap_struct_read(), copy_swap_shadow_j(), copy_swap_outer_i());
    let av: Vec<i64> = vec![1,2,3,4,5,6,7,8,9];
    println!("mmt={:.1} aff={} dsc={}", matmul_triangular(), affine_outer_j(&av, 3, 2), dual_short_circuit(0, 0));
}
