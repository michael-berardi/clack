fn b(o: &Vec<i64>) -> &i64 { std::thread::scope(|s| { let h = s.spawn(|| &o[1]); h.join().unwrap() }) }
fn c(o: &Vec<i64>) -> &i64 { std::thread::scope(|s| s.spawn(move || o.last().unwrap()).join().unwrap()) }
fn main() { let v = vec![1, 2]; let r = std::thread::scope(|s| s.spawn(|| &v[0]).join().unwrap()); println!("{} {} {}", b(&v), c(&v), r); }
