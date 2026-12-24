// CL4005
struct S<'a> { a: &'a &'a String }
fn main() { let v = vec![format!("a{}", 1), format!("b{}", 2)]; let mut l: Vec<S> = vec![]; for n in v.iter() { l.push(S { a: &n }); } println!("{} {}", l[0].a, l.len()); }
