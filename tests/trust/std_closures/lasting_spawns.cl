use std::sync::{Arc, Mutex, mpsc, LazyLock, OnceLock}; use std::collections::HashMap; use std::thread;
static NAMES: &[&str] = &["a", "b"]; static MAP: LazyLock<Mutex<HashMap<String, i32>>> = LazyLock::new(|| Mutex::new(HashMap::new())); static CELL: OnceLock<String> = OnceLock::new();
#[derive(Clone, Copy)] struct Kind { name: &'static str, all: &'static [&'static str] }
const KINDS: [Kind; 2] = [Kind { name: "x", all: &["1", "2"] }, Kind { name: "y", all: NAMES }];
impl Kind { fn label(&self) -> &'static str { self.name } fn first(&self) -> Option<&'static str> { self.all.first().copied() } }
struct Pool { jobs: Vec<Box<dyn FnOnce() -> String + Send>> }
impl Pool { fn add(&mut self, f: impl FnOnce() -> String + Send + 'static) { self.jobs.push(Box::new(f)); } fn run(self) -> Vec<String> { self.jobs.into_iter().map(|j| thread::spawn(j).join().unwrap()).collect() } }
fn by<T: Send + 'static, F>(f: F) -> T where F: FnOnce() -> T + Send + 'static { thread::spawn(f).join().unwrap() }
fn kinds(want: &str) -> Option<&'static Kind> { KINDS.iter().find(|k| k.name == want).map(|_| &KINDS[1]) }
fn main() {
  for k in KINDS.iter() { let k = *k; println!("{}", by(move || format!("{} {:?} {:?}", k.name, k.all, k.first()))); }
  for n in NAMES { println!("{}", by(move || n.len() + n.to_string().len())); }
  for n in NAMES.iter() { let l = KINDS[0].label(); println!("{}", by(move || format!("{}{}", n, l))); }
  let mut p = Pool { jobs: Vec::new() }; let own = String::from("own"); let c = own.clone(); p.add(move || c + "!"); p.add(|| "lit".to_string()); let l = KINDS[1].label(); p.add(move || l.to_uppercase()); println!("{:?} {}", p.run(), own);
  let m: &'static Mutex<HashMap<String, i32>> = &MAP; by(move || { m.lock().unwrap().insert("k".into(), 4); }); println!("{:?}", MAP.lock().unwrap().get("k"));
  let s = CELL.get_or_init(|| "cell".to_string()); println!("{}", by(move || s.len()));
  let (tx, rx) = mpsc::channel(); let shared = Arc::new(Mutex::new(vec![1, 2])); for i in 0..2 { let tx = tx.clone(); let shared = Arc::clone(&shared); thread::spawn(move || { shared.lock().unwrap().push(i); tx.send(i).unwrap(); }); } drop(tx); println!("{}", rx.iter().sum::<i32>());
  //
  let words: Vec<&'static str> = vec!["p", "q"]; println!("{:?}", by(move || words.join("-")));
  let pick = if own.len() > 2 { "long" } else { "short" }; println!("{}", by(move || pick.len()));
  let t = match own.as_str() { "own" => NAMES[0], _ => "none" }; println!("{}", by(move || t.to_string()));
}
