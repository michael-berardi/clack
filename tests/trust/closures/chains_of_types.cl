use serde_json::{json, Value};
#[derive(Debug, Clone, PartialEq)]
struct P { name: String, age: i64 }
#[derive(Debug)]
enum E { Bad(String), Num(i64) }
impl From<String> for E { fn from(s: String) -> E { E::Bad(s) } }
fn num(s: &str) -> Result<i64, String> { s.parse::<i64>().map_err(|e| e.to_string()) }
fn all(v: &[&str]) -> Result<Vec<i64>, String> { v.iter().map(|s| num(s)).collect::<Result<Vec<_>, _>>() }
fn all2(v: &[String]) -> Result<Vec<i64>, E> { v.iter().map(|s| s.parse::<i64>().map_err(|e| E::Bad(e.to_string()))).collect() }
fn conv(s: &str) -> Result<i64, E> { let n = num(s)?; if n > 100 { return Err(E::Num(n)); } Ok(n) }
struct Up { n: i64, to: i64 }
impl Iterator for Up { type Item = i64; fn next(&mut self) -> Option<i64> { if self.n >= self.to { None } else { self.n += 1; Some(self.n) } } }
fn main() {
    let v = json!({"a": "x", "n": 5, "l": [{"id": 1}, {"id": 2}]});
    println!("{:?}", v.get("a").and_then(Value::as_str));
    println!("{:?}", v.get("n").and_then(Value::as_i64).map(|n| n * 2));
    println!("{}", v.get("zz").and_then(|x| x.as_str()).unwrap_or("none"));
    println!("{}", v.get("a").and_then(Value::as_str).map(String::from).unwrap_or_default());
    let s: Option<String> = v.get("a").and_then(|v| v.as_str()).map(Into::into); println!("{:?}", s);
    let ids: Vec<i64> = v["l"].as_array().unwrap().iter().filter_map(|x| x.get("id").and_then(Value::as_i64)).collect(); println!("{:?}", ids);
    println!("{:?} {:?}", all(&["1", "2"]), all(&["1", "z"]));
    println!("{:?}", all2(&["4".to_string()])); println!("{:?}", all2(&["q".to_string()]));
    println!("{:?} {:?} {:?}", conv("7"), conv("700"), conv("r"));
    let ps = vec![P { name: "b".into(), age: 3 }, P { name: "a".into(), age: 9 }];
    let mut by: Vec<P> = ps.iter().filter(|p| p.age > 1).cloned().collect(); by.sort_by(|a, b| a.name.cmp(&b.name)); println!("{:?}", by);
    let names = ps.iter().map(|p| p.name.clone()).collect::<Vec<_>>(); println!("{}", names.join(","));
    let old = ps.iter().max_by_key(|p| p.age).map(|p| p.name.as_str()); println!("{:?}", old);
    println!("{:?}", Up { n: 0, to: 6 }.filter(|n| n % 2 == 0).map(|n| n * n).collect::<Vec<i64>>());
    let k = 3; let t: i64 = Up { n: 0, to: 4 }.map(|n| n * k).sum(); println!("{}", t);
    println!("{:?}", Up { n: 0, to: 9 }.zip(Up { n: 3, to: 6 }).map(|(a, b)| a * b).collect::<Vec<_>>());
    let strs: Vec<String> = ["a", "b"].iter().map(|s| s.to_string()).collect(); println!("{:?}", strs);
    let w: Vec<String> = vec!["x", "y"].into_iter().map(String::from).collect(); println!("{:?}", w);
    let got = Up { n: 0, to: 5 }.find(|n| *n == 3); println!("{:?}", got);
    let mut c = 0; Up { n: 0, to: 5 }.for_each(|n| c += n); println!("{}", c);
    println!("{:?}", Up { n: 0, to: 5 }.position(|n| n == 4));
    println!("{:?}", Up { n: 0, to: 5 }.enumerate().filter_map(|(i, n)| if i % 2 == 0 { Some(n) } else { None }).collect::<Vec<_>>());
}
