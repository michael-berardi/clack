// CL4005
fn main() { let v = vec![format!("a{}", 1), format!("b{}", 2)]; let mut l: Vec<&&String> = vec![]; if let Some(n) = v.get(0) { l.push(&n); } println!("{} {}", l[0], l.len()); }
