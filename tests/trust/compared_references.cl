#[derive(Debug, Clone, PartialEq, PartialOrd)]
struct P { a: u32, b: String }
#[derive(Debug, PartialEq, PartialOrd)]
struct R<'a> { p: &'a P, o: Option<&'a u32>, s: &'a str }
#[derive(Debug, PartialEq)]
enum E<'a> { A(&'a u32), B { l: &'a Vec<u32> }, C }
fn main() {
    let n = "3".parse::<u32>().unwrap(); let m = "3".parse::<u32>().unwrap(); let k = "4".parse::<u32>().unwrap();
    let v = vec![n, m]; let w = vec![m, n]; let none: Option<&Vec<u32>> = None;
    println!("{} {}", Some(&n) == Some(&m), Some(&n) != Some(&k));
    println!("{} {} {}", Some(&v) == Some(&w), none == Some(&v), none == None);
    println!("{} {}", (&n, &v) == (&m, &w), (&n, 1) == (&k, 1));
    println!("{} {}", vec![&n, &k] == vec![&m, &k], vec![&n] == vec![&k]);
    let (p, q) = (P { a: n, b: "x".into() }, P { a: m, b: "x".into() });
    println!("{}", R { p: &p, o: Some(&n), s: "t" } == R { p: &q, o: Some(&m), s: "t" });
    println!("{} {}", E::A(&n) == E::A(&m), E::B { l: &v } == E::B { l: &w });
    println!("{} {}", E::A(&n) == E::C, E::A(&n) == E::A(&k));
    println!("{} {}", Some(&n) < Some(&k), (&k, 1) < (&n, 2));
    println!("{} {}", vec![&n] < vec![&k], Some(&p) == Some(&q));
    let r1: Result<&u32, &str> = Ok(&n); let r2: Result<&u32, &str> = Ok(&m); let r3: Result<&u32, &str> = Err("no");
    println!("{} {} {}", r1 == r2, r1 == r3, r3 == Err("no"));
    println!("{} {}", v.iter().max() == Some(&n), v.first() == w.last());
    println!("{}", v.iter().position(|x| Some(x) == w.get(1)).unwrap());
    assert_eq!(v.get(0), Some(&m)); let nn = Some(Some(&n)); println!("{}", nn == Some(Some(&m)));
    println!("{:?} {:?}", [&k, &n].iter().min(), Some(&n).cmp(&Some(&k)));
}
