use std::sync::atomic::{AtomicI32, Ordering};
static N: AtomicI32 = AtomicI32::new(0);
extern "C" fn on(_: i32) { N.fetch_add(1, Ordering::Relaxed); }
fn main() { type H = usize; #[axiom] extern "C" { #[link_name("signal")] fn signal(n: i32, h: fn(i32)) -> usize; fn raise(n: i32) -> i32; } unsafe { signal(30, on as *const () as H); raise(30); signal(30, on); raise(30); } println!("{}", N.load(Ordering::Relaxed)); }
