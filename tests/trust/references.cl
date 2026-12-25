struct P { name: String, n: i64 }
struct R { items: Vec<P>, tag: Option<String>, first: Option<(i64, i64)> }
fn first(o: &Option<String>) -> &String { match o { Some(s) => s, None => panic!("x") } }
fn find(v: &Vec<P>, n: i64) -> &String { for p in v { if p.n == n { return &p.name; } } panic!("none") }
fn find2(v: &Vec<P>) -> &P { for p in v.iter() { if p.n == 2 { return p; } } &v[0] }
impl R {
    fn tag(&self) -> &String { match &self.tag { Some(t) => t, None => &self.items[0].name } }
    fn tag2(&self) -> &String { if let Some(t) = &self.tag { return t; } &self.items[0].name }
    fn pick(&self) -> &i64 { match &self.first { Some((a, _)) => a, None => panic!() } }
    fn names(&self) -> Vec<&String> { let mut out: Vec<&String> = Vec::new(); for p in &self.items { out.push(&p.name); } out }
    fn name_of(&self, n: i64) -> Option<&String> { for p in &self.items { let P { name, n: k } = p; if *k == n { return Some(name); } } None }
    fn best(&self) -> &P { let mut b = &self.items[0]; for p in &self.items { if p.n > b.n { b = p; } } b }
}
fn main() {
    let o = Some(String::from("q"));
    println!("{}", first(&o));
    let v = vec![P { name: String::from("a"), n: 1 }, P { name: String::from("b"), n: 2 }];
    println!("{} {}", find(&v, 2), find2(&v).name);
    let r = R { items: v, tag: Some(String::from("t")), first: Some((5, 6)) };
    println!("{} {} {} {:?} {:?} {}", r.tag(), r.tag2(), r.pick(), r.names(), r.name_of(1), r.best().name);
    let mut keep: Vec<&String> = Vec::new();
    for s in &r.items { keep.push(&s.name); }
    let mut held: Vec<&String> = Vec::new();
    match &r.tag { Some(t) => { held.push(t); let c = t.clone(); let d: String = c + "!"; println!("{} {}", d, t); } None => {} }
    println!("{:?} {:?} {}", keep, held, r.items.len());
    let mut owned: Vec<String> = Vec::new();
    match &o { Some(s) => { let t = s; owned.push(t.clone()); owned.push(s.clone()); } None => {} }
    let mut o2 = o.clone();
    match &o2 { Some(s) => { let t = s.clone(); println!("{} {}", t, s); } None => {} }
    o2 = None;
    println!("{:?} {:?} {:?}", owned, o, o2);
}
