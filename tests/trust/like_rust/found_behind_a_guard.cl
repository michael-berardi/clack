use std::sync::Mutex; struct H { id: u8, at: u8 }
fn main() { let m = Mutex::new(vec![H { id: 1, at: 1 }, H { id: 2, at: 2 }]); m.lock().unwrap_or_else(|p| p.into_inner()).iter_mut().find(|h| h.id == 2).unwrap().at = 7; let g = m.lock().unwrap(); println!("{} {}", g[0].at, g[1].at); }
