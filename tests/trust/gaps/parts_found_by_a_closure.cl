fn main() {
    let t = String::from("one=two=three four");
    println!("{:?}", "k=v=w".splitn(2, |c| c == '=').collect::<Vec<&str>>());
    println!("{:?} {:?}", t.splitn(2, |c: char| c == '=').collect::<Vec<_>>(), t.splitn(0, |c: char| c == '=').count());
    let v: Vec<&str> = t.splitn(3, |c: char| !c.is_alphabetic()).collect(); let z = String::from("a text in its place"); println!("{:?} {}", v, z);
    for x in t.splitn(2, |c: char| c == ' ') { println!("{x}"); }
}
