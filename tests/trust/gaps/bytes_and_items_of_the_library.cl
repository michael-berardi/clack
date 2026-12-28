// The bytes of a text of the library and the items of its lists are lent; what is copied out of them stays when it goes.
fn sum(b: &[u8]) -> u64 { let mut n = 0u64; for x in b { n += *x as u64; } n }
fn own(s: String) -> Vec<u8> { s.into_bytes() }
fn bytes_of(s: &str) -> Vec<u8> { s.as_bytes().to_vec() }
fn longest(v: &Vec<String>) -> usize { let a = v.first().unwrap(); let b = v.last().unwrap(); if a.len() > b.len() { a.len() } else { b.len() } }
fn head(v: &Vec<String>) -> &String { v.first().unwrap() }
fn main() {
    // The bytes of a text of the library.
    let a = std::env::current_dir().unwrap();
    let b = a.as_bytes();
    println!("{} {}", b.len() == a.len(), b[0] == a.as_bytes()[0]);
    println!("{}", sum(b) == sum(a.as_bytes()));
    let mut n = 0u64; for x in a.bytes() { n += x as u64; }
    println!("{}", n == sum(b));
    let m: u64 = a.as_bytes().iter().map(|x| *x as u64).sum(); println!("{}", m == n);
    let k = b.to_vec(); let c: Vec<u8> = a.bytes().collect(); let l = a.bytes().count(); let f = a.bytes().next().unwrap();
    let h = b[0]; let w = a.bytes().filter(|x| *x == b'/').count(); let e = a.as_bytes().first().copied();
    drop(a);
    println!("{} {} {} {} {} {}", k == c, l == k.len(), f == h, w > 0, k[0] == h, e == Some(h));
    let mut s = "abc".to_string(); let q = s.as_bytes().len(); s.push('d'); println!("{} {:?}", q, s.as_bytes());
    let t = s.bytes().rev().collect::<Vec<u8>>(); s.push('e'); println!("{:?} {}", t, s);
    println!("{:?} {:?}", own(s), bytes_of("hi"));
    let r = { let i = std::env::current_dir().unwrap(); let o = i.as_bytes(); o.len() }; println!("{}", r > 0);

    // The items of a list of the library.
    let v = std::env::args();
    let b = v.first().unwrap(); let c = b;
    println!("{} {} {}", b == c, b.len() == v[0].len(), v.get(0).unwrap() == v.last().unwrap());
    if let Some(x) = v.get(0) { println!("{}", x == b); }
    println!("{} {}", v.get(9).is_none(), longest(&v) > 0);
    println!("{}", head(&v) == b);
    let kept = v.first().unwrap().clone(); let two = v.last().cloned().unwrap(); let len = v.get(0).unwrap().len(); let own = v.first().unwrap().to_string();
    let z = match v.first() { Some(x) => x.len(), None => 0 };
    drop(v);
    println!("{} {} {}", kept == two, len == own.len(), z == len);
    let mut v = std::fs::read_dir(".").unwrap(); let n = v.len(); let o = v.first().unwrap().clone(); v.push(o.clone()); println!("{} {}", v.len() == n + 1, *v.last().unwrap() == o);
    let g: String = v.first().unwrap().to_owned(); let mut all = Vec::new(); all.push(v.first().unwrap().clone()); drop(v); println!("{}", all[0] == g);

    // What is read out of the bytes, one by one.
    let a = std::env::current_dir().unwrap();
    let b = a.as_bytes(); let mut k = Vec::new();
    for x in a.as_bytes() { k.push(*x); }
    for &x in b { k.push(x); }
    for x in b.iter() { k.push(*x); }
    for (i, x) in b.iter().enumerate() { if i < 3 { k.push(*x); } }
    let m = *b.iter().max().unwrap(); let r = &b; let o = r[0]; let p = &b[1..]; let q = p.to_vec();
    let i = match b.first() { Some(&x) => x, None => 0 }; let j = match b.last() { Some(x) => *x, None => 0 };
    let n = b.len();
    drop(a);
    println!("{} {} {} {} {}", k.len() == 3 * n + 3, k.contains(&m), o == i, q.len() == n - 1, k[n - 1] == j);
}
