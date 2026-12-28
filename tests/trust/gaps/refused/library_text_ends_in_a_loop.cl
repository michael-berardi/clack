// CL4005
fn main() {
    let mut out = "x";
    for a in std::env::args() { let b = a.as_str(); out = if b.len() > 3 { &b[..3] } else { b }; }
    println!("{}", out);
}
