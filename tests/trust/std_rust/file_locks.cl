use std::fs::OpenOptions;
fn main() {
    let p = std::env::temp_dir().join(format!("clack-lock-{}", std::process::id()));
    let open = || OpenOptions::new().create(true).read(true).write(true).open(&p).unwrap();
    let a = open();
    let b = open();
    println!("{} {}", a.try_lock().is_ok(), b.try_lock().is_err());
    println!("{}", b.try_lock_shared().is_err());
    a.unlock().unwrap();
    println!("{} {}", b.try_lock_shared().is_ok(), a.try_lock_shared().is_ok());
    println!("{}", a.try_lock().is_err());
    std::fs::remove_file(&p).unwrap();
}
