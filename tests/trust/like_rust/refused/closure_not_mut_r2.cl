// CL3008
fn tw(f: &mut dyn FnMut() -> i32) -> i32 { f() } fn main() { let mut n = 1; let f = || { n += 1; n }; println!("{}", tw(&mut f)); }
