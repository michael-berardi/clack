// Names that a pattern or a loop gives through a `&`, next to other references, and in functions that take a closure.
#[derive(Debug)]
enum E { A(String), B(String), C }
struct S { s: String }

fn first<'a>(v: &'a [String], o: &'a String) -> &'a String { match v { [f, ..] => f, _ => o } }
fn first_of<'a, T>(v: &'a [T], o: &'a T) -> &'a T { match v { [f, ..] => f, _ => o } }
fn named<'a>(e: &'a E, o: &'a String) -> &'a String { match e { E::A(f) => f, E::B(g) => g, E::C => o } }
fn either<'a>(v: &'a Option<String>, c: bool, o: &'a String) -> &'a String { if let Some(f) = v { if c { f } else { o } } else { o } }
fn field<'a>(v: &'a S, o: &'a String) -> &'a String { match v { S { s } if s.len() > 1 => s, _ => o } }
fn number<'a>(v: &'a Option<i64>, o: &'a i64) -> &'a i64 { match v { Some(f) => f, _ => o } }
fn find<'a, T, F: Fn(&T) -> bool>(v: &'a Vec<T>, f: F) -> Option<&'a T> { for x in v { if f(x) { return Some(x); } } None }
fn find_text<'a>(v: &'a Vec<String>, f: impl Fn(&String) -> bool) -> &'a String { let w = v; for x in w { if f(x) { return x; } } &v[0] }

fn main() {
    let v = vec!["one".to_string(), "three".to_string()];
    let o = "other".to_string();
    println!("{} {} {}", first(&v, &o), first(&Vec::new(), &o), first_of(&vec![1, 2], &7));
    println!("{} {} {}", named(&E::A("a".to_string()), &o), named(&E::B("b".to_string()), &o), named(&E::C, &o));
    println!("{} {} {}", either(&Some("x".to_string()), true, &o), either(&Some("x".to_string()), false, &o), either(&None, true, &o));
    println!("{} {}", field(&S { s: "long".to_string() }, &o), field(&S { s: "l".to_string() }, &o));
    println!("{} {}", number(&Some(3), &4), number(&None, &4));
    println!("{:?} {:?}", find(&v, |k| k.len() > 3), find(&v, |k| k.len() > 9));
    let r = find_text(&v, |k| k.contains("th"));
    println!("{} {:?}", r, v);
}
