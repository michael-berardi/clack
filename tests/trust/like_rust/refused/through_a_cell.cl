// CL4004
#[derive(Debug)]
struct O { a: Vec<i64> }
fn main() { let o = O { a: vec![5, 6] }; let c = std::cell::RefCell::new(None); let r: Option<&O> = c.replace(Some(&o)); let s = c.replace(None); drop(o); println!("{:?} {:?}", r, s); }
