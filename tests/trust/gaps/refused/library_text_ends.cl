// CL4005
fn main() {
    let mut out = "x";
    {
        let a = std::env::args().nth(0).unwrap_or("d".to_string());
        let b = a.as_str();
        out = if b.len() > 3 { &b[..3] } else { b };
    }
    println!("{}", out);
}
