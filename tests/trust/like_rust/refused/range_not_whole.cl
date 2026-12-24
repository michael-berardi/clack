// CL3004
fn main() { let n: u8 = 5; let r = match n { 0..=99 => 1, 101..=255 => 2 }; println!("{}", r); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
