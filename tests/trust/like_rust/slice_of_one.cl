use std::slice;
#[derive(Debug, Clone)]
struct B { n: i32, s: String }
fn total(all: &[String]) -> usize { all.iter().map(|s| s.len()).sum() }
fn show(all: &[B]) -> String { all.iter().map(|b| format!("{}{}", b.n, b.s)).collect::<Vec<_>>().join(",") }
fn one(b: &B) -> &[B] { slice::from_ref(b) }
fn via(b: &B, s: &String, t: &str) -> usize { let x = total(slice::from_ref(s)); println!("{} {:?}", show(slice::from_ref(b)), slice::from_ref(&t)); x }
fn main() {
    let b = B { n: 1, s: "x".to_string() }; println!("{:?} {}", one(&b), show(one(&b)));
    let s = "abc".to_string(); println!("{}", via(&b, &s, "q"));
    println!("{:?} {:?}", slice::from_ref(&5), std::slice::from_ref(&b.s));
    let list = vec![b.clone(), B { n: 2, s: "y".to_string() }]; println!("{}", show(slice::from_ref(&list[1])));
    let probe = |c: bool| if c { show(slice::from_ref(&b)) } else { String::new() }; println!("{} {}", probe(true), probe(false));
    println!("{}", show(slice::from_ref(&B { n: 7, s: "t".to_string() })));
}
