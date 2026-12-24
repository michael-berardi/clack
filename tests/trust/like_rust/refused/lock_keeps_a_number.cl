// CL4005
use std::sync::Mutex;
struct Q { v: Vec<[i32; 2]> }
fn put<'a>(m: &Mutex<Vec<&'a i32>>, q: &'a Q) { m.lock().unwrap().push(&q.v[0][1]); }
fn main() {
    let kept: Mutex<Vec<&i32>> = Mutex::new(Vec::new());
    { let q = Q { v: vec![[1, 2]] }; put(&kept, &q); }
    println!("{}", kept.lock().unwrap()[0]);
}
