fn main() {
    let add = |a: i64, b: i64| a + b;
    println!("{}", add(2, 3));
    let base = 10;
    let up = |x| x + base;
    println!("{} {}", up(1), up(2));
    let mut n = 0;
    let mut inc = |by: i64| { n += by; };
    inc(2); inc(5);
    println!("{}", n);
    let name = "ann".to_string();
    let hi = move |s: &str| format!("{} {name}", s);
    println!("{}", hi("hello"));
    let safe = |a: i64, b: i64| -> Option<i64> { if b == 0 { return None; } Some(a / b) };
    println!("{:?} {:?}", safe(6, 3), safe(1, 0));
}
