// CL4005
fn keep<'a>(l: &mut Vec<&'a &'a String>, x: &'a &'a String) { l.push(x); }
fn main() { let v = vec![format!("a{}", 1), format!("b{}", 2)]; let mut l: Vec<&&String> = vec![]; let mut i = 0; while i < 2 { let n = &v[i]; keep(&mut l, &n); i += 1; } println!("{} {}", l[0], l.len()); }
