// CL4005
struct R<'a> { p: Vec<&'a str> } fn main() { let r; { let s = String::from("a b"); r = R { p: s.lines().collect() }; } println!("{:?}", r.p); }
