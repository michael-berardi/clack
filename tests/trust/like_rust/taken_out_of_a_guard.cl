use std::sync::Mutex;
fn a<'a>(got: Mutex<Vec<&'a i64>>) -> Option<&'a i64> { let mut g = got.lock().unwrap(); let x = g.pop(); x }
fn b<'a>(got: Mutex<Option<&'a i64>>) -> Option<&'a i64> { let mut g = got.lock().unwrap(); let x = g.take(); x }
fn c<'a>(got: Mutex<Option<&'a i64>>) -> Option<&'a i64> { let mut g = got.lock().unwrap(); let x = std::mem::replace(&mut *g, None); x }
fn d<'a>(got: Mutex<Option<&'a i64>>) -> Option<&'a i64> { let g = got.lock().unwrap(); let x = *g; x }
fn e<'a>(got: Mutex<Option<&'a i64>>) -> Option<&'a i64> { let mut g = got.lock().unwrap(); let x = g.replace(&7); x }
fn main() { 
println!("{:?} {:?} {:?} {:?} {:?}", a(Mutex::new(vec![&1])), b(Mutex::new(Some(&2))), c(Mutex::new(Some(&3))), d(Mutex::new(Some(&4))), e(Mutex::new(Some(&5)))); }
