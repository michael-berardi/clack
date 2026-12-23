// What everyday programs use, one function each. The output is in everyday.txt, the same with and without --release.
struct P { n: usize, s: Vec<usize> }
struct A { n: i64 }
struct B { n: i64 }
impl A { fn flag(&self, k: i64) -> i64 requires { k > 0 } { self.n + k } }
impl B { fn flag(&self, k: i64) -> i64 { self.n - k } }
enum E { Two(i64, i64), None0 }

fn numbers_take_the_type_they_meet() {
    let v: Vec<usize> = vec![4, 9, 2];
    let mut best = 0;
    for x in &v { if *x > best { best = *x; } }
    let bytes: Vec<u8> = vec![4, 9, 2];
    let mut t = 0;
    for x in &bytes { t += *x as i64; }
    let mut p = P { n: 0, s: Vec::new() };
    let a = 5;
    p.s.push(a);
    let mut k = 0;
    k += p.n;
    let mut i = 0;
    while i < v.len() { i += 1; }
    println!("{} {} {} {} {}", best, t, p.s[k], k, i);
}

fn enumerated() {
    let v = vec![1, 2];
    for (i, x) in v.iter().enumerate() { for (j, y) in v.iter().enumerate() { print!("{}{} {}{} ", i, j, x, y); } }
    let t: Vec<String> = "a b c".split(" ");
    for (i, x) in t.iter().enumerate() { if i == 1 { continue; } print!("{}{} ", i, x); }
    for (_, x) in t.iter().enumerate() { print!("{} ", x); }
    let p: Vec<(i64, String)> = vec![(1, "one".to_string()), (2, "two".to_string())];
    for (n, w) in &p { print!("{}{} ", n, w); }
    println!("");
}

fn over_a_map() {
    let mut m: Map<String, i64> = Map::new();
    m.insert("b", 1); m.insert("a", 2); m.insert("c", 3); m.remove("a");
    let mut sum = 0;
    for (k, v) in &m { if v == 2 { continue; } sum += v; print!("{}={} ", k, v); }
    for k in m.keys() { m.insert(k, 10); }
    for (_, v) in &m { sum += v; }
    let empty: Map<String, i64> = Map::new();
    for (k, v) in &empty { println!("never {} {}", k, v); }
    println!("{}", sum);
}

fn half(o: Option<i64>) -> i64 { let Some(x) = o else { return -1; }; x / 2 }
fn both(e: &E) -> i64 { let E::Two(p, q) = e else { return 0; }; p + q }

fn patterns_in_conditions() {
    let mut m: Map<String, i64> = Map::new();
    m.insert("a", 1);
    if let Some(x) = m.get("a") { print!("{} ", x); }
    let r: Result<i64, String> = Err("bad".to_string());
    if let Err(e) = r { print!("{} ", e); }
    let mut v = vec![1, 2, 3];
    while let Some(k) = v.pop() { if k == 2 { continue; } print!("{} ", k); }
    let z = if let Some(q) = m.get("b") { q } else if let Some(q) = m.get("a") { q + 10 } else { 0 };
    println!("{} {} {} {} {}", half(Some(4)), half(None), both(&E::Two(1, 2)), both(&E::None0), z);
}

fn text_len(s: &str) -> usize { s.len() }

fn parts_of_text() {
    let s = "a,b";
    match s.find(",") { Some(i) => print!("{}|{} ", &s[..i], &s[i + 1..]), None => print!("none ") }
    let own = String::from("héllo");
    print!("{} {} {} [{}] ", text_len(&own), &own[0..1], &own[3..], &own[2..2]);
    let list = vec![1, 2, 3, 4];
    println!("{:?} {:?} {}", list[1..3], list[..0], list[2..].len());
}

fn characters() {
    let mut s = String::new();
    let mut n = 0;
    for c in "héy 😀".chars() { s.push(c); n += 1; if c == 'é' { s.push('!'); } }
    let q = b'\n' as i64 + b'a' as i64;
    println!("{} {} {} {} {}", s, s.len(), n, "a\xffb".chars().len(), q);
}

fn shown_for_debugging() {
    let xs = vec![1, 2, 3];
    let n: Vec<Vec<String>> = vec![vec!["a\"b\n".to_string()], vec![]];
    let e: Vec<i64> = vec![];
    let o: Option<String> = Some("x".to_string());
    println!("{:?} {:?} {:?} {:?} {:?} {}", xs, n, e, o, "q", "q");
}

// A text of the program is shared until it is changed: nothing may change the text itself.
fn shared_text() {
    let mut a = String::from("same");
    let b = "same";
    a.push_str("!");
    let mut c = String::new();
    c.push_str("");
    c.push_str(b);
    let mut d = c.clone();
    d.clear();
    d.push('x');
    let mut words: Vec<String> = Vec::new();
    for _ in 0..2 { let mut w = String::from("w"); w.push_str("1"); words.push(w); }
    println!("{} {} {} {} {} {}", a, b, c, d, words[0], words[1]);
}

fn json_objects() {
    let mut j = std::json::parse("{\"b\":1,\"a\":[1,2],\"b\":3}").unwrap();
    for k in j.keys() { print!("{} ", k); }
    println!("{}", j.stringify());
    let mut text = String::from("{");
    for i in 0..100000 { if i > 0 { text.push(','); } text.push_str(format!("\"k{}\":{}", i, i)); }
    text.push('}');
    let big = std::json::parse(text.as_str()).unwrap();
    let mut sum = 0;
    for i in 0..100000 { sum += big.get(format!("k{}", i)).unwrap().as_i64().unwrap(); }
    println!("{} {}", big.keys().len(), sum);
}

// The list gets shorter inside the loop, so the check of the index has to stay.
fn shrinks(v: &mut Vec<i64>) -> i64 {
    let mut sum = 0;
    let n = v.len();
    let mut i = 0;
    while i < n { if i >= v.len() { break; } sum += v[i]; v.pop(); i += 1; }
    sum
}

fn deep(n: i64) -> i64 { if n < 2 { n } else { deep(n - 1) + deep(n - 2) } }

fn main() {
    numbers_take_the_type_they_meet();
    enumerated();
    over_a_map();
    patterns_in_conditions();
    parts_of_text();
    characters();
    shown_for_debugging();
    shared_text();
    json_objects();
    let a = A { n: 1 };
    let b = B { n: 2 };
    let mut v = vec![1, 2, 3, 4, 5];
    println!("{} {} {} {}", a.flag(1), b.flag(0), shrinks(&mut v), deep(20));
    let mut s = String::new();
    let mut all = String::new();
    for _ in 0..200 { all.push_str(std::crypto::sha256::str(s.as_str())); s.push_str("abQ"); }
    println!("{}", std::crypto::sha256::str(all.as_str()));
}
