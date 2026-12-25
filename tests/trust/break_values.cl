// What `break` gives has one type, whichever of them says it: the first one may be a `Vec::new()` or a `None`.
fn list(n: i64) -> Vec<String> { let r = 'a: { if n == 7 { break 'a Vec::new(); } vec![String::from("a")] }; r }
fn main() {
    println!("{:?} {:?}", list(7), list(1));
    let r = 'a: { if list(1).len() == 7 { break 'a Vec::new(); } vec![String::from("text")] };
    println!("{:?}", r);
    let o = 'a: { if r.len() == 7 { break 'a None; } Some(r[0].clone()) };
    println!("{:?}", o);
    let w = vec![vec![1, 2], vec![3, 4]];
    let n = 'o: { for v in &w { for n in v { if *n == 3 { break 'o n; } } } &w[0][0] };
    println!("{}", n);
    let names = vec![String::from("x"), String::from("yy")];
    let long: &String = 'o: { for s in &names { if s.len() == 2 { break 'o s; } } &names[0] };
    println!("{} {}", long, long.len());
    let mut i = 0;
    'a: { if w.len() == 2 { break 'a; } i = 1; }
    println!("{}", i);
    let deep: Vec<Vec<String>> = vec![vec![String::from("p")], vec![String::from("q")]];
    let mut kept: Vec<&String> = Vec::new();
    for v in &deep { for s in v { kept.push(s); } }
    println!("{:?}", kept);
}
