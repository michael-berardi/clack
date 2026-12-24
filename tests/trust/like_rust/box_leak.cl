use std::sync::Mutex;
struct Slot { n: Mutex<i32>, name: String }
impl Slot { fn new(n: i32) -> Slot { Slot { n: Mutex::new(n), name: format!("slot {}", n) } } fn add(&self) -> i32 { let mut g = self.n.lock().unwrap(); *g += 1; *g } }
fn leaked(n: i32) -> &'static Slot { Box::leak(Box::new(Slot::new(n))) }
fn main() {
    let s = leaked(3); let all: Vec<_> = (0..3).map(|_| std::thread::spawn(move || s.add())).collect(); for t in all { t.join().unwrap(); } println!("{} {}", s.add(), s.name);
    let t: &'static str = Box::leak("abc".to_string().into_boxed_str()); println!("{}", t);
    let v: &'static mut Vec<i32> = Box::leak(Box::new(vec![1])); v.push(2); println!("{:?}", v);
    let o: &'static Slot = Box::leak(Box::new(Slot { name: "own".to_string(), ..Slot::new(5) })); println!("{} {}", o.name, o.add());
    let n: &'static str = "ab".to_string().leak(); println!("{}", n);
}
