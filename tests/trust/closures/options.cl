fn main() {
    let a: Option<i64> = Some(4);
    println!("{:?}", a.map(|x| x + 1));
    println!("{}", a.map_or(0, |x| x * 2));
    println!("{}", a.is_some_and(|x| x > 3));
    let r: Result<i64, String> = Err("bad".to_string());
    println!("{:?}", r.map_err(|e| format!("{}!", e)));
}
