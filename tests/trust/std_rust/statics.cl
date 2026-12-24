use std::sync::{Mutex, OnceLock};
use std::sync::atomic::{AtomicU64, Ordering};
static COUNT: AtomicU64 = AtomicU64::new(3);
static LIST: Mutex<Vec<String>> = Mutex::new(Vec::new());
static ONCE: OnceLock<String> = OnceLock::new();
fn first() -> String { println!("made"); "first".to_string() }
fn add(s: &str) { LIST.lock().unwrap().push(s.to_string()); COUNT.fetch_add(1, Ordering::SeqCst); }
fn main() {
    static INNER: AtomicU64 = AtomicU64::new(9);
    add("a"); add("b");
    println!("{:?} {}", LIST.lock().unwrap(), COUNT.load(Ordering::SeqCst));
    println!("{} {}", ONCE.get_or_init(first), ONCE.get_or_init(first));
    INNER.store(4, Ordering::Relaxed); println!("{}", INNER.load(Ordering::Relaxed));
}
