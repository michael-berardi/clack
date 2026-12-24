// CL4005
#[derive(Debug)] struct S { t: String }
fn made() -> Vec<S> { vec![S { t: "p".to_string() }] }
fn main() { let mut l = None; { let mut c = made(); for p in c.chunks_mut(1) { for q in p.iter() { l = Some(q); } } } println!("{:?}", l); }
