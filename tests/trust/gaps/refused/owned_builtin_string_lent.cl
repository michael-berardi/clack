// CL4005
fn main() {
    let mut v = Vec::new();
    {
        let s = std::fs::read_to_string("/dev/null").unwrap();
        v.push(&s);
    }
    println!("{}", v.len());
}
