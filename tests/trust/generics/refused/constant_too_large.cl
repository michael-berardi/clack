// CL3003
fn f(c: bool, x: &u8) -> &u8 { if c { x } else { &300 } }
fn main() { println!("{}", f(false, &1)); }
