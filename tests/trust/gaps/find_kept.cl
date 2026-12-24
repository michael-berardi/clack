fn main() {
    let text = "a=b".to_string();
    let sep = text.find("=");
    match sep { Some(i) => println!("{}", i), None => println!("none") }
    if let Some(i) = sep { println!("{}", i + 1); }
    println!("{:?} {}", sep, sep.is_some());
    let k = text.find('b').unwrap_or(9); println!("{}", k);
}
