use std::sync::{Arc, Mutex}; use std::time::Duration;
struct Slot { state: Mutex<u32> } impl Slot { fn lock(&self) -> std::sync::MutexGuard<'_, u32> { self.state.lock().unwrap() } }
fn leaked(n: u32) -> &'static Slot { Box::leak(Box::new(Slot { state: Mutex::new(n) })) }
fn token_scan(slot: &'static Slot, m: Arc<Mutex<u32>>, home: Option<String>) -> impl FnOnce() -> u32 + Send + 'static { move || { *slot.lock() += 1; *m.lock().unwrap() + home.as_deref().unwrap_or("").len() as u32 } }
fn run(slot: &'static Slot, scan: impl FnOnce() -> u32 + Send + 'static) -> u32 { let r = std::thread::spawn(move || scan() + *slot.lock()).join().unwrap(); r }
fn repeat(slot: &'static Slot, n: u32, wait: Duration, mut scan: impl FnMut() -> Box<dyn FnOnce() -> u32 + Send + 'static>) -> Vec<u32> { let mut all = vec![]; for _ in 0..n { let scan = scan(); all.push(run(slot, scan)); std::thread::sleep(wait); } all }
fn main() { let slot = leaked(60); let m = Arc::new(Mutex::new(5)); let a = repeat(slot, 2, Duration::from_millis(1), || { Box::new(token_scan(slot, Arc::clone(&m), None)) }); println!("{:?}", a); }
