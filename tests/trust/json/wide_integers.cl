//! u128 and i128 in JSON, and types with the names of C's own.
use serde::{Deserialize, Serialize};

#[derive(Serialize, Deserialize, Debug, PartialEq)]
struct Wide { at: u128, by: i128 }

#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug)]
struct rlimit { cur: u64 }
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug)]
enum idtype_t { A, B(i64) }

fn show(text: &str) {
    match serde_json::from_str::<Wide>(text) {
        Ok(w) => println!("{} {} {}", w.at, w.by, serde_json::to_string(&w).unwrap()),
        Err(e) => println!("{}", e),
    }
}

fn main() {
    show("{\"at\": 5, \"by\": -6}");
    show("{\"at\": 340282366920938463463374607431768211455, \"by\": -170141183460469231731687303715884105728}");
    show("{\"at\": 340282366920938463463374607431768211456, \"by\": 0}");
    show("{\"at\": 1, \"by\": 170141183460469231731687303715884105728}");
    show("{\"at\": 18446744073709551616, \"by\": 170141183460469231731687303715884105727}");
    show("{\"at\": -1, \"by\": 0}");
    show("{\"at\": 01, \"by\": 0}");
    show("{\"at\": \"1\", \"by\": 0}");
    show("{\"at\": 1.5, \"by\": 0}");
    println!("{:?}", serde_json::from_value::<Wide>(serde_json::json!({"at": 7, "by": -8})).unwrap());
    println!("{}", serde_json::from_value::<Wide>(serde_json::json!({"at": -7, "by": -8})).unwrap_err());
    println!("{:?} {:?} {:?}", rlimit { cur: 1 }, idtype_t::A, idtype_t::B(2));
}
