// `>=` and `>>=` that end a type and begin a value: 0.7.1 took such a static for one without a value and made it anew at every use.
use std::sync::Mutex;
static A:Mutex<i64>=Mutex::new(1);
static B: Mutex<i64>=Mutex::new(1);
static D: Mutex<Vec<i64>>= Mutex::new(Vec::new());
const E:Option<Option<i64>>=Some(Some(1));
static F:Mutex<Option<i64>>=Mutex::new(None);
fn main() { *A.lock().unwrap()=3; *B.lock().unwrap()=3; D.lock().unwrap().push(1); *F.lock().unwrap()=Some(7); let v:Vec<Vec<i64>>=vec![vec![1]]; let w:Vec<i64>=vec![2]; println!("{:?} {:?} {:?} {:?} {:?} {:?} {:?}", *A.lock().unwrap(), *B.lock().unwrap(), *D.lock().unwrap(), v, w, E, *F.lock().unwrap()); }
