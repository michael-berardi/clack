// CL4003
fn main() {
    let r = std::http::get("http://127.0.0.1:1/");
    let v = r.error;
    drop(v);
    println!("{}", v.len());
}
