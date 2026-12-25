fn main() {
    let mut i: i64 = 1;
    for k in 0..19 { let up = i; let s = format!("{}", up); let m = format!("{}", -up); let less = up - 1; println!("{} {} {} {} {}", s, m, s.len(), m.len(), format!("{less}")); if k < 18 { i *= 10; } }
    let a: i64 = i64::MIN; let b = i64::MAX; let c = u64::MAX; let d: u8 = 255; let e: i8 = -128; let f: i64 = 99999999999999; let h: i64 = 100000000000000;
    println!("{}|{}|{}|{}|{}|{}|{}|{}", format!("{}", a), format!("{b}"), format!("{0}", c), format!("{}", d), format!("{}", &e), format!("{}", -f), format!("{}", -h), format!("{}", 'x'));
    println!("{}", format!("{}", a)); println!("{}", c);
    let mut t = format!("{}", h); t.push_str("abcdefgh"); println!("{}", t);
    let mut u = format!("{}", 12); u.push('x'); u += &format!("{}", 7u32); println!("{}", u);
}
