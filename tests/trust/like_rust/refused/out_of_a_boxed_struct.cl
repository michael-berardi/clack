// CL4004
#[derive(Debug)] struct O { a: Vec<i64> }
struct N<'a> { o: &'a O, up: Option<Box<N<'a>>> }
fn main() { let r; let o = O { a: vec![1] }; { let n = N { o: &o, up: Some(Box::new(N { o: &o, up: None })) }; r = n.up.as_ref().unwrap().o; } drop(o); println!("{:?}", r); }
