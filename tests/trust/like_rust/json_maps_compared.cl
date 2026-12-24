use serde_json::{json, Map, Value};
fn main() {
    let mut v = json!({"a": 1, "b": [1, "x"]});
    let m = v.as_object_mut().unwrap();
    let mut n = m.clone();
    println!("{}", *m == n); assert_eq!(*m, n);
    n.insert("c".to_string(), json!(null));
    println!("{} {}", *m == n, *m != n); assert_ne!(*m, n);
    let k: Map<String, Value> = n.clone(); assert_eq!(k, n); assert_eq!(&k, &n); println!("{}", &k == &n);
    println!("{}", Some(k.clone()) == Some(n.clone()));
}
