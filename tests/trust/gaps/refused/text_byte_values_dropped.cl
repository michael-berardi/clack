// CL4004
fn main() {
    let a: String = "ab".to_string() + "cd";
    let b = a.bytes();
    drop(a);
    for x in b { println!("{}", x);
    }
}
