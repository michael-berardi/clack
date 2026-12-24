// Generic functions where the type is a reference.
use std::fmt::Display; use std::collections::HashMap; use std::hash::Hash;
fn count<K: Hash + Eq + Clone, I: Iterator<Item = K>>(i: I) -> HashMap<K, usize> { let mut m = HashMap::new(); for k in i { *m.entry(k.clone()).or_insert(0) += 1; } m }
fn show<T: Display + Clone>(l: &[T]) -> String { l.iter().map(|x| x.to_string()).collect::<Vec<_>>().join(",") }
fn big<T: PartialOrd + Copy>(l: &[T]) -> T { let mut m = l[0]; for x in l { if *x > m { m = *x; } } m }
fn first<T: Clone>(l: &[T]) -> Option<T> { l.first().cloned() }
fn pair<T: Clone>(t: &T) -> (T, T) { (t.clone(), t.clone()) }
fn len<S: AsRef<str>>(s: S) -> usize { s.as_ref().len() }
fn own<S: Into<String> + Clone>(s: S) -> String { let a: String = s.clone().into(); a + &s.into() }
fn eq<T: PartialEq>(a: T, b: T) -> bool { a == b }
fn max<T: Ord>(a: T, b: T) -> T { if a.cmp(&b) == std::cmp::Ordering::Less { b } else { a } }
fn main() {
    let w = vec!["a".to_string(), "b".to_string(), "a".to_string()]; let m = count(w.iter()); println!("{} {}", m[&"a".to_string()], m.len()); let m = count(w.iter().map(|s| s.as_str())); println!("{}", m["b"]);
    println!("{} {}", show(&["x", "y"]), show(&w)); println!("{} {}", big(&[1, 5, 2]), big(&["q", "z", "c"])); let r: Vec<&String> = w.iter().collect(); println!("{:?} {:?}", first(&r), pair(&&w[1]));
    println!("{} {} {}", len("abc"), len(&w[0]), len(&&w[0])); println!("{} {}", own("x"), own(&w[1])); println!("{} {}", eq(&w[0], &w[2]), eq(&1, &2)); println!("{} {}", max(&3, &4), max(&w[0], &w[1]));
}
