mod note { pub fn wait(ms: u64, status: impl Fn() -> i32, cancelled: impl Fn() -> bool) -> Result<i32, String> { for _ in 0..ms { if cancelled() { return Err("cancelled".into()); } } Ok(status()) } }
fn pane(ms: u64, cancelled: impl Fn() -> bool) -> Result<i32, String> { if ms > 9 { return Err("ms".into()); } if cancelled() { return Err("gone".into()); } Ok(1) }
fn go(ms: u64, k: i32, p: bool) -> Result<i32, String> { let id = 4; let r = (|| -> Result<i32, String> { let cancelled = || { use std::os::fd::AsRawFd; let f = std::io::stdin().as_raw_fd(); f == 0 && k > 3 }; if p { return pane(ms, cancelled); } note::wait(ms, || id + k, cancelled) })(); r }
fn main() { println!("{:?} {:?} {:?} {:?} {:?}", go(1, 1, true), go(1, 4, true), go(1, 1, false), go(1, 4, false), go(10, 1, true)); }
