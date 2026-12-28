// CL4005
fn main() {
    let mut kept: Vec<&str> = Vec::new();
    {
        let a = std::fs::read_to_string("/dev/null").ok().unwrap_or_default();
        for l in a.lines() { kept.push(l); }
    }
    println!("{}", kept.len());
}
