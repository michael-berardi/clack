use std::panic::{catch_unwind, AssertUnwindSafe};
struct D(i64);
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } }
fn copy(a: &Vec<i64>, out: &mut Vec<i64>, n: usize) { for i in 0..n { out.push(a[i]); } }
fn two(a: &Vec<i64>, out: &mut Vec<i64>, k: &mut Vec<usize>, n: usize) { for i in 0..n { k.push(i); out.push(a[i] * 2); k.push(7); } }
fn count(a: &Vec<i64>, c: &mut usize, n: usize) -> i64 { let mut s = 0; for i in 0..n { *c += 1; s += a[i]; } s }
fn drops(a: &Vec<i64>, n: usize) { let mut v: Vec<D> = Vec::new(); for i in 0..n { v.push(D(a[i])); } println!("{}", v.len()); }
fn grow(v: &mut Vec<i64>) -> usize { for i in 0..1000 { v.push(i); } v.len() }
fn shrink(v: &mut Vec<i64>) -> usize { *v = vec![5]; 3 }
fn wide(v: &Vec<u8>, n: u128) -> u8 { let mut k: usize = 0; let mut s = 0u8; for _i in 0u128..n { s += v[k]; k += 1; } s }
fn wide_fill(a: &Vec<i64>, v: &mut Vec<i64>, n: u128) { for i in 0u128..n { v.push(a[i as usize]); } }
fn twice(v: &mut Vec<f64>, a: &[f64], n: usize) { for i in 0..n { v.push(a[i] * 2.0); } }
/* What a loop goes over, and its own name, are not the lists that it looks into. */
fn headers() {
    let w: Vec<i64> = vec![1, 2, 3];
    let mut lists: Vec<Vec<i64>> = vec![vec![10], vec![50]];
    for w in lists.iter_mut() { w[0] = 7; }
    println!("{:?} {:?}", w, lists);
    let row: Vec<i64> = vec![4, 5, 6];
    let mut s = 0;
    for row in row.chunks(1) { s = s * 10 + row[0]; }
    println!("{}", s);
    let mut v: Vec<i64> = vec![1, 2, 3];
    let mut s = 0;
    for i in 0..grow(&mut v) { s += v[i]; }
    println!("{}", s);
    let mut v: Vec<i64> = vec![1, 2, 3];
    let mut n = 0;
    for x in std::mem::take(&mut v) { n += x + v.len() as i64; }
    println!("{}", n);
    let r = catch_unwind(AssertUnwindSafe(|| { let mut v: Vec<i64> = vec![1, 2, 3]; let mut s = 0; for i in 0..shrink(&mut v) { s += v[i]; } s }));
    println!("{}", r.is_ok());
}
/* More rounds than a usize can count. */
fn long() {
    let r = catch_unwind(AssertUnwindSafe(|| wide(&vec![1, 1, 1, 1], (1u128 << 64) + 3)));
    println!("{}", r.is_ok());
    let a: Vec<i64> = (0..64).collect();
    let mut v: Vec<i64> = Vec::new();
    let beside: Vec<i64> = vec![9; 64];
    let r = catch_unwind(AssertUnwindSafe(|| wide_fill(&a, &mut v, (1u128 << 64) + 2)));
    println!("{} {} {}", r.is_ok(), v.len(), beside.iter().sum::<i64>());
}
fn main() {
    headers();
    long();
    let mut f: Vec<f64> = vec![0.5];
    twice(&mut f, &[1.0, 2.0], 2);
    let r = catch_unwind(AssertUnwindSafe(|| twice(&mut f, &[1.0, 2.0], 3)));
    println!("{} {:?}", r.is_ok(), f);
    let a = vec![1i64, 2, 3];
    let mut o: Vec<i64> = Vec::new();
    let r = catch_unwind(AssertUnwindSafe(|| copy(&a, &mut o, 5)));
    println!("{} {:?}", r.is_ok(), o);
    let mut k: Vec<usize> = Vec::new();
    let r = catch_unwind(AssertUnwindSafe(|| two(&a, &mut o, &mut k, 4)));
    println!("{} {:?} {:?}", r.is_ok(), o, k);
    let mut c = 0usize;
    let r = catch_unwind(AssertUnwindSafe(|| count(&a, &mut c, 9)));
    println!("{} {}", r.is_ok(), c);
    let mut n = 0i64;
    let mut m = 0u64;
    let r = catch_unwind(AssertUnwindSafe(|| { for i in 0..6usize { if a[i] > 1 { n += 1; } m += 1; } }));
    println!("{} {} {}", r.is_ok(), n, m);
    let mut p: Vec<i64> = Vec::new();
    let r = catch_unwind(AssertUnwindSafe(|| { for i in 0..6usize { p.push(a[i]); } }));
    println!("{} {:?}", r.is_ok(), p);
    let r = catch_unwind(AssertUnwindSafe(|| drops(&a, 4)));
    println!("{}", r.is_ok());
}
