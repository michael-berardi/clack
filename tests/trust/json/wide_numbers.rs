use serde::{Serialize, Deserialize};
#[derive(Serialize, Deserialize, Debug, PartialEq, Clone)]
struct P { a: u128, b: i128, c: Option<u128>, v: Vec<i128> }
fn u(s: &str) { let r: Result<u128, serde_json::Error> = serde_json::from_str(s); println!("u {} {:?}", s, r.map_err(|e| e.to_string())); }
fn i(s: &str) { let r: Result<i128, serde_json::Error> = serde_json::from_str(s); println!("i {} {:?}", s, r.map_err(|e| e.to_string())); }
fn main() {
    for s in ["7", "0", " 12 ", "18446744073709551616", "340282366920938463463374607431768211455", "340282366920938463463374607431768211456", "-1", "-0", "01", "7.5", "1e3", "\"7\"", "null", "", "x", "[1]"] { u(s); }
    for s in ["7", "-7", "-9223372036854775809", "170141183460469231731687303715884105727", "170141183460469231731687303715884105728", "-170141183460469231731687303715884105728", "-170141183460469231731687303715884105729", "-", "-x", "-0", "true"] { i(s); }
    println!("{}", serde_json::to_string(&u128::MAX).unwrap()); println!("{}", serde_json::to_string(&i128::MIN).unwrap()); println!("{}", serde_json::to_string(&5u128).unwrap());
    let p = P { a: u128::MAX, b: i128::MIN, c: Some(1 << 70), v: vec![-1, i128::MAX] };
    let t = serde_json::to_string(&p).unwrap(); println!("{}", t); let q: P = serde_json::from_str(&t).unwrap(); println!("{}", q == p);
    println!("{:?}", serde_json::from_str::<P>("{\"a\":1,\"b\":\"x\"}").map_err(|e| e.to_string()));
    println!("{:?}", serde_json::to_value(7u128).map_err(|e| e.to_string())); println!("{:?}", serde_json::to_value(u128::MAX).map_err(|e| e.to_string()));
    println!("{:?}", serde_json::from_value::<u128>(serde_json::json!(9)).map_err(|e| e.to_string())); println!("{:?}", serde_json::from_value::<i128>(serde_json::json!(-9)).map_err(|e| e.to_string()));
}
