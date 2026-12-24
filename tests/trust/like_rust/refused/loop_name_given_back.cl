// CL4005
fn id<'a>(x: &'a &'a String) -> &'a &'a String { x }
fn main() { let v = vec![format!("a{}", 1), format!("b{}", 2)]; let mut l: Vec<&&String> = vec![]; for n in &v { l.push(id(&n)); } println!("{} {}", l[0], l.len()); }
