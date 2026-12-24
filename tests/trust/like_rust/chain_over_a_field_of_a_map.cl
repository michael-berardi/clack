use std::collections::HashMap; use std::sync::Arc; use std::path::PathBuf;
#[derive(Clone)] struct Timed { at: i64, model: Option<Arc<str>>, duration_ms: Option<u64> }
#[derive(Clone)] struct Usage { timed: Vec<Timed> }
struct Cached { usage: Usage }
struct Manager { file_cache: HashMap<PathBuf, Cached> }
impl Drop for Manager { fn drop(&mut self) { println!("gone"); } }
fn main() { let path = PathBuf::from("/a"); let mut m = Manager { file_cache: HashMap::new() };
    m.file_cache.insert(path.clone(), Cached { usage: Usage { timed: vec![Timed { at: 1, model: Some("m".into()), duration_ms: Some(4) }, Timed { at: 2, model: None, duration_ms: None }] } });
    let d: Vec<_> = m.file_cache[&path].usage.timed.iter().map(|r| r.duration_ms).collect(); println!("{d:?}");
    let timed = &m.file_cache[&path].usage.timed; println!("{} {}", timed.len(), timed[0].at + timed.iter().filter(|t| t.model.is_some()).count() as i64); }
