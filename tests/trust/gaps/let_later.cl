fn pick(c: bool) -> String { let y: String; if c { y = "a".to_string(); } else { y = "b".to_string(); } y }
fn part(s: &str, c: bool) -> usize { let t: &str; if c { t = s; } else { t = "none"; } t.len() }
struct P { a: i64, n: String }
fn main() {
    let c = std::env::args().len() > 0;
    let x; if c { x = 1; } else { x = 2; }
    let v; { let mut w = Vec::new(); w.push(3); v = w; }
    let p; match x { 1 => p = P { a: 1, n: "p".to_string() }, _ => { p = P { a: 2, n: "q".to_string() }; } }
    println!("{} {} {:?} {} {}", x, pick(false), v, p.a, p.n); println!("{}", part("abc", c));
    let mut k; k = 5; k += 1; println!("{}", k);
    let r; loop { r = Some(4); break; } println!("{:?}", r);
    for i in 0..2 { let s; s = i.to_string(); println!("{}", s); }
    let never: String; if !c { never = "z".to_string(); println!("{}", never); }
    let z: &P; z = &p; println!("{}", z.a);
    let e; if c { e = "x"; } else { return; } println!("{}", e);
}
