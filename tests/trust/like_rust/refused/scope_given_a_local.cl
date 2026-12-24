// CL4005
fn go<'s>(s: &'s std::thread::Scope<'s, '_>, v: &'s [i32]) { s.spawn(move || println!("{}", v.len())); } fn main() { std::thread::scope(|s| { let w = vec![1, 2, 3]; go(s, &w); }); }
