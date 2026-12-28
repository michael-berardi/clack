// CL4005
fn main() {
    let mut kept: Vec<&str> = Vec::new();
    {
        let s = std::fs::read_to_string("/dev/null").unwrap();
        for l in s.lines() { kept.push(l); }
    }
    println!("{}", kept.len());
}
