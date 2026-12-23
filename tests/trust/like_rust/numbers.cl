const N: usize = 3;
struct R { h: Vec<u64>, n: u64, o: Vec<Option<i64>> }
impl R {
    fn next(&mut self) -> u64 { self.n += 1; self.n }
    fn mix(&mut self) { self.h[0] = self.h[0].wrapping_add(self.next()); let k = self.o[1].unwrap_or(self.next() as i64); self.h.push(k as u64); }
}
fn fact(n: u64) -> u64 { if n < 2 { 1 } else { n * fact(n - 1) } }
fn size(n: i64) -> u8 { match n { 0 => 1, 1 => { 2 } 2 => n as u8, _ => if n > 9 { 9 } else { 3 } } }
fn sum(a: &[i64; N]) -> i64 { let mut t = 0; for i in 0..N { t += a[i]; } t }
fn main() {
    println!("{} {} {} {} {}", fact(20), size(0), size(1), size(2), size(12));
    let a: [i64; N] = [1, 2, 3]; println!("{} {}", sum(&a), a.len());
    println!("{} {}", 18446744073709551615u64 / 2, 18446744073709551615u64 % 10);
    println!("{} {}", 18446744073709551615u64 > 5, 200u8 as i64 + 100);
    let b = 0.1f32; let c: f32 = 1.0; let d = vec![1.0, 2.5];
    println!("{} {} {:?} {:?} {:?} {} {:.2} {:.2} {:>6?} {:>6} {:<6}|", b, c, c, 2.0, d, b * 3.0, 5, b, 1.0, b, b);
    let mut r = R { h: vec![1], n: 1, o: vec![Some(1), None] }; r.mix(); println!("{:?} {}", r.h, r.n);
}
