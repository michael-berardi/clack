// CL3008
fn main() { let x; loop { x = 1; if std::env::args().len() > 5 { break; } } println!("{}", x); }
