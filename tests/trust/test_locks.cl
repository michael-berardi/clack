use std::sync::{Mutex, OnceLock, RwLock, LazyLock};
use std::fs;
static LOCK: Mutex<()> = Mutex::new(());
static LAZY: OnceLock<Mutex<()>> = OnceLock::new();
static LATE: LazyLock<Mutex<()>> = LazyLock::new(|| Mutex::new(()));
static RW: RwLock<()> = RwLock::new(());
static GATE: tokio::sync::Mutex<()> = tokio::sync::Mutex::const_new(());
fn alone(name: &str) {
    let p = std::env::temp_dir().join(format!("clack-turns-{}-{}", std::os::unix::process::parent_id(), name));
    let f = fs::OpenOptions::new().write(true).create_new(true).open(&p);
    assert!(f.is_ok(), "{} is not alone", name);
    std::thread::sleep(std::time::Duration::from_millis(30));
    fs::remove_file(&p).unwrap();
}
fn lazy() -> &'static Mutex<()> { LAZY.get_or_init(|| Mutex::new(())) }
#[test] fn a1() { let _g = LOCK.lock().unwrap(); alone("a"); }
#[test] fn a2() { let _g = LOCK.lock().unwrap(); alone("a"); }
#[test] fn a3() { loop { if let Ok(_g) = LOCK.try_lock() { alone("a"); break; } std::thread::sleep(std::time::Duration::from_millis(1)); } }
#[test] fn b1() { let _g = lazy().lock().unwrap(); alone("b"); }
#[test] fn b2() { let _g = lazy().lock().unwrap(); alone("b"); }
#[test] fn c1() { let _g = LATE.lock().unwrap(); alone("c"); }
#[test] fn c2() { let _g = LATE.lock().unwrap(); alone("c"); }
#[test] fn d1() { let _g = RW.write().unwrap(); alone("d"); }
#[test] fn d2() { let _g = RW.write().unwrap(); alone("d"); }
#[test] fn d3() { let a = RW.read().unwrap(); let b = RW.read().unwrap(); drop(a); assert!(!std::env::temp_dir().join(format!("clack-turns-{}-d", std::os::unix::process::parent_id())).exists()); drop(b); }
#[tokio::test] async fn e1() { let _g = GATE.lock().await; alone("e"); }
#[tokio::test] async fn e2() { let _g = GATE.lock().await; alone("e"); }
#[test] fn f1(x: u8) { let _g = LOCK.lock().unwrap(); alone("a"); assert!(x as i32 >= 0); }
