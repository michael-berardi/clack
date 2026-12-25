// CL4005
// A list that is said to hold only `&'static` gets one to something that ends, and a thread has the list
#[derive(Debug)] struct N(Vec<i64>); struct H { l: Vec<&'static N>, o: Option<&'static N> } fn wait() { std::thread::sleep(std::time::Duration::from_millis(30)); } fn main() { let h; { let t = N(vec![1, 2]); let mut v = H { l: vec![], o: None }; v.l.push(&t); h = std::thread::spawn(move || { wait(); format!("{:?}", v.l) }); } println!("{}", h.join().unwrap()); }
