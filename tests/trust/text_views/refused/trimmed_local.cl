// CL4005
fn f() -> &'static str { let s = String::from("abc"); s.trim() }
fn main() { println!("{}", f()); }
