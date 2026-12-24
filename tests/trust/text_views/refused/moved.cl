// CL4004
fn main() { let s = String::from("a b"); let t = std::thread::spawn(move || 1); let k = s.trim(); let m = s; println!("{}{}", k, m); t.join().unwrap(); }
