// CL4005
fn main() { let mut kept: &str = "k"; { let s = "gone".to_string(); let mut a = [(s.as_str(), "X")]; for (p, q) in a.iter_mut() { *q = *p; } for (_p, q) in a { kept = q; } } println!("{}", kept); }
