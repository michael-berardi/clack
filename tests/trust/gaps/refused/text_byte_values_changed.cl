// CL4004
fn main() {
    let mut a = "ab".to_string();
    let b = a.bytes();
    a.push_str("cd");
    for x in b { println!("{}", x);
    }
}
