use std::cell::RefCell;
thread_local! { static NAME: RefCell<Option<String>> = const { RefCell::new(None) }; }
fn main() { let a = (NAME.with(|n| 5), NAME.with(|n| n.replace(Some("x".to_string()))).into_iter().map(|s| s.len()).collect::<Vec<_>>()); println!("{:?}", a); }
