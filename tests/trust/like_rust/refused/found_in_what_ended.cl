// CL4005
fn main() { let v = vec![(1, 2)]; let mut f: Option<&(i32, i32)> = None; let mut g: Vec<&i32> = vec![]; for i in 0..3 { if let Some(w) = f { let (a, _) = w; g.push(a); } if i == 1 { let t = vec![(5, 6)]; f = t.first(); } } println!("{:?} {}", g, v.len()); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
