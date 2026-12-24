// CL3003
use serde::Serializer;
fn main() { let w = JsonWriter__ { at: 5 }; let r = w.serialize_i64(3); println!("{}", r.is_ok()); }
