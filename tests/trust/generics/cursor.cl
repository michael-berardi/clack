struct It { id: i64, s: String }
struct L { items: Vec<It>, cur: Option<It> }
impl L {
  fn find(&self, id: i64) -> Option<&It> { for x in &self.items { if x.id == id { return Some(x); } } None }
  fn named(&self) -> &str { if let Some(c) = &self.cur { return &c.s; } "none" }
  fn big(&self) -> Vec<&It> { let mut out = Vec::new(); for x in self.items.iter() { if x.id > 1 { out.push(x); } } out }
}
fn main() { let l = L { items: vec![It { id: 1, s: "a".to_string() }, It { id: 2, s: "b".to_string() }], cur: Some(It { id: 9, s: "c".to_string() }) };
  if let Some(i) = l.find(2) { println!("{}", i.s); } println!("{} {}", l.named(), l.big().len()); println!("{}", l.big()[0].s); }
trait Zz {}
