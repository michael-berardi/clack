use std::sync::Mutex;
fn main() { let m = Mutex::new(vec![1]);
    if m.lock().unwrap().iter().any(|x| *x == 1) { println!("{}", m.try_lock().is_ok()); }
    let b = m.lock().unwrap().iter().any(|x| *x == 1); println!("{} {}", b, m.try_lock().is_ok());
    while m.lock().unwrap().iter().any(|x| *x == 1) { println!("{}", m.try_lock().is_ok()); break; }
    match m.lock().unwrap().iter().any(|x| *x == 1) { true => println!("{}", m.try_lock().is_ok()), _ => {} }
    m.lock().unwrap().iter().any(|x| *x == 1); println!("{}", m.try_lock().is_ok());
    if m.lock().unwrap().iter().any(|x| *x == 1) && m.lock().unwrap().iter().all(|x| *x == 1) { m.lock().unwrap().push(1); } else if m.lock().unwrap().iter().any(|x| *x == 2) { m.lock().unwrap().clear(); }
    println!("{}", m.lock().unwrap().len());
}
