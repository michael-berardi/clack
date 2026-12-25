use std::time::{Duration, SystemTime, UNIX_EPOCH};
fn main() {
    let t = UNIX_EPOCH + Duration::new(1700000000, 5);
    let s = serde_json::to_string(&t).unwrap(); println!("{s}");
    let b: SystemTime = serde_json::from_str(&s).unwrap(); println!("{}", b == t);
    println!("{:?}", serde_json::to_string(&(UNIX_EPOCH - Duration::from_secs(1))).map_err(|e| e.to_string()));
    println!("{:?}", serde_json::from_str::<SystemTime>("{\"secs_since_epoch\":1,\"nanos_since_epoch\":2500000000}").map(|t| t.duration_since(UNIX_EPOCH).unwrap()).map_err(|e| e.to_string()));
    println!("{}", serde_json::from_str::<SystemTime>("{\"secs_since_epoch\":18446744073709551615,\"nanos_since_epoch\":0}").is_err());
}
