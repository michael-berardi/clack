fn plain(n: i32) -> i32 { n + 1 } mod m { pub fn f() {} } struct S; impl S { fn g() -> i32 { 1 } }
fn main() { let b = plain as *const () as usize; let c = m::f as *const () as usize; println!("{} {} {}", b != 0, c != 0, b == c); println!("{}", b == plain as *const () as usize); let d = 5 as usize; println!("{}", d + S::g() as usize); let plain = 7i32; println!("{}", plain as usize); }
