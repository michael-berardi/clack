// CL4005
#[derive(Debug)] struct S { t: String }
fn made() -> Vec<S> { vec![S { t: "p".to_string() }] }
fn main() { let mut l = None; { let c = made(); let it = c.iter(); for q in it { l = Some(q); } } println!("{:?}", l); }
