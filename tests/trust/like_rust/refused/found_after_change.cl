// CL4004
fn main() { let mut v = vec![(1, 2)]; let mut f: Option<&(i32, i32)> = None; let mut g: Vec<&i32> = vec![]; for i in 0..3 { if let Some(w) = f { let (a, _) = w; g.push(a); } if i == 1 { f = v.first(); } } v.push((3, 4)); println!("{:?}", g); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
