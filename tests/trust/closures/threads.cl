use std::thread;
use std::thread::JoinHandle;
#[derive(Debug, Clone)]
struct Work { id: i64, words: Vec<String> }
struct Pool { all: Vec<thread::JoinHandle<i64>>, one: Option<JoinHandle<()>> }
fn count(w: &Work) -> usize { w.words.iter().map(|s| s.len()).sum() }
fn start<F: FnOnce() -> i64 + Send + 'static>(p: &mut Pool, f: F) { p.all.push(thread::spawn(f)); }
fn plain() -> i64 { 41 }
fn main() {
    let w = Work { id: 1, words: vec!["ab".to_string(), "cde".to_string()] };
    let other = w.clone();
    let h = thread::spawn(move || { let n = count(&other); (other, n) });
    let (back, n) = h.join().unwrap(); println!("{:?} {} {}", back, n, w.id);
    let mut p = Pool { all: Vec::new(), one: None };
    for i in 0..4 { let name = format!("t{}", i); start(&mut p, move || { let mut t = 0; for k in 0..1000 { t += k % (i + 1); } t + name.len() as i64 }); }
    p.all.push(thread::spawn(plain));
    let mut sum = 0; for h in p.all { sum += h.join().unwrap(); } println!("{}", sum);
    let label = "lit"; let r: Result<String, String> = thread::spawn(move || if label.len() > 2 { Ok(label.to_uppercase()) } else { Err("short".to_string()) }).join().unwrap(); println!("{:?}", r);
    let job: Box<dyn FnOnce() -> i64 + Send> = Box::new(|| 5); println!("{}", thread::spawn(job).join().unwrap());
    for i in 0..50 { let s = vec![i; 100]; thread::spawn(move || { let _n = s.len(); }); }
    let hs: Vec<JoinHandle<Vec<i64>>> = (0..3).map(|i| thread::spawn(move || vec![i, i * i])).collect();
    for h in hs { println!("{:?}", h.join().unwrap()); }
    p.one = Some(thread::spawn(|| println!("in a thread"))); if let Some(h) = p.one { h.join().unwrap(); }
    std::time::sleep_ms(50);
}
