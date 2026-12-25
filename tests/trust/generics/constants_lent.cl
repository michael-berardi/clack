const ZERO: i64 = 4;
fn low(v: &[i64]) -> &i64 { match v.first() { Some(x) => x, None => &-7 } }
fn pick<'a>(v: &'a Vec<u8>, i: usize) -> &'a u8 { if i < v.len() { &v[i] } else { &9 } }
fn yes() -> &'static bool { &true }
fn main() {
    let v = vec![1, 2]; let k = match v.get(7) { Some(x) => x, None => &0 }; println!("{}", k); println!("{} {}", low(&v), low(&[]));
    let b: Vec<u8> = vec![1]; println!("{} {} {}", pick(&b, 0), pick(&b, 3), yes()); let mut r = &0.5; { r = &1.5; } println!("{}", r); let c = v.last().unwrap_or(&0); println!("{}", c);
    let mut keep: Vec<&i64> = Vec::new(); for i in 0..3 { if i < 2 { keep.push(&v[i]); } else { keep.push(&40); } } println!("{:?}", keep); let z = { &ZERO }; println!("{}", z);
}
trait Zz { fn zz(&self) -> i64; }
