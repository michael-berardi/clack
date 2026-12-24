fn mk() -> String { " ab cd ".to_string() }
fn junk() -> usize { let v: Vec<String> = (0..9).map(|i| format!("junk{i}")).collect(); v.len() }
fn first(s: &str) -> &str { &s[..1] }
fn opt(s: &str) -> Option<&str> { s.get(1..3) }
struct W { s: String } impl W { fn t(&self) -> &str { self.s.trim() } }
fn w() -> W { W { s: mk() } }
fn list() -> Vec<String> { vec![mk(), mk()] }
fn pick(v: &[String]) -> &String { &v[1] }
fn main() {
    println!("{:?} {}", first(mk().trim()), junk());
    println!("{:?} {}", first(first(mk().trim())).len(), junk());
    let a = first(mk().trim()).to_string(); junk(); println!("{}", a);
    let b = opt(mk().trim()).map(|s| s.to_string()); junk(); println!("{:?}", b);
    println!("{:?} {}", w().t(), junk());
    println!("{:?} {}", first(w().t()), junk());
    println!("{:?} {}", pick(&list()).trim(), junk());
    println!("{:?} {}", first(pick(&list()[..]).trim()), junk());
    println!("{:?} {}", first(&mk()[1..]), junk());
    println!("{:?} {}", first(mk().trim().trim_start_matches("a")), junk());
    println!("{:?} {}", first(mk().split_once(' ').unwrap().1), junk());
    match first(mk().trim()) { "a" => println!("a {}", junk()), x => println!("other {}", x) }
    if let Some(p) = opt(mk().trim()) { println!("{} {}", junk(), p); }
    let n = first(mk().trim()).len() + first(mk().trim_start()).len(); println!("{}", n);
    for c in first(mk().trim()).chars() { println!("{} {}", junk(), c); }
}
