fn show<S: Into<String>>(s: S) -> usize { let t: String = s.into(); t.len() }
fn put<S: Into<String>>(s: S) -> String { s.into() }
fn id<T>(t: T) -> T { t }
fn two<T: std::fmt::Display>(a: T, b: T) -> String { format!("{}{}", a, b) }
fn take(s: &String) -> usize { s.len() }
fn main() {
    let o = "abc".to_string(); println!("{} {} {}", show(&o), show("b"), show(o.clone()));
    println!("{} {}", put("x"), put(&o)); println!("{}", take(id(&o))); println!("{}", two(&o, &o)); println!("{}", two("p", "q"));
}
