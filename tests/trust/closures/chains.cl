fn main() {
    let v = vec![3, 1, 2];
    let d: Vec<i64> = v.iter().map(|x| x * 2).filter(|x| *x > 2).collect();
    println!("{:?}", d);
    println!("{}", v.iter().any(|&x| x == 2));
    let s: i64 = v.iter().sum();
    println!("{}", s);
    for (i, x) in v.iter().enumerate() { println!("{} {}", i, x); }
}
