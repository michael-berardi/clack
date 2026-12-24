// CL4005
use std::cell::RefCell; use std::collections::HashMap;
struct P { n: i32 } struct Q { p: P, v: Vec<P> }
fn main() {
    let kept: RefCell<HashMap<i32, &P>> = RefCell::new(HashMap::new());
    { let q = Q { p: P { n: 1 }, v: vec![] }; kept.borrow_mut().entry(1).or_insert(&q.p); println!("{}", q.v.len()); }
    println!("{}", kept.borrow()[&1].n);
}
