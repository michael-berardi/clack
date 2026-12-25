use std::sync::Mutex;
const F: &str = "none";
struct Loud(&'static str, Vec<String>);
impl Drop for Loud { fn drop(&mut self) { println!("drop {}", self.0); } }
fn make(n: usize) -> Loud { Loud("made", (0..n).map(|i| format!("text number {} that is long enough", i)).collect()) }
fn say(s: &str) -> usize { println!("say {}", s); s.len() }
fn a(n: usize) -> Result<usize, String> { Ok(say(make(n).1.first().ok_or(F)?)) }
fn b(n: usize) -> Result<String, String> { let s = make(n).1.last().ok_or(F)?.clone(); println!("after"); Ok(s) }
fn c(m: &Mutex<Vec<String>>) -> Result<String, String> { let r = m.lock().map_err(|_| F)?.first().ok_or(F)?.to_uppercase(); println!("free {}", m.try_lock().is_ok()); Ok(r) }
fn d(m: &Mutex<Vec<String>>) -> usize { let extra = 3; let n = m.lock().unwrap().first().map(move |s| s.len() + extra).unwrap_or(0); println!("free {}", m.try_lock().is_ok()); n }
fn e(m: &Mutex<Vec<String>>, w: usize) -> usize { let n = m.lock().unwrap().first().map_or(w * 2, |s| s.len()); println!("free {}", m.try_lock().is_ok()); n }
fn main() {
    println!("{:?} {:?}", a(2), a(0)); println!("{:?} {:?}", b(2), b(0));
    let m = Mutex::new(vec!["abc".to_string()]); println!("{:?} {} {}", c(&m), d(&m), e(&m, 4)); m.lock().unwrap().clear(); println!("{:?} {} {}", c(&m), d(&m), e(&m, 4));
}
