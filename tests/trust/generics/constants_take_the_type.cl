fn a(v: &Vec<u8>, i: usize) -> &u8 { match v.get(i) { Some(x) => { x } None => { &7 } } }
fn b(c: i64, x: &u8) -> &u8 { if c > 1 { x } else if c > 0 { &8 } else { &0 } }
fn f(x: &u16) -> u16 { *x + 1 }
fn main() { let v: Vec<u8> = vec![1]; println!("{} {} {} {} {}", a(&v, 0), a(&v, 4), b(2, &3), b(1, &3), f(&65534)); println!("{} {} {} {}", c(&v, 0), c(&v, 1), d(&v, 1), d(&v, 2)); }
fn c(v: &Vec<u8>, n: i64) -> &u8 { if n == 0 { &8 } else { &v[0] } }
fn d(v: &Vec<u8>, n: i64) -> &u8 { match n { 0 => &8, 1 => &9, _ => &v[0] } }
trait Zz { fn zz(&self) -> i64; }
