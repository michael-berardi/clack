fn at(s: &str) -> Option<usize> { s.find(':') }
fn q(s: &str) -> Option<&str> { let i = s.find(':')?; Some(&s[i + 1..]) }
fn main() {
    let s = "ab:cd:e";
    if let Some(i) = s.find(':') { println!("{}", &s[..i]); }
    match s.rfind(':') { Some(i) => println!("{}", &s[i..]), None => println!("none") }
    let i = s.find("cd").unwrap(); println!("{}", i);
    let k = s.find('z'); println!("{}", k.is_none());
    let m = s.find('d'); if let Some(m) = m { println!("{}", m); }
    println!("{:?} {:?}", at(s), q("k:v")); println!("{}", s.find('z').unwrap_or(s.len()));
    println!("{:?}", s.find(['x', 'd'])); println!("{:?}", s.find(&['x', 'd'][..]).is_some());
    let mut rest = s; while let Some(n) = rest.find(':') { println!("{}", &rest[..n]); rest = &rest[n + 1..]; }
    let o = s.find(':'); println!("{:?}", o);
}
