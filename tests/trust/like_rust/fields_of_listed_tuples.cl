// A name out of a list of tuples refers to what its own field of the tuple refers to, and to nothing of the others.
use std::path::Path;
struct V { code: &'static str, detail: String }
impl V { fn new(code: &'static str, detail: impl Into<String>) -> Self { V { code, detail: detail.into() } } }
const A: &str = "A"; const B: &str = "B";
struct Env { a: Option<String>, b: Option<String> }
fn look(env: &Env, root: &Path) -> Result<(), V> {
    for (name, value, leaf, code) in [(A, &env.a, "s", "NOT_A"), (B, &env.b, "u", "NOT_B")] {
        let expected = root.join(leaf);
        if value.as_deref().map(Path::new) != Some(expected.as_path()) {
            return Err(V::new(code, format!("{name} must be {}, found {}", expected.display(), match value { Some(value) => Path::new(value).display().to_string(), None => "unset".to_owned() })));
        }
    }
    Ok(())
}
fn first(s: &String) -> V { let a = [(1, s, "X"), (2, s, "Y")]; V::new(a[0].2, s.as_str()) }
fn named(s: &String) -> V { let a = [(1, s, "X"), (2, s, "Y")]; let (n, _s, c) = a[1]; V::new(c, n.to_string()) }
fn kept() -> &'static str { let mut k = "k"; { let s = "gone".to_string(); let a = [(&s, "X"), (&s, "Z")]; for (_s, c) in a { k = c; } } k }
fn main() {
    let e = Env { a: Some("/r/s".to_string()), b: None };
    match look(&e, Path::new("/r")) { Ok(()) => println!("ok"), Err(v) => println!("{} {}", v.code, v.detail) }
    let s = "s".to_string();
    println!("{} {} {} {} {}", first(&s).code, first(&s).detail, named(&s).code, named(&s).detail, kept());
}
