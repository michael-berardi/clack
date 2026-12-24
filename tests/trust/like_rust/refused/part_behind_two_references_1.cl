// CL4005
fn a() -> &'static str { let own = String::from(" xy "); let v = own.trim(); let s = &v; &s[0..1] }
fn main() { println!("{}", a()); }
