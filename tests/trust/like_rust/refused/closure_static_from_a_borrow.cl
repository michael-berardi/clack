// CL4005
use std::sync::atomic::{AtomicU32, Ordering};
fn plain(r: &'static AtomicU32) { std::thread::spawn(move || { r.fetch_add(1, Ordering::SeqCst); }); }
fn run(f: Box<dyn Fn() + '_>) { f(); }
fn main() { let n = AtomicU32::new(0); let r = &n; run(Box::new(move || plain(r))); println!("{}", n.load(Ordering::SeqCst)); }
