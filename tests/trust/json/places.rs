use serde_json::{json, Map, Value};
fn set(v: &mut Value, n: i64) { v["set"] = json!(n); }
fn bump(v: &mut Value) { *v = json!(v.as_i64().unwrap() + 1); }
fn first<'a>(v: &'a Value, key: &str) -> &'a Value { &v[key] }
fn main() {
    let mut v = json!({"b": 1});
    v["new"] = json!({ "z": 1 });
    v["new"]["y"] = json!(true);
    v["new"]["w"]["deep"]["er"] = json!(-3);
    v["new"]["a"] = Value::Null;
    println!("{}", v);
    set(&mut v["made"], 5);
    set(&mut v, 6);
    bump(&mut v["b"]);
    println!("{}", v);
    println!("{}", first(&v, "new")["w"]);
    let i = 1;
    let mut a = json!([[1, 2], [3, 4]]);
    a[i][0] = json!("x");
    a[0] = json!({});
    a[0]["k"] = json!(i);
    println!("{} {}", a, a[7]["none"]);
    let key = "b".to_string();
    println!("{} {}", v[&key], v[key.as_str()]);
    let x = &v["new"]["z"];
    println!("{}", x);
    let y = v["new"].clone();
    println!("{}", y["y"]);
    let mut n = Value::Null;
    n["from"]["nothing"] = json!([]);
    println!("{}", n);
    if v["b"] == 2 && v["b"] != 3 && v["b"] != "2" && v["new"]["y"] == true && json!(1.5) == 1.5 && json!("s") == "s".to_string() { println!("equal"); }
    let mut m: Map<String, Value> = Map::new();
    m.insert("q".to_string(), json!(1));
    m.insert("c".to_string(), json!(2));
    m.insert("q".to_string(), json!(3));
    for (k, x) in &m { println!("{} {}", k, x); }
    println!("{} {:?} {}", m.len(), m.get("c"), m.contains_key("zz"));
    let u: u64 = 18446744073709551615;
    println!("{}", json!([u, 1u8, -5i32, 2.0f32, 'c', (1, "t"), [1, 2], vec![Some(1), None]]));
    let mut count = 0;
    for x in json!([1, "a", null, {"k": []}]).as_array().unwrap() {
        match x { Value::Number(n) if n.as_i64() == Some(1) => count += 1, Value::String(s) if s == "a" => count += 10, Value::Object(o) => count += 100 * o.len(), _ => count += 1000 }
    }
    println!("{}", count);
    if let Value::Object(o) = &v { println!("{}", o.len()); }
    if let Some(Value::String(s)) = json!({"a": "deep"}).get("a") { println!("{}", s); }
    println!("{}", json!({ "a": 1, "a": 2, "0": 3 }));
}
