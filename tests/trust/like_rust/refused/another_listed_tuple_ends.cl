// CL4005
fn main() { let mut kept: &str = "k"; { let s = "gone".to_string(); for (_p, q) in [("Y", "X"), ("Q", s.as_str())] { kept = q; } } println!("{}", kept); }
