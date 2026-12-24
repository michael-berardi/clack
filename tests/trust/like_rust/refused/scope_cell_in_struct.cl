// CL3003
struct A { c: std::cell::Cell<i32> } fn main() { let a = A { c: std::cell::Cell::new(1) }; let r = &a; std::thread::scope(|s| { s.spawn(move || r.c.set(2)); }); println!("{}", a.c.get()); }
