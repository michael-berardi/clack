use serde::{Serialize, Serializer};
use std::cell::RefCell;
use std::collections::{BTreeMap, HashMap, HashSet};
use std::sync::mpsc;
use std::sync::{Arc, Mutex};

// A map, a set or an option of what is no JSON is a map all the same, as long as nobody writes it as JSON.
#[derive(Clone, Copy, PartialEq, Eq, Hash)]
struct Id { n: u64 }
impl Serialize for Id { fn serialize<S: Serializer>(&self, s: S) -> Result<S::Ok, S::Error> { s.serialize_str("k") } }
#[derive(Serialize, Clone, Default)]
struct P { a: i32 }
#[derive(Serialize, Default)]
struct Q { m: BTreeMap<String, Box<P>>, h: HashSet<u8>, r: RefCell<P> }
struct NoJson { t: std::thread::JoinHandle<i32> }

fn main() {
    let (tx, rx) = mpsc::channel::<P>();
    let mut stops: HashMap<Id, mpsc::Sender<P>> = HashMap::new();
    stops.insert(Id { n: 1 }, tx);
    let all: Vec<Arc<Mutex<HashMap<u64, Option<mpsc::Sender<P>>>>>> = vec![Arc::new(Mutex::new(HashMap::new()))];
    let mut shown: HashMap<Id, i32> = HashMap::new();
    shown.insert(Id { n: 1 }, 2);
    println!("{} {} {}", stops.len(), all.len(), serde_json::to_string(&shown).unwrap());
    stops[&Id { n: 1 }].send(P { a: 7 }).unwrap();
    println!("{}", serde_json::to_string(&rx.recv().unwrap()).unwrap());
    let mut b: BTreeMap<String, NoJson> = BTreeMap::new();
    b.insert("x".to_string(), NoJson { t: std::thread::spawn(|| 5) });
    if let Some(n) = b.remove("x") { println!("{}", n.t.join().unwrap()); }
    let mut q = Q::default();
    q.m.insert("k".to_string(), Box::new(P { a: 3 }));
    q.h.insert(4);
    println!("{}", serde_json::to_string(&q).unwrap());
}
