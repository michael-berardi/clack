// Lists in loops that only look into them: where they are and how long is read once, an element that was read is not read again, and a `while` that
// counts up to an end asks once whether all it touches is inside. None of that may be seen, also where a program does everything to upset it.
use std::panic::{catch_unwind, AssertUnwindSafe};

const N: usize = 6;

fn scatter(keys: &Vec<u64>, pos: &mut Vec<usize>, out: &mut Vec<u64>) {
    let mut i = 0;
    while i < keys.len() {
        let x = keys[i];
        let k = (x >> 34) as usize;
        out[pos[k]] = x;
        pos[k] += 1;
        i += 1;
    }
}
fn sort(keys: &Vec<u64>, kinds: usize) -> Vec<u64> {
    let mut pos = vec![0usize; kinds];
    let mut out = vec![0u64; keys.len()];
    let mut i = 0;
    while i < keys.len() { let k = (keys[i] >> 34) as usize; pos[k] += 1; i += 1; }
    let mut at = 0;
    i = 0;
    while i < kinds { let n = pos[i]; pos[i] = at; at += n; i += 1; }
    scatter(keys, &mut pos, &mut out);
    out
}
// What an index names is written to, in between.
fn own_index(v: &mut Vec<usize>) {
    let mut k = 0;
    while k < 4 {
        let p = v[k];
        v[p] = 0;         // may be v[k] itself
        v[k] += 1;
        k += 1;
    }
}
fn moved_index(a: &mut Vec<i64>, b: &Vec<i64>) -> i64 {
    let mut s = 0;
    let mut j: usize = 0;
    for i in 0..4 {
        let x = b[j];
        j = (j + 3) % b.len();
        let y = b[j];     // another place, by the same name
        a[i] = x * 10 + y;
        let t = a[i];
        a[i] = t + 1;
        a[i] += t;
        s += a[i];
    }
    s
}
fn shadowed(v: &Vec<i64>) -> i64 {
    let k: usize = 1;
    let mut s = 0;
    for _ in 0..2 {
        let a = v[k];
        let k: usize = 2;
        let b = v[k];
        s = s * 100 + a * 10 + b;
    }
    s
}
fn var_kept(v: &mut Vec<i64>) -> i64 {
    let mut s = 0;
    let k: usize = 0;
    for _ in 0..3 {
        let mut x = v[k];
        x += 5;           // the name has another value than the element
        s += x + v[k];
        v[k] += 1;
    }
    s
}
fn through_ref(v: &mut Vec<i64>) -> i64 {
    let k: usize = 1;
    let mut s = 0;
    for _ in 0..3 {
        let x = v[k];
        { let r = &mut v[k]; *r += 10; }
        s += v[k] - x;
        v[k] += 1;
    }
    s + v[1]
}
fn in_branches(v: &mut Vec<i64>) -> i64 {
    let mut i = 0;
    let mut s = 0;
    while i < v.len() {
        let x = v[i];
        if x % 2 == 0 { v[i] = x / 2; } else { v[i] = 3 * x + 1; }
        s += v[i];
        v[i] += x;
        i += 1;
    }
    s
}
// Ends of all kinds.
fn up_to(v: &mut Vec<i64>, end: usize) { let mut i = 0; while i <= end { v[i] = i as i64; i += 1; } }
fn by_steps(v: &mut Vec<i64>, from: usize, step: usize) -> i64 { let mut j = from; let mut n = 0; while j < v.len() { v[j] = -1; n += 1; j += step; } n }
fn before_and_after(v: &Vec<i64>, from: i32, end: i32) -> i64 { let mut i = from; let mut s = 0; while i < end { s = s * 2 + v[(i - 1) as usize] + v[(i + 1) as usize]; i += 1; } s }
fn searched(v: &Vec<i64>, x: i64) -> usize { let mut i = 0; while i < v.len() && v[i] != x { i += 1; } i }
fn leaves(v: &Vec<i64>) -> i64 { let mut i = 0; let mut s = 0; while i < N { if v[i] == 4 { break; } s += v[i]; i += 1; } s * 100 + i as i64 }
fn passes_over(v: &Vec<i64>) -> i64 { let mut i = 0; let mut s = 0; while i < N { let x = v[i]; i += 1; if x % 2 == 1 { continue; } s += x; } s }
fn grows(v: &mut Vec<i64>) -> usize { let mut i = 0; while i < v.len() { if v[i] < 3 { let x = v[i]; v.push(x + 1); } i += 1; } v.len() }
fn end_moves(v: &Vec<i64>) -> i64 { let mut i = 0; let mut end = 2; let mut s = 0; while i < end { if end < v.len() { end += 1; } s += v[i]; i += 1; } s }
fn grid(v: &mut Vec<f64>, w: usize, h: usize) -> f64 {
    let mut s = 0.0;
    for y in 0..h { let mut x = 0; while x < w { v[y * w + x] += (x + y) as f64; s += v[y * w + x]; x += 1; } }
    s
}
fn many(v: &mut Vec<Vec<i64>>) -> i64 {
    let mut i = 0;
    let mut s = 0;
    while i < v.len() { let n = v[i].len(); v[i].push(n as i64); s += v[i][n] + v[i][0]; i += 1; }
    s
}
fn same_cell(v: &mut Vec<u8>, by: &Vec<u8>) -> u32 { let mut i = 0; let mut s = 0u32; while i < by.len() { let k = by[i] as usize; v[k] += 1; s += v[k] as u32; i += 1; } s }

fn insertion(v: &mut Vec<i64>, lo: usize) {
    let mut i = lo + 1;
    while i < v.len() {
        let x = v[i];
        let mut j = i;
        while j > lo && v[j - 1] > x { v[j] = v[j - 1]; j -= 1; }
        v[j] = x;
        i += 1;
    }
}
fn back(v: &Vec<i64>, from: usize, to: usize) -> i64 { let mut j = from; let mut s = 0; while j >= to { s = s * 3 + v[j]; if j == 0 { break; } j -= 1; } s }
fn back_signed(v: &Vec<i64>, from: i64, to: i64) -> i64 { let mut j = from; let mut s = 0; while j > to { s = s * 3 + v[j as usize]; j -= 1; } s }
fn back_two(v: &Vec<i64>, from: usize) -> i64 { let mut j = from; let mut s = 0; while j > 0 { s += v[j - 2]; j -= 1; } s }
// Two that count together.
fn copy(to: &mut Vec<i64>, at: usize, from: &Vec<i64>, a: usize, b: usize) -> usize { let mut i = a; let mut k = at; while i < b { to[k] = from[i]; i += 1; k += 1; } k }
fn copy_for(to: &mut Vec<i64>, at: i32, from: &Vec<i64>) -> i32 { let mut k = at; for i in 0..from.len() { to[k as usize] = from[i]; k += 1; } k }
fn copy_some(to: &mut Vec<i64>, from: &Vec<i64>) -> usize { let mut k = 0; for i in 0..from.len() { if from[i] > 1 { to[k] = from[i]; k += 1; } } k }
fn copy_until(to: &mut Vec<i64>, from: &Vec<i64>) -> usize { let mut k = 0; let mut i = 0; while i < from.len() { if from[i] == 3 { break; } to[k] = from[i]; i += 1; k += 1; } k }
fn copy_twice(to: &mut Vec<i64>, from: &Vec<i64>) -> usize { let mut k = 0; let mut i = 0; while i < from.len() { to[k] = from[i]; k += 1; to[k] = -from[i]; k += 1; i += 1; } k }
fn copy_back(to: &mut Vec<i64>, from: &Vec<i64>) -> usize { let mut k = 0; for i in (0..from.len()).rev() { to[k] = from[i]; k += 1; } k }
fn merge(a: &Vec<i64>, b: &Vec<i64>, to: &mut Vec<i64>) {
    let mut i = 0; let mut j = 0; let mut k = 0;
    while i < a.len() && j < b.len() { if b[j] < a[i] { to[k] = b[j]; j += 1; } else { to[k] = a[i]; i += 1; } k += 1; }
    while i < a.len() { to[k] = a[i]; i += 1; k += 1; }
    while j < b.len() { to[k] = b[j]; j += 1; k += 1; }
}
fn hidden(v: &Vec<i64>) -> i64 { let mut s = 0; for i in 0..3 { let i = i + 2; s += v[i]; } s }
fn hidden_while(v: &Vec<i64>) -> i64 { let mut i = 0; let mut s = 0; while i < 3 { { let i = i + 2; s += v[i]; } i += 1; } s }
fn looked_after(v: &Vec<i64>) -> i64 { let mut i = 0; let mut s = 0; while i < v.len() { i += 1; s += v[i]; } s }

fn stops(name: &str, f: impl FnOnce()) { println!("{}: {}", name, if catch_unwind(AssertUnwindSafe(f)).is_err() { "stopped" } else { "went on" }); }

fn main() {
    let keys: Vec<u64> = (0..50u64).map(|i| (((i * 37) % 11) << 34) | i).collect();
    let mut want = keys.clone();
    want.sort();
    println!("{}", sort(&keys, 11) == want);
    stops("too few kinds", || { sort(&keys, 10); });
    let mut v = vec![1, 1, 2, 0, 5];
    own_index(&mut v);
    println!("{:?}", v);
    let mut a = vec![0; 4];
    println!("{} {:?}", moved_index(&mut a, &vec![1, 2, 3, 4, 5]), a);
    println!("{} {}", shadowed(&vec![1, 2, 3]), var_kept(&mut vec![1]));
    println!("{}", through_ref(&mut vec![0, 1]));
    let mut b = vec![1, 2, 3, 4];
    println!("{} {:?}", in_branches(&mut b), b);
    let mut c = vec![9; 5];
    up_to(&mut c, 4);
    println!("{:?} {} {:?}", c.clone(), by_steps(&mut c, 1, 3), c);
    stops("one too far", || { let mut c = vec![9; 5]; up_to(&mut c, 5); });
    let mut half = vec![9; 5];
    let _ = catch_unwind(AssertUnwindSafe(|| up_to(&mut half, 70)));
    println!("{:?}", half);  // what was written before the end is there
    println!("{}", before_and_after(&vec![1, 2, 3, 4], 1, 3));
    stops("before the first", || { before_and_after(&vec![1, 2, 3, 4], 0, 3); });
    stops("after the last", || { before_and_after(&vec![1, 2, 3, 4], 1, 4); });
    println!("{}", before_and_after(&vec![1], 5, -3));
    println!("{} {} {}", searched(&vec![4, 5, 6], 6), searched(&vec![4, 5, 6], 7), searched(&vec![], 7));
    println!("{} {}", leaves(&vec![1, 2, 4]), passes_over(&vec![1, 2, 3, 4, 5, 6]));
    stops("no end in there", || { leaves(&vec![1, 2, 3]); });
    println!("{} {}", grows(&mut vec![0, 3, 1]), end_moves(&vec![1, 2, 3, 4]));
    println!("{}", grid(&mut vec![0.5; 12], 4, 3));
    stops("grid", || { grid(&mut vec![0.5; 11], 4, 3); });
    println!("{}", many(&mut vec![vec![5], vec![6, 7]]));
    println!("{}", same_cell(&mut vec![0, 0, 0], &vec![2, 0, 2, 2]));
    let mut d = vec![9, 5, 1, 4, 1, 3];
    insertion(&mut d, 1);
    println!("{:?} {} {} {}", d, back(&d, 5, 2), back(&d, 2, 0), back_signed(&d, 3, -1));
    println!("{} {}", back(&d, 1, 4), back_signed(&d, -4, -2));
    stops("back from too far", || { back(&vec![1, 2], 2, 0); });
    stops("back to below 0", || { back_signed(&vec![1, 2], 1, -2); });
    stops("back by two", || { back_two(&vec![1, 2, 3], 3); });
    let mut t = vec![0; 6];
    println!("{} {:?}", copy(&mut t, 2, &vec![1, 2, 3, 4, 5], 1, 5), t);
    println!("{} {}", copy(&mut t, 6, &vec![1], 1, 1), copy(&mut t, 9, &vec![1], 3, 2));
    println!("{} {:?}", copy_for(&mut t, 1, &vec![7, 8]), t);
    println!("{} {} {:?}", copy_some(&mut t, &vec![1, 2, 1, 3]), copy_until(&mut t, &vec![9, 9, 3, 9, 9, 9, 9]), t);
    println!("{} {} {:?}", copy_twice(&mut t, &vec![1, 2]), copy_back(&mut t, &vec![1, 2, 3]), t);
    let mut full = vec![0; 3];
    let _ = catch_unwind(AssertUnwindSafe(|| { copy(&mut full, 1, &vec![1, 2, 3, 4], 0, 4); }));
    println!("{:?}", full);
    stops("no room", || { let mut t = vec![0; 3]; copy_for(&mut t, 2, &vec![1, 2]); });
    stops("starts below 0", || { let mut t = vec![0; 3]; copy_for(&mut t, -1, &vec![1, 2]); });
    stops("twice as many", || { let mut t = vec![0; 3]; copy_twice(&mut t, &vec![1, 2]); });
    let mut m = vec![0; 7];
    merge(&vec![1, 4, 6, 9], &vec![2, 3, 7], &mut m);
    println!("{:?}", m);
    stops("merge", || { let mut m = vec![0; 6]; merge(&vec![1, 4, 6, 9], &vec![2, 3, 7], &mut m); });
    println!("{} {}", hidden(&vec![1, 2, 3, 4, 5]), hidden_while(&vec![1, 2, 3, 4, 5]));
    stops("hidden", || { hidden(&vec![1, 2, 3]); });
    stops("hidden while", || { hidden_while(&vec![1, 2, 3]); });
    stops("looked at after", || { looked_after(&vec![1, 2, 3]); });
    stops("a byte is full", || { same_cell(&mut vec![255, 0], &vec![1, 0]); });
    stops("endless sum", || { let mut j = usize::MAX - 3; while j <= usize::MAX - 1 { j += 2; } });
}
