// CL4005
fn mk() -> String { " ab cd ".to_string() }
fn f() -> Option<&'static str> { mk().trim().split_whitespace().next() }
fn main() { println!("{:?}", f()); }
