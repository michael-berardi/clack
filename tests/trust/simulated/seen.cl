use std::fs; use std::io::{Read, Seek, SeekFrom, Write}; use std::sync::{Arc, Mutex, RwLock}; use std::thread;
fn main() {}
// Each fails in some interleaving, natively as well.
#[test(simulated)] fn held_for_a_moment() { let m = Arc::new(Mutex::new(0)); let n = Arc::clone(&m); let t = thread::spawn(move || { *n.lock().unwrap() += 1; }); let ok = m.try_lock().is_ok(); t.join().unwrap(); assert!(ok); }
#[test(simulated)] fn written_for_a_moment() { let m = Arc::new(RwLock::new(0)); let n = Arc::clone(&m); let t = thread::spawn(move || { *n.write().unwrap() += 1; }); let ok = m.try_read().is_ok(); t.join().unwrap(); assert!(ok); }
#[test(simulated)] fn read_twice() { let l = Arc::new(RwLock::new(1)); let k = Arc::clone(&l); let t = thread::spawn(move || { *k.write().unwrap() += 1; }); { let a = l.read().unwrap(); let b = l.read().unwrap(); assert_eq!(*a, *b); } t.join().unwrap(); }
// These are right.
#[test(simulated)] fn read_by_two() { let l = Arc::new(RwLock::new(1)); let k = Arc::clone(&l); let t = thread::spawn(move || { let a = k.read().unwrap(); assert!(*a > 0); }); { let b = l.read().unwrap(); assert!(*b > 0); } *l.write().unwrap() += 1; t.join().unwrap(); }
#[test(simulated, files)] fn files_as_they_are() {
    let mut f = fs::File::create("/tmp/a").unwrap(); let mut g = f.try_clone().unwrap();
    f.write_all(b"one").unwrap(); g.write_all(b"two").unwrap(); drop(f); g.write_all(b"three").unwrap(); drop(g);
    assert_eq!(fs::read_to_string("/tmp/a").unwrap(), "onetwothree");
    let mut f = fs::File::create("/tmp/b").unwrap(); assert!(f.set_len((1u64 << 63) - 1).is_err());
    f.seek(SeekFrom::Start(i64::MAX as u64)).unwrap(); assert!(f.write_all(b"end").is_err()); assert!(f.seek(SeekFrom::Current(1)).is_err());
    fs::create_dir("/tmp/d").unwrap(); assert!(fs::rename("/tmp/d/.", "/tmp/e").is_err()); assert!(fs::rename("/tmp/a", "/tmp/d/..").is_err()); fs::rename("/tmp/d/", "/tmp/e").unwrap();
    let mut s = String::new(); fs::File::open("/tmp/a").unwrap().read_to_string(&mut s).unwrap(); assert_eq!(s.len(), 11);
}
#[test(simulated)] fn one_number() { println!("{}", std::process::id()); }
#[test(simulated, files)] fn starts_a_program() { let _ = std::process::Command::new("true").output(); }
