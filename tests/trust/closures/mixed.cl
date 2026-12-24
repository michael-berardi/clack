struct Item { id: i64, name: String, tags: Vec<String> }
struct Store { items: Vec<Item>, seen: Map<String, i64> }
#[derive(Clone, Copy, PartialEq, Debug)]
enum Kind { A, B }
impl Store {
    fn total(&self) -> i64 { self.items.iter().map(|i| i.id).sum() }
    fn names(&self, min: i64) -> Vec<String> { self.items.iter().filter(|i| i.id >= min).map(|i| i.name.clone()).collect() }
    fn find(&self, id: i64) -> Option<&Item> { self.items.iter().find(|i| i.id == id) }
    fn tag_count(&self) -> usize { self.items.iter().map(|i| i.tags.len()).sum::<usize>() }
    fn first_tag(&self) -> Option<String> { self.items.iter().flat_map(|i| i.tags.iter()).next().cloned() }
    fn bump(&mut self) { self.items.iter_mut().for_each(|i| i.id += 1); }
    fn drop_low(&mut self, min: i64) { self.items.retain(|i| i.id > min); }
    fn mark(&mut self, k: &str) -> i64 { let c = self.seen.entry(k.to_string()).or_insert(0); *c += 1; *c }
    fn all(self) -> Vec<String> { self.items.into_iter().map(|i| i.name).collect() }
}
fn check(v: &Vec<i64>) -> Result<i64, String> {
    let r: Result<Vec<i64>, String> = v.iter().map(|x| { if *x < 0 { return Err(format!("neg {}", x)); } Ok(x * 2) }).collect();
    let r = r?;
    let n = r.iter().copied().max().ok_or("empty".to_string())?;
    Ok(n)
}
fn len_of(s: Option<&String>) -> usize { s.map(|s| s.len()).unwrap_or(0) }
fn word(s: &str) -> Option<i64> { s.split(" ").next().and_then(|w| w.parse_i64()).filter(|n| *n > 1) }
fn main() {
    let mut s = Store { items: Vec::new(), seen: Map::new() };
    for i in 0..4 { s.items.push(Item { id: i, name: format!("n{}", i), tags: vec![format!("t{}", i)] }); }
    println!("{} {:?} {}", s.total(), s.names(2), s.tag_count());
    println!("{}", s.find(2).map(|i| i.name.clone()).unwrap_or_else(|| "none".to_string()));
    println!("{}", s.find(9).map_or("none".to_string(), |i| i.name.clone()));
    println!("{:?}", s.first_tag());
    s.bump(); println!("{}", s.total());
    s.drop_low(2); println!("{}", s.items.len());
    s.mark("a"); println!("{}", s.mark("a"));
    println!("{:?} {:?} {:?}", check(&vec![1, 5, 2]), check(&vec![1, -5]), check(&Vec::new()));
    println!("{:?} {:?}", word("12 x"), word("1 x"));
    let t = "four".to_string(); println!("{} {}", len_of(Some(&t)), len_of(None));
    let ks = vec![Kind::A, Kind::B, Kind::A];
    println!("{}", ks.iter().filter(|k| **k == Kind::A).count());
    println!("{:?}", ks.iter().map(|k| match k { Kind::A => 1, Kind::B => 2 }).collect::<Vec<_>>());
    let mut out = Vec::new();
    s.items.iter().enumerate().for_each(|(i, it)| out.push(format!("{}{}", i, it.name)));
    println!("{:?}", out);
    let w = "a,b;c".split(";").map(|p| p.split(",").map(|x| x.to_string()).collect::<Vec<String>>()).collect::<Vec<Vec<String>>>();
    println!("{:?}", w);
    println!("{}", (1..=3).map(|i| i.to_string()).collect::<Vec<_>>().join("+"));
    let big = (1..=10).filter(|n| n % 3 == 0).map(|n| n * n).fold(0, |a, b| a + b); println!("{}", big);
    let mut it = "  x y".lines().map(|l| l.trim()); 
    println!("{:?}", s.all());
    let e: Result<i64, i64> = Err(3); println!("{}", e.unwrap_or_else(|c| c * 2));
    let o: Option<i64> = None; println!("{:?} {:?}", o.or_else(|| Some(1)), o.ok_or_else(|| "no".to_string()));
    if (0..5).any(|i| i == 3) && !vec![1].iter().any(|x| *x == 2) { println!("yes"); }
    let last = vec![1, 2, 3].iter().rev().skip_while(|x| **x > 2).map(|x| *x).next(); println!("{:?}", last);
    println!("{:?}", vec![3, 1].iter().map(|x| (x, x * 2)).min_by(|a, b| a.1.cmp(&b.1)).map(|p| p.1));
    println!("{}", (3 > 2).then(|| "t".to_string()).unwrap_or_default());
}
