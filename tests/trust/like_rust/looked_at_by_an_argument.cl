use std::collections::HashMap;
struct C { n: i64, o: Option<i64> }
impl C { fn set(&mut self, n: i64) { self.n = n; } fn get(&self) -> i64 { self.n } fn add(&mut self, n: i64) -> &mut Self { self.n += n; self } }
fn main() {
    let mut c = C { n: 3, o: Some(4) };
    c.set(c.get() + 1); c.add(c.get()).add(1); println!("{}", c.get());
    let mut v = vec![1usize, 2]; v.push(v.len()); v.insert(v.len() - 1, v[0] + 7); println!("{:?}", v);
    let mut m: HashMap<String, usize> = HashMap::new(); m.insert("a".to_string(), m.len()); m.insert("b".to_string(), m.len()); println!("{} {}", m["a"], m["b"]);
    let r = c.o.replace(c.o.unwrap() + c.n); println!("{:?} {:?}", r, c.o);
    two();
}
struct Q { b: Box<C> }
trait Sh { fn s(&self) -> String; }
struct A1; impl Sh for A1 { fn s(&self) -> String { "a1".to_string() } }
fn more(o: &mut Option<String>) { let n = o.as_ref().map_or(0, |s| s.len()); o.insert(format!("{}{}", n, "x")).push('!'); o.replace(o.clone().unwrap() + "z"); }
fn sm() -> Option<String> { let mut o = None; o.insert(String::from("k")); more(&mut o); o }
fn two() {
    let mut l = vec![Some(1u8), None]; let i = 1; let r = l[i].replace(i as u8 + 4); println!("{:?} {:?}", r, l);
    let mut q = Q { b: Box::new(C { n: 1, o: None }) }; q.b.o.insert(q.b.n + 1); *q.b.o.get_or_insert(5) += 1; println!("{:?}", q.b.o);
    let mut d: Option<Box<dyn Sh>> = None; d.replace(Box::new(A1)); println!("{}", d.unwrap().s());
    let s = "abc".to_string(); let mut t: Option<&str> = None; t.replace(&s); t.insert(&s[1..]); println!("{:?} {:?}", t, sm());
    println!("{:?}", Some(3).replace(4));
}
#[test] fn t() { two(); }
