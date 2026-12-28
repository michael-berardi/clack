// CL4005
fn some() -> Option<String> { Some("abcd".to_string()) }
fn main() {
    let mut out = "x";
    {
        let s = some().unwrap();
        let line = s.as_str();
        out = if line.len() > 3 { &line[..3] } else { line };
    }
    println!("{}", out);
}
