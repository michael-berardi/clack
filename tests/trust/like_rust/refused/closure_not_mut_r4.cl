// CL3008
fn tw<F: FnMut() -> i32>(mut f: F) -> i32 { f() + f() }
fn main() { let mut n = 1; let f = || { n += 1; n }; println!("{}", tw(&mut f)); println!("{}", n); }
