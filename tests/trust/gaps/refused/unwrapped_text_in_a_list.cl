// CL4004
fn main() {
    let mut o = vec![String::from("a")];
    if let Some(s) = o.first() { o.clear(); println!("{}", s); }
}
