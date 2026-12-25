use std::sync::{Once, Arc}; use std::sync::atomic::{AtomicUsize, Ordering};
static A: Once = Once::new(); static N: AtomicUsize = AtomicUsize::new(0);
fn note(e: &str) { static NOTED: std::sync::Once = std::sync::Once::new(); NOTED.call_once(|| println!("once {e}")); }
fn main() { println!("{}", A.is_completed()); let hs: Vec<_> = (0..8).map(|_| std::thread::spawn(|| A.call_once(|| { std::thread::sleep(std::time::Duration::from_millis(20)); N.fetch_add(1, Ordering::SeqCst); }))).collect(); for h in hs { h.join().unwrap(); } println!("{} {}", N.load(Ordering::SeqCst), A.is_completed()); note("a"); note("b");
let o = Arc::new(Once::new()); let s = String::from("moved"); o.call_once(move || println!("{}", s)); o.call_once(|| println!("no")); let mut k = 0; Once::new().call_once(|| k += 1); println!("{}", k); }
