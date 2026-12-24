use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::cell::RefCell;
use std::collections::*;
use std::fs;
use std::path::*;
use std::rc::Rc;
use std::sync::*;
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Default)]
struct Cfg {
    name: String,
    #[serde(default)]
    tags: BTreeSet<String>,
    #[serde(default)]
    env: BTreeMap<String, String>,
    root: Option<PathBuf>,
    #[serde(skip_serializing_if = "Vec::is_empty", default)]
    deps: Vec<Dep>,
}
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq)]
#[serde(rename_all = "camelCase")]
struct Dep {
    crate_name: String,
    ver: (u32, u32),
    kind: Kind,
}
#[derive(Serialize, Deserialize, Debug, Clone, PartialEq, Eq, Hash, PartialOrd, Ord)]
#[serde(rename_all = "lowercase")]
enum Kind {
    Dev,
    Build,
}
#[derive(Serialize, Deserialize, Debug, Clone)]
struct Page<T> {
    items: Vec<T>,
    next: Option<u32>,
}
fn load<T: serde::de::DeserializeOwned>(s: &str) -> Result<T, Box<dyn std::error::Error>> {
    Ok(serde_json::from_str(s)?)
}
fn dump<T: Serialize>(t: &T) -> String {
    serde_json::to_string(t).unwrap()
}
fn cfg() -> Cfg {
    Cfg {
        name: "a".into(),
        tags: ["x", "b"].iter().map(|s| s.to_string()).collect(),
        env: BTreeMap::from([("K".into(), "V".into())]),
        root: Some("/r/s".into()),
        deps: vec![Dep { crate_name: "q".into(), ver: (1, 2), kind: Kind::Dev }],
    }
}
fn t0() {
    let c = cfg();
    let s = dump(&c);
    println!("{s}");
    println!("{}", load::<Cfg>(&s).unwrap() == c);
}
fn t1() {
    let p: Page<Dep> = load(r#"{"items":[{"crateName":"z","ver":[3,4],"kind":"build"}],"next":null}"#).unwrap();
    println!("{:?}", p.items.iter().map(|d| (d.crate_name.as_str(), d.ver.0 + d.ver.1, d.kind.clone())).collect::<Vec<_>>());
    println!("{}", dump(&p));
}
fn t2() {
    let v: Vec<Value> = "{\"a\":1}\n{\"a\":2,\"b\":\"x\"}".lines().map(|l| serde_json::from_str(l).unwrap()).collect();
    println!("{}", v.iter().filter_map(|v| v.get("a").and_then(Value::as_i64)).sum::<i64>());
    println!("{:?}", v.iter().find_map(|v| v["b"].as_str().map(String::from)));
}
fn t3() {
    let v = json!({"xs": [1, 2, 3], "o": {"k": "v", "z": null}});
    println!("{}", v["xs"].as_array().unwrap().iter().map(|x| x.as_i64().unwrap() * 2).max().unwrap());
    println!("{:?}", v["o"].as_object().unwrap().iter().map(|(k, v)| format!("{k}={v}")).collect::<Vec<_>>());
    println!("{:?}", v["o"].as_object().map(|o| o.keys().cloned().collect::<Vec<String>>()));
}
fn t4() {
    let m: HashMap<String, Vec<Kind>> = load(r#"{"a":["dev","build"]}"#).unwrap();
    println!("{:?}", m.values().flatten().collect::<Vec<_>>());
    let mut c: BTreeMap<Kind, usize> = BTreeMap::new();
    for k in m.values().flat_map(|v| v.iter()) {
        *c.entry(k.clone()).or_default() += 1;
    }
    println!("{}", dump(&c));
}
fn t5() {
    let f = std::env::temp_dir().join(format!("msw-{}.json", std::process::id()));
    fs::write(&f, serde_json::to_string_pretty(&cfg()).unwrap()).unwrap();
    let c: Cfg = serde_json::from_str(&fs::read_to_string(&f).unwrap()).unwrap();
    fs::remove_file(&f).unwrap();
    println!("{:?}", c);
    println!("{:?}", c.root.as_deref().and_then(Path::file_name));
}
fn t6() {
    let e = load::<Cfg>("{\"name\": 3}").map(|c| c.name).unwrap_or_else(|e| e.to_string());
    println!("{e}");
    println!("{}", load::<Vec<Dep>>("[{}]").unwrap_err());
    println!("{}", load::<Kind>("\"nope\"").unwrap_err());
}
fn t7() {
    let st = Arc::new(Mutex::new(Vec::<Dep>::new()));
    let hs: Vec<_> = (0..3)
        .map(|i| {
            let st = st.clone();
            std::thread::spawn(move || {
                let d: Dep = serde_json::from_value(json!({"crateName": format!("c{i}"), "ver": [i, 0], "kind": "dev"})).unwrap();
                st.lock().unwrap().push(d);
            })
        })
        .collect();
    for h in hs {
        h.join().unwrap();
    }
    let mut l = st.lock().unwrap().clone();
    l.sort_by(|a, b| a.crate_name.cmp(&b.crate_name));
    println!("{}", dump(&l));
}
fn t8() {
    let v: Value = json!({"n": 5});
    let hs: HashMap<&str, Box<dyn Fn(&Value) -> Value>> =
        HashMap::from([("inc", Box::new(|v: &Value| json!(v["n"].as_i64().unwrap_or(0) + 1)) as Box<dyn Fn(&Value) -> Value>)]);
    println!("{}", hs.get("inc").map(|f| f(&v)).unwrap_or(Value::Null));
    println!("{}", hs.contains_key("dec"));
}
fn t9() {
    let t: Vec<(String, i32)> = load(r#"[["a",1],["b",2]]"#).unwrap();
    let m: HashMap<_, _> = t.into_iter().collect();
    println!("{}", m["b"]);
    let q: VecDeque<i32> = load("[1,2,3]").unwrap();
    println!("{:?} {}", q.iter().rev().collect::<Vec<_>>(), dump(&q));
    let b: Box<Dep> = Box::new(cfg().deps.remove(0));
    println!("{}", dump(&b));
    let r = Rc::new(RefCell::new(cfg()));
    r.borrow_mut().tags.insert("new".into());
    println!("{}", dump(&*r.borrow()));
}
fn t10() {
    let mut v = json!([3, 1, 2]);
    if let Some(a) = v.as_array_mut() {
        a.sort_by_key(|x| x.as_i64());
        a.retain(|x| x != &json!(2));
        a.push(json!({"z": true}));
    }
    println!("{v}");
    v[1] = json!("s");
    println!("{} {}", v, v.as_array().map_or(0, |a| a.len()));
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
    println!("-- 5");
    t5();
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
}
