// CL4004
fn main() {
    let mut o = Some(Some(String::from("a")));
    if let Some(Some(s)) = &o { o = None; println!("{}", s); }
}
