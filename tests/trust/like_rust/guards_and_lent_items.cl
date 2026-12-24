use std::sync::{Arc, Mutex, OnceLock, MutexGuard};
#[derive(Debug, Clone, PartialEq)] struct Fp { a: i32 } impl Fp { fn difference(&self, o: &Fp) -> Option<String> { if self == o { None } else { Some(format!("{} {}", self.a, o.a)) } } }
fn cmp(f: &Fp, e: Result<&Fp, String>) -> String { let expected = match e { Ok(e) => e, Err(e) => return e }; if let Some(d) = f.difference(expected) { return d; } "same".into() }
static OWNED: OnceLock<Mutex<Option<String>>> = OnceLock::new();
fn own(p: &str) { *OWNED.get_or_init(|| Mutex::new(None)).lock().unwrap_or_else(|e| e.into_inner()) = Some(p.to_string()); }
#[derive(Debug, Clone)] struct Entry { id: i32, closed: Option<String>, text: Option<String> }
fn reopen(es: &mut [Entry], text: &str) -> bool { let id = "d".to_string(); let dup = |e: &Entry| { e.closed.as_ref().is_some_and(|c| c == &id) }; let Some(newest) = es.iter().rposition(dup) else { return false }; let r = es[newest].id; for e in es.iter_mut().filter(|e| dup(e)) { if e.id == r { e.text = Some(text.to_string()); e.closed = None; } else { e.closed = Some("x".into()); } } true }
fn guard() -> std::sync::MutexGuard<'static, ()> { static H: std::sync::Mutex<()> = std::sync::Mutex::new(()); H.lock().unwrap_or_else(|p| p.into_inner()) }
extern "C" fn on_term(_: i32) {}
fn find<'a>(c: Vec<Option<&'a Fp>>, not: i32) -> Option<&'a Fp> { c.into_iter().flatten().find(|c| Some(c.a).is_some_and(|id| id != not)) }
fn newest(b: &Fp, all: &[Fp]) -> Fp { let id = Some(b.a); all.iter().rev().filter(|c| id.is_some() && Some(c.a) == id).max_by_key(|c| c.a).unwrap_or(b).clone() }
fn main() { println!("{} {} {}", cmp(&Fp { a: 1 }, Ok(&Fp { a: 1 })), cmp(&Fp { a: 1 }, Ok(&Fp { a: 2 })), cmp(&Fp { a: 1 }, Err("e".into()))); own("x"); own("y"); println!("{:?}", OWNED.get().unwrap().lock().unwrap());
 let mut es = vec![Entry { id: 1, closed: Some("d".into()), text: None }, Entry { id: 2, closed: Some("d".into()), text: None }, Entry { id: 3, closed: None, text: None }]; println!("{} {:?}", reopen(&mut es, "t"), es);
 let _g = guard(); let at = on_term as *const () as usize; println!("{}", at != 0); println!("{:?} {:?}", find(vec![None, Some(&Fp { a: 1 }), Some(&Fp { a: 2 })], 1), newest(&Fp { a: 1 }, &[Fp { a: 2 }])); let a = Arc::new(Mutex::new(1)); let g: MutexGuard<i32> = a.lock().unwrap(); println!("{}", *g); }
