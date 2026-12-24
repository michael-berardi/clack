use std::path::PathBuf; use std::sync::{LazyLock, Mutex, atomic::{AtomicBool, Ordering}};
static ID: Mutex<Option<String>> = Mutex::new(None); static ON: AtomicBool = AtomicBool::new(false);
fn id() -> &'static Mutex<Option<String>> { &ID }
fn dir() -> &'static PathBuf { static T: LazyLock<PathBuf> = LazyLock::new(|| { if ON.load(Ordering::SeqCst) { return PathBuf::from("/on"); } PathBuf::from("/off") }); &T }
fn main() { *id().lock().unwrap() = Some("x".into()); println!("{:?} {}", id().lock().unwrap(), dir().display()); }
