// The parts of tuples in a list are kept apart, as in Rust: one is said to last as long as the program, the one beside it is lent.
struct V { code: &'static str }
fn keep(v: V) { print!("{} ", v.code); }
struct Bad { code: &'static str, text: String }
fn check(a: &Option<String>, b: &Option<String>) -> Result<i32, Bad> {
    for (name, value, leaf, code) in [("A", a, "s", "A_BAD"), ("B", b, "u", "B_BAD")] {
        let want = leaf.to_string();
        if value.as_deref() != Some(want.as_str()) { return Err(Bad { code, text: format!("{name} {want}") }); }
    }
    Ok(1)
}
fn f(a: &String) {
    let v = [(a, "x")]; for (val, code) in v { keep(V { code }); println!("{}", val); }
    let v = vec![(a, "y"), (a, "z")]; for (val, code) in v { keep(V { code }); println!("{}", val); }
    let v = [(1, a.as_str(), "w")]; keep(V { code: v[0].2 }); println!("{} {}", v[0].0, v[0].1);
}
fn main() {
    f(&"q".to_string());
    match check(&Some("s".to_string()), &None) { Ok(n) => println!("{}", n), Err(v) => println!("{} {}", v.code, v.text) }
}
