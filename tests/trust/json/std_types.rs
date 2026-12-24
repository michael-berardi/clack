use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::collections::*;
use std::path::*;
use std::time::Duration;
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize, Default)]
struct C {
    name: String,
    #[serde(default)]
    tags: BTreeSet<String>,
    #[serde(default)]
    env: BTreeMap<String, String>,
    dir: PathBuf,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    wait: Option<Duration>,
}
#[derive(Debug, Serialize, Deserialize)]
struct Q {
    q: VecDeque<i32>,
    m: HashMap<String, Vec<PathBuf>>,
    o: Option<PathBuf>,
    s: HashSet<u8>,
}
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
enum K {
    Up,
    Down,
}
fn c() -> C {
    C {
        name: "a".into(),
        tags: ["x", "y"].iter().map(|s| s.to_string()).collect(),
        env: BTreeMap::from([("K".to_string(), "v".to_string())]),
        dir: PathBuf::from("/a/b"),
        wait: Some(Duration::from_millis(1500)),
    }
}
fn t0() {
    println!("{}", serde_json::to_string(&c()).unwrap());
}
fn t1() {
    println!("{}", serde_json::to_string_pretty(&c()).unwrap());
}
fn t2() {
    let t = serde_json::to_string(&c()).unwrap();
    let d: C = serde_json::from_str(&t).unwrap();
    println!("{} {:?}", d == c(), d.dir.file_name());
}
fn t3() {
    let d: C = serde_json::from_str(r#"{"name":"z","dir":"x/y"}"#).unwrap();
    println!("{:?}", d);
}
fn t4() {
    let d: Result<C, _> = serde_json::from_str::<C>(r#"{"name":"z"}"#);
    println!("{}", d.unwrap_err());
}
fn t6() {
    let d: Q = serde_json::from_str(r#"{"q":[1,2],"m":{"a":["p","q/r"]},"o":null,"s":[1,1,2]}"#).unwrap();
    println!("{:?} {:?} {:?} {}", d.q, d.m["a"].iter().map(|p| p.display().to_string()).collect::<Vec<_>>(), d.o, d.s.len());
}
fn t7() {
    let m: BTreeMap<K, i32> = BTreeMap::from([(K::Down, 1), (K::Up, 2)]);
    let t = serde_json::to_string(&m).unwrap();
    println!("{t}");
    let b: BTreeMap<K, i32> = serde_json::from_str(&t).unwrap();
    println!("{:?}", b);
}
fn t8() {
    let m: BTreeMap<i32, String> = BTreeMap::from([(2, "b".into()), (1, "a".into())]);
    let t = serde_json::to_string(&m).unwrap();
    println!("{t}");
    let b: HashMap<i32, String> = serde_json::from_str(&t).unwrap();
    println!("{:?}", b.get(&2));
}
fn t9() {
    let m: HashMap<String, Value> = serde_json::from_str(r#"{"a":1,"b":[true]}"#).unwrap();
    let mut k: Vec<_> = m.iter().map(|(k, v)| format!("{k}={v}")).collect();
    k.sort();
    println!("{:?}", k);
}
fn t10() {
    let v = json!({"list": [1, 2, 3], "p": {"n": "x"}});
    let s: i64 = v["list"].as_array().unwrap().iter().filter_map(Value::as_i64).sum();
    println!("{s} {:?}", v["p"]["n"].as_str().map(str::to_uppercase));
}
fn t11() {
    let v = json!({"b": 1, "a": 2});
    println!("{:?}", v.as_object().unwrap().keys().cloned().collect::<Vec<String>>());
    println!("{:?}", v.as_object().map(|o| o.iter().map(|(k, v)| (k.clone(), v.as_i64().unwrap_or(0))).collect::<BTreeMap<_, _>>()));
}
fn t12() {
    let v: Vec<C> = vec![c()];
    println!("{}", serde_json::to_value(&v).unwrap()[0]["dir"]);
    let j = json!({ "p": PathBuf::from("a"), "d": Duration::from_secs(2), "m": BTreeMap::from([("k", 1)]) });
    println!("{j}");
}
fn t13() {
    let d: Duration = serde_json::from_str(r#"{"secs":1,"nanos":5}"#).unwrap();
    println!("{:?}", d);
    println!("{}", serde_json::from_str::<Duration>(r#"{"secs":1}"#).unwrap_err());
}
fn t14() {
    let l = "{\"q\":[1],\"m\":{},\"o\":\"x\",\"s\":[]}\nbad\n";
    let r: Vec<Result<Q, _>> = l.lines().map(serde_json::from_str::<Q>).collect();
    println!("{} {}", r[0].is_ok(), r[1].is_err());
}
fn t15() {
    let l = "{\"q\":[1],\"m\":{},\"o\":\"x\",\"s\":[]}\nbad\n";
    let r: Vec<Q> = l.lines().filter_map(|l| serde_json::from_str(l).ok()).collect();
    println!("{} {:?}", r.len(), r[0].o.as_deref().map(|p| p.to_path_buf()));
}
fn t16() {
    let r: Result<Vec<K>, serde_json::Error> = ["\"up\"", "\"down\""].iter().map(|s| serde_json::from_str(s)).collect();
    println!("{:?}", r.unwrap());
}
fn t17() {
    let x: (i32, String, Option<K>) = serde_json::from_str(r#"[1,"a","up"]"#).unwrap();
    println!("{:?}", x);
}
fn t18() {
    let v: Value = serde_json::to_value(c()).unwrap();
    let d: C = serde_json::from_value(v.clone()).unwrap();
    println!("{} {}", d == c(), v["tags"].as_array().map_or(0, Vec::len));
    println!("{:?}", v.get("env").and_then(|e| e.get("K")).and_then(Value::as_str).unwrap_or("none"));
}
fn main() {
    println!("-- 0");
    t0();
    println!("-- 1");
    t1();
    println!("-- 2");
    t2();
    println!("-- 3");
    t3();
    println!("-- 4");
    t4();
    println!("-- 6");
    t6();
    println!("-- 7");
    t7();
    println!("-- 8");
    t8();
    println!("-- 9");
    t9();
    println!("-- 10");
    t10();
    println!("-- 11");
    t11();
    println!("-- 12");
    t12();
    println!("-- 13");
    t13();
    println!("-- 14");
    t14();
    println!("-- 15");
    t15();
    println!("-- 16");
    t16();
    println!("-- 17");
    t17();
    println!("-- 18");
    t18();
}
