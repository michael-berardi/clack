fn count(b: &[u8]) -> i64 { let mut n = 0i64; for i in 0..b.len() { if b[i] == 7 { n += 1; } } n }
fn wide() -> i64 { let mut n = 0i64; let mut m = 0i64; for i in -1500000000i32..1500000002i32 { if i & 1048575 == 5 { n += 1; } m += 1; } n + m }
fn small() -> i64 { let mut n = 0i64; for i in i8::MIN..i8::MAX { if i != 3 { n += 1; } } n }
fn main() {
    let b: Vec<u8> = (0..1000).map(|x| (x % 9) as u8).collect(); println!("{} {} {}", count(&b), wide(), small());
    let mut v = vec![1usize, 2]; v.push(v.len()); v.insert(v.len() - 1, v[0] + 7); v.push(v[1] + v.len()); println!("{:?}", v);
    let mut w: Vec<Vec<usize>> = vec![vec![], vec![4]]; let n = w.len(); w[0].push(n); w.push(vec![w.len(), w[1][0]]); println!("{:?}", w);
}
