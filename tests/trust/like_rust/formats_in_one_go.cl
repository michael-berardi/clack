struct P { x: i32 }
impl std::fmt::Display for P { fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result { write!(f, "<{}:{}>", self.x, -self.x) } }
fn next(c: &mut i64) -> i64 { *c += 1; *c }
fn main() {
    let mut c = 0;
    let s = format!("{}-{}-{}", next(&mut c), next(&mut c), c);
    let mut v = vec![7u8, 8, 9];
    let t = format!("{}{}{}", v.pop().unwrap(), v.pop().unwrap(), v.len());
    println!("{} {}", s, t);
    for x in [0i64, -1, 9, 99999999, 100000000, 99999999999999, 100000000000000, i64::MAX, i64::MIN, -99999999] {
        let a = format!("a{}b{}c", x, x); let b = format!("{}{}", x, x as u64); let d = format!("{{{x}}}");
        println!("{} {} {} {} {} {}", a, a.len(), b, b.len(), d, format!("{}|{:>5}|{}|{}", x, 3, P { x: 4 }, x));
    }
    let mut o = String::from("x"); for i in 0..5 { o.push_str(&format!("{}{}", o.len(), i)); o += &format!("[{}]", o.len()); } println!("{}", o);
    let mut e = String::new(); e.push_str(&format!("{}", 5)); println!("{e} {}", u64::MAX);
    println!("{}", format!("n\0{}\0", 1u8).len()); println!("%d {}%s", 3);
}
