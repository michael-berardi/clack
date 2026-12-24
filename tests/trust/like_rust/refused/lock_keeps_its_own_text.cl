// CL4005
use std::collections::HashMap; use std::sync::Mutex;
fn main() {
    let names = Mutex::new(HashMap::new());
    {
        let own = Mutex::new(vec![String::from("a")]);
        let g = own.lock().unwrap();
        names.lock().unwrap().entry(g[0].as_str()).or_insert(0);
    }
    println!("{}", names.lock().unwrap().len());
}
