use std::panic::{catch_unwind, AssertUnwindSafe};
fn run(a: &[String], n: i32) -> i32 { if n > 1 { panic!("n {}", n) } a.len() as i32 + n }
fn key(l: &str, f: &dyn Fn(&str) -> Result<Option<String>, String>) -> Result<usize, String> { Ok(f(l)?.map_or(0, |k| k.len())) }
fn main() { let args = vec!["a".to_string()]; let mut seen = 0;
  let r = catch_unwind(|| run(&args, 1)); println!("{:?}", r.is_ok()); let r = catch_unwind(AssertUnwindSafe(|| { seen += 1; run(&args, 2) })); println!("{} {}", r.is_err(), seen);
  let launch = String::from("k"); let r = std::panic::catch_unwind(|| key(&launch, &|_| Ok(None))); println!("{:?}", r.unwrap()); println!("{:?} {}", args, launch);
  let state = std::sync::Mutex::new(3); let u = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| { let mut g = state.lock().unwrap(); *g += 1; if *g == 4 { panic!("x"); } })); println!("{} {}", u.is_err(), state.is_poisoned()); }
