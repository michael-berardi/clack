// A Map in an array, and one that is lent there: what is in it has the type of the whole.
use std::collections::HashMap;
fn main() {
    let mut m: HashMap<String, i64> = HashMap::new(); m.insert("k".to_string(), 3);
    { let a = [&m]; match a[0].get("k") { Some(z) => println!("{}", z), None => {} } println!("{:?} {}", a[0].get("x"), a.len()); }
    let b = [m.clone(), HashMap::new()]; println!("{:?} {} {}", b[0].get("k"), b[1].len(), b[0].contains_key("k"));
    let c = [Some(&m), None]; println!("{}", c[0].unwrap().len()); let d = [[&m]]; println!("{}", d[0][0].len()); let e = [&m; 2]; println!("{:?}", e[1].get("k"));
}
