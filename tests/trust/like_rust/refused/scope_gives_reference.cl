// CL4004
#[derive(Debug)] struct O { a: Vec<i64> }
fn main() { let o = O { a: vec![1] }; let r = std::thread::scope(|s| s.spawn(|| &o).join().unwrap()); drop(o); println!("{:?}", r); }
