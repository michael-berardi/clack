// What a section of C's start-up names runs before `main`, and finds the arguments there.
use std::sync::atomic::{AtomicI64, Ordering};
static COUNT: AtomicI64 = AtomicI64::new(0);
extern "C" fn initialize() { COUNT.fetch_add(41, Ordering::SeqCst); println!("before main {}", std::env::args().count()); }
#[used]
#[link_section = ".CRT$XCU"]
static INITIALIZER: extern "C" fn() = initialize;
fn main() { COUNT.fetch_add(1, Ordering::SeqCst); println!("{} {}", COUNT.load(Ordering::SeqCst), std::env::args().count()); }
