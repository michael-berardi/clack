// CL4004
fn main() {
    let mut s = std::fs::read_to_string("/dev/null").expect("there");
    let l = s.as_str();
    let t = if l.len() > 3 { &l[..3] } else { l };
    s.push_str("more");
    println!("{}", t);
}
