// CL4005
fn a() -> &'static str { let o = Some(format!("x{}", 1)); let p = &o; match &p { Some(s) => s, None => "z" } }
fn main() { println!("{}", a()); }
