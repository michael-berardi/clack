// CL4004
use std::collections::VecDeque; fn main() { let mut q: VecDeque<String> = VecDeque::new(); q.push_back("a long text on the heap, really".into()); let f = q.front().unwrap(); q.push_back("b".into()); println!("{}", f); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
