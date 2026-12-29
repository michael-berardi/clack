// CL4003
fn main() {
    let r = std::process::run("echo", vec!["x".to_string()]);
    let v = r.stdout;
    drop(v);
    println!("{}", v.len());
}
