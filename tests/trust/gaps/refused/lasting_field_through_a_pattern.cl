// CL4005
// The same through a pattern and with `replace`
#[derive(Debug)] struct N(Vec<i64>); struct H { l: Vec<&'static N>, o: Option<&'static N> } fn wait() { std::thread::sleep(std::time::Duration::from_millis(30)); } fn main() { let h; { let t = N(vec![1, 2]); let mut v = H { l: vec![], o: None }; if let Some(x) = &mut v.o { *x = &t; } v.o.replace(&t); h = std::thread::spawn(move || { wait(); format!("{:?}", v.o) }); } println!("{}", h.join().unwrap()); }
