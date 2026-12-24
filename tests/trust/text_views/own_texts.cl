fn f(l: String) -> (String, Option<i32>) { match l.split_once('=') { Some((k, v)) => (k.to_string(), v.parse::<i32>().ok()), None => (l.clone(), None) } }
fn g(l: String) -> (String, usize) { match l.split_once('=') { Some((k, _)) => (k.to_string(), 1), None => (String::new(), 0) } }
fn main() { println!("{:?} {:?} {:?}", f("a=1".to_string()), f("b".to_string()), g("c=1".to_string())); }
