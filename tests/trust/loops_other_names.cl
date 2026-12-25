use std::panic::{catch_unwind, AssertUnwindSafe};
/* A list that is changed by another name: by what the loop goes over, or in a round that does not come back to that name. */
fn grow(v: &mut Vec<i64>) { for i in 0..1000 { v.push(i); } }
fn f1(k: usize) -> i64 { let mut v: Vec<i64> = vec![1, 2, 3]; let r = &mut v; let mut s = 0; let mut i = 0;
  while i < 9 { if i == k { grow(r); s += v[900]; s += v.len() as i64; break; } s += 1; i += 1; } s }
fn f2(k: usize) -> i64 { let mut v: Vec<i64> = vec![1, 2, 3, 4, 5]; let r = &mut v; let mut s = 0;
  for i in 0..5usize { if i == k { grow(r); v[i] = 70; s += v[i]; break; } s += 1; } s + v[k] }
fn f3(k: usize) -> i64 { let mut v: Vec<i64> = vec![1, 2, 3, 4, 5]; let r = &mut v; let mut s = 0;
  for i in 0..5usize { if i == k { *r = vec![7; 50]; s += v[i] + v[49]; break; } s += i as i64; } s }
fn f4(k: usize) -> i64 { let mut v: Vec<i64> = vec![1, 2, 3, 4, 5]; let mut s = 0;
  'o: for t in 0..3 { let r = &mut v; let mut i = 0; while i < 5 { if i == k { r.push(t); r.extend(vec![5; 400]); s += v[i] + v.len() as i64; continue 'o; } s += r[0]; i += 1; } } s }
fn f5(k: usize) -> i64 { let mut v: Vec<i64> = vec![1, 2, 3, 4, 5]; let r = &mut v; let mut i = 0;
  loop { if i == k { grow(r); return v[i] + v[800] + v.len() as i64; } i += 1; } }
fn f6() -> i64 { let mut v: Vec<i64> = vec![1, 2, 3, 4, 5]; let mut w: Vec<i64> = vec![0]; let mut r = &mut v; let mut s = 0;
  for i in 0..5usize { grow(r); s += v[i] + v.len() as i64; r = &mut w; } s + w.len() as i64 }
fn f7() -> i64 { let mut v: Vec<i64> = vec![1, 2, 3]; let mut w: Vec<i64> = vec![0]; let mut r = &mut v;
  for i in 0..5 { r.push(i); r.extend(vec![1; 90]); v.push(i * 2); r = &mut w; } v.iter().sum::<i64>() * 1000 + w.len() as i64 }
fn f8() -> i64 { let mut v: Vec<i64> = vec![1, 2, 3]; let mut s = 0; let mut rs = vec![&mut v];
  for r in rs.iter_mut() { grow(r); s += v[700] + v.len() as i64; break; } s }
fn f9(xs: &Vec<i64>, k: i64) -> usize { let mut at = 0; for x in xs.iter() { if *x == k { return at + xs.len(); } at += xs[at] as usize * 0 + 1; } 99 }
fn grown(v: &mut Vec<i64>) -> usize { grow(v); v.len() }
struct W<'a> { v: &'a mut Vec<i64> }
impl<'a> W<'a> { fn grow(&mut self) -> usize { for i in 0..1000 { self.v.push(i); } self.v.len() } }
fn grow_list(v: &mut Vec<i64>) -> Vec<usize> { for i in 0..500 { v.push(i); } vec![0, 400] }
/* Elements that are found by elements. */
/* A panic is caught: what was done before it is there, and no more. */
fn down(a: &Vec<i64>, o: &mut Vec<i64>, n: usize) { for i in (0..n).rev() { o.push(a[i]); } }
fn far(a: &Vec<i64>, o: &mut Vec<i64>, n: usize) { for i in 0..n { o.push(a[i]); } }
fn small(o: &mut Vec<u8>, lo: i8, hi: i8) { for i in lo..hi { o.push(i as u8); o.push(1); } }
fn both(o: &mut Vec<i64>, p: &mut Vec<String>, n: i32) { for i in -3..n { p.push(format!("{}", i)); o.push(i as i64); let mut k: Vec<i32> = Vec::new(); for j in 0..i { k.push(j); } o.push(k.len() as i64); } }
fn tally_f(o: &mut Vec<i64>, mut n: u64) -> u64 { for i in 0..o.len() { o[i] = 1; n += 1; } n }
fn tally_g(o: &mut Vec<i64>, mut n: u64) -> u64 { for i in 0..5i64 { o.push(i); n += 1; } n }
fn tally_h(o: &mut Vec<i64>, a: &[i64], k: usize, mut n: u64) -> u64 { for i in 0..k { o.push(a[i]); n += 1; } n }
fn part0() {
    println!("{} {} {} {} {} {} {} {} {}", f1(2), f2(2), f3(3), f4(1), f5(1), f6(), f7(), f8(), f9(&vec![4, 5, 6], 6));
}
fn part1() {
    let mut v: Vec<i64> = vec![1, 2, 3]; let r = &mut v; let mut s = 0; for i in 0..grown(r) { s += v[i]; } println!("{}", s);
}
fn part2() {
    let mut v: Vec<i64> = vec![1, 2, 3]; let mut s = 0; let mut w = W { v: &mut v }; for i in 0..w.grow() { s += v[i]; } println!("{}", s);
}
fn part3() {
    let mut v: Vec<i64> = vec![1, 2, 3]; let mut s = 0; let r = &mut v; for i in grow_list(r) { s += v[i]; } println!("{}", s);
    let mut v: Vec<i64> = vec![1, 2, 3]; let r = &mut v; for (k, i) in grow_list(r).into_iter().enumerate() { s += v[i] + k as i64; } println!("{}", s);
    let mut v: Vec<i64> = vec![1, 2, 3]; let r = &mut v; for i in (0..grow_list(r).len()).rev() { v[i] += 1; s += v[i]; } println!("{} {}", s, v.len());
    let mut v: Vec<i64> = vec![1, 2, 3]; let r = &mut v; for i in (0..grow_list(r).len() * 100).step_by(50) { s += v[i]; } println!("{}", s);
    let mut p = (vec![1i64, 2], 5usize); { let (a, b) = &mut p; for i in 0..*b { a.push(i as i64); *b += 0; } } println!("{:?}", p);
}
fn part4() {
    let p = vec![2usize, 0, 1]; let mut b = [[1i64, 2], [3, 4], [5, 6]]; for i in 0..3 { b[p[i]][0] = 9; b[p[i]][1] += 1; } println!("{:?}", b);
}
fn part5() {
    let a = vec![1i64, 2, 3]; let mut o: Vec<i64> = vec![9];
    down(&a, &mut o, 3); println!("{:?}", o);
    println!("{} {:?}", catch_unwind(AssertUnwindSafe(|| down(&a, &mut o, 5))).is_ok(), o);
    println!("{} {:?}", catch_unwind(AssertUnwindSafe(|| far(&a, &mut o, 1 << 50))).is_ok(), o);
    println!("{} {:?}", catch_unwind(AssertUnwindSafe(|| far(&a, &mut o, usize::MAX))).is_ok(), o);
    let mut b: Vec<u8> = Vec::new(); small(&mut b, -128, 127); small(&mut b, 5, -5); println!("{} {:?}", b.len(), &b[..6]);
    let mut p: Vec<String> = Vec::new(); both(&mut o, &mut p, 5); println!("{:?} {:?}", o, p);
    let mut big: Vec<u8> = Vec::new(); for i in 0..70_000_000usize { big.push((i % 251) as u8); } println!("{} {} {}", big.len(), big[67108863], big[67108865]);
}
fn part6() {
    let mut o = vec![0i64; 5]; let r = catch_unwind(AssertUnwindSafe(|| tally_f(&mut o, u64::MAX - 2))); println!("{} {:?}", r.is_ok(), o);
    let mut o = vec![]; let r = catch_unwind(AssertUnwindSafe(|| tally_g(&mut o, u64::MAX - 2))); println!("{} {:?}", r.is_ok(), o);
}
fn part7() {
    for k in [3usize, 5] { let mut o = vec![]; let r = catch_unwind(AssertUnwindSafe(|| tally_h(&mut o, &[1, 2, 3], k, u64::MAX - 1))); println!("{} {:?}", r.is_ok(), o); }
}
/* A round that ends the program does not come back to the name either; names in a list; a name of what a list is looked into with. */
fn stop(s: i64) -> ! { panic!("{}", s) }
fn ends(k: usize, how: i64) -> i64 {
    let mut v: Vec<i64> = vec![1, 2, 3, 4, 5]; let r = &mut v; let mut s = 0;
    for i in 0..5usize { if i == k { grow(r); s += v[i] + v[i * 400] + v.len() as i64; println!("{}", s); if how == 0 { panic!("{}", s); } stop(s); } s += i as i64; }
    s
}
fn listed(k: usize) -> i64 {
    let mut v: Vec<i64> = vec![1, 2, 3, 4, 5]; let mut rs = vec![&mut v]; let mut s = 0;
    for i in 0..5usize { if i == k { rs[0].extend(vec![5; 5000]); v[i] = 77; s += v[i] + v[i * 900]; break; } s += i as i64; }
    s * 100 + v[k]
}
fn found_by(n: usize) -> i64 {
    let v: Vec<i64> = vec![1, 2, 3, 4, 5]; let mut j = 0usize; let p = &mut j; let mut s = 0;
    for i in 0..5usize { if i == 2 { *p = n; s += v[j]; break; } s += i as i64; }
    s
}
fn stands_for_another(n: usize) -> i64 {
    let mut v: Vec<i64> = vec![1, 2, 3, 4, 5]; let mut m = 0usize; let mut j = 1usize; let mut p = &mut j;
    for i in 0..5usize { *p = n; v[j] += 6; p = &mut m; v[i] += 1; }
    v.iter().sum()
}
fn part8() {
    for how in 0..2 { println!("{}", catch_unwind(AssertUnwindSafe(|| ends(2, how))).is_ok()); }
    println!("{} {} {}", listed(2), found_by(4), stands_for_another(3));
    println!("{} {}", catch_unwind(|| found_by(100000)).is_ok(), catch_unwind(|| stands_for_another(5)).is_ok());
}
fn main() {
    part0();
    part1();
    part2();
    part3();
    part4();
    part5();
    part6();
    part7();
    part8();
}
