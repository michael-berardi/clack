// CL4005
fn f() -> Vec<&'static str> { let s = String::from("a b"); s.lines().collect() } fn main() { println!("{:?}", f()); }
