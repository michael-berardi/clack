mod ch1 {
    use std::collections::HashSet;
    pub fn main() { let p = vec!["ab".to_string()]; let q: HashSet<&str> = p.iter().map(|p| p.as_str()).collect(); let r: HashSet<i64> = [7].into_iter().collect();
      let v: Vec<&str> = p.iter().map(String::as_str).chain(q.iter().copied()).collect(); println!("{v:?}");
      for a in vec![1i64].iter().copied().chain(r.iter().copied()) { println!("{}", a + 1); } }
}
mod ch2 {
    use std::collections::HashSet;
    pub fn main() { let p = vec!["ab".to_string()]; let q: HashSet<&str> = p.iter().map(|p| p.as_str()).collect();
      for a in q.iter().copied().chain(p.iter().map(String::as_str)) { println!("{}", a.len()); } }
}
mod ch3 {
    use std::collections::HashSet;
    pub fn main() { let p = vec!["ab".to_string()]; let q: HashSet<String> = p.iter().map(|p| p.clone()).collect();
      for a in p.iter().chain(q.iter()) { println!("{}", a.len()); }
      for a in p.iter().map(|x| x.as_str()).chain(q.iter().map(|x| x.as_str())) { println!("{}", a.len()); } }
}
mod ch4 {
    use std::collections::HashSet;
    pub fn main() { let p = vec!["ab".to_string()]; let q: HashSet<String> = p.iter().map(|p| p.clone()).collect();
      p.iter().chain(q.iter()).for_each(|a| println!("{}", a.len())); 
      println!("{}", p.iter().chain(q.iter()).map(|a| a.len()).sum::<usize>());
      println!("{}", p.iter().chain(&q).count()); }
}
mod ch6 {
    use std::collections::{HashSet, BTreeMap, BTreeSet, VecDeque};
    struct Up(i32); impl Iterator for Up { type Item = i32; fn next(&mut self) -> Option<i32> { self.0 += 1; Some(self.0) } }
    pub fn main() { let p = vec![1, 2]; let q: BTreeSet<i32> = [5, 4].into_iter().collect(); let d: VecDeque<i32> = [8].into_iter().collect();
      println!("{:?}", p.iter().zip(q.iter()).collect::<Vec<_>>()); println!("{:?}", p.iter().zip(&q).map(|(a, b)| a * b).collect::<Vec<_>>());
      println!("{:?}", p.iter().chain(&q).collect::<Vec<_>>()); println!("{:?}", p.iter().copied().chain(q.iter().map(|x| x * 2)).filter(|x| x % 2 == 0).collect::<Vec<i32>>());
      println!("{:?}", p.iter().copied().chain(Up(6)).take(5).collect::<Vec<i32>>()); println!("{:?}", p.iter().chain(d.iter()).max());
      let mut m = BTreeMap::new(); m.insert("a", 1); println!("{:?}", vec![("z", 0)].into_iter().chain(m).collect::<Vec<_>>());
      for (i, s) in ["x".to_string()].iter().chain(["y".to_string()].iter().collect::<HashSet<_>>()).enumerate() { println!("{i} {s}"); } }
}
mod anc {
    use std::path::{Path, PathBuf}; use std::collections::HashSet;
    pub fn main() { let pending = vec![PathBuf::from("/a/b")]; let q: HashSet<&Path> = pending.iter().map(|p| p.as_path()).collect();
      for path in pending.iter().map(PathBuf::as_path).chain(q.iter().copied()) { for a in path.ancestors() { print!("{} ", a.display()); } } println!(); }
}
mod src105 {
    use std::collections::{HashMap, HashSet, BTreeMap}; use std::path::{Path, PathBuf};
    struct Tag { job: String, watch: Vec<PathBuf> }
    struct Cache { index: Option<i32>, owners: HashMap<String, Tag> }
    fn go(live: &[(PathBuf, String)], cache: &mut Cache, pending: Vec<PathBuf>) -> Vec<String> {
        let live_owners: HashSet<_> = live.iter().map(|(path, _)| path.as_path()).collect();
        let mut touched: HashSet<&str> = HashSet::new();
        let mut watchers: HashMap<&Path, Vec<&str>> = HashMap::new();
        for (owner, tag) in cache.owners.iter().filter(|(owner, _)| !live_owners.contains(Path::new(owner.as_str()))) {
            watchers.entry(Path::new(owner.as_str())).or_default().push(owner);
            for directory in &tag.watch { watchers.entry(directory.as_path()).or_default().push(owner); }
        }
        let live_keys: HashSet<&Path> = live
            .iter()
            .filter_map(|(path, _)| cache.owners.get(path.to_string_lossy().as_ref()).map(|tag| (path, tag)))
            .flat_map(|(path, tag)| std::iter::once(path.as_path()).chain(tag.watch.iter().map(PathBuf::as_path)))
            .collect();
        for path in pending.iter().map(PathBuf::as_path).chain(live_keys.iter().copied()) {
            for ancestor in path.ancestors() { if let Some(owners) = watchers.get(ancestor) { touched.extend(owners.iter().copied()); } }
        }
        let mut v: Vec<String> = touched.iter().map(|s| s.to_string()).collect(); v.sort(); v
    }
    pub fn main() { let live = vec![(PathBuf::from("/a/b"), "j".to_string()), (PathBuf::from("/q"), "k".to_string())]; let mut owners = HashMap::new(); owners.insert("/a/b".to_string(), Tag { job: "j".into(), watch: vec![PathBuf::from("/w")] }); owners.insert("/p".to_string(), Tag { job: "x".into(), watch: vec![PathBuf::from("/a")] });
      println!("{:?}", go(&live, &mut Cache { index: None, owners }, vec![PathBuf::from("/p/x")])); }
}
mod chain_read {
    use std::io::Read; use std::future::Future;
    async fn w(x: i32) -> i32 { x }
    fn starts(v: &[usize]) -> Vec<usize> { let s = std::iter::once(0).chain(v.iter().map(|i| i + 1)); let mut o = Vec::new(); for a in s { o.push(a); } o }
    pub fn main() { println!("{:?}", starts(&[1, 2])); let mut t = String::new(); let mut r = (&b"ab"[..]).chain(&b"cd"[..]); r.read_to_string(&mut t).unwrap(); println!("{t}"); let _ = w(1); }
}
mod iter_eq {
    pub fn main() {
        let tags = [String::from("a"), String::from("b")];
        let fields = vec!["x", "a", "b"];
        println!("{}", tags.iter().map(String::as_str).ne(fields[1..3].iter().copied()));
        let stack: Vec<(usize, String)> = vec![(0, "a".into()), (2, "b".into())];
        let path: &[&str] = &["a", "b"];
        println!("{}", stack.iter().map(|(_, key)| key.as_str()).eq(path.iter().copied()));
        println!("{}", stack.iter().map(|(_, key)| key.as_str()).eq(fields.iter().copied()));
        println!("{}", [1, 2].iter().eq([1, 2, 3].iter()));
    }
}
mod extend_chain {
    use std::{fs, path::PathBuf};
    pub fn main() {
        let d = std::env::temp_dir().join(format!("cgenb-{}", std::process::id())); fs::create_dir_all(&d).unwrap();
        for n in ["a.jsonl", "b.txt", "c.jsonl"] { fs::write(d.join(n), "xy").unwrap(); }
        let mut files: Vec<(u64, PathBuf, fs::Metadata)> = Vec::new();
        for root in [d.clone()] {
            let entries = match fs::read_dir(&root) { Ok(e) => e, Err(e) if e.kind() == std::io::ErrorKind::NotFound => continue, Err(e) => panic!("{e}") };
            files.extend(entries.filter_map(|entry| entry.ok()).map(|entry| entry.path())
                .filter(|path| path.extension().is_some_and(|ext| ext == "jsonl"))
                .filter_map(|path| { let meta = fs::symlink_metadata(&path).ok()?;
                    meta.is_file().then(|| { let modified = meta.modified().ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map_or(0, |d| d.as_millis() as u64); (modified, path, meta) }) }));
        }
        files.sort_by(|a, b| a.1.cmp(&b.1));
        println!("{:?}", files.iter().map(|(m, p, x)| (*m > 0, p.file_name().unwrap().to_string_lossy().into_owned(), x.len())).collect::<Vec<_>>());
        fs::remove_dir_all(&d).unwrap();
    }
}
mod spans2 {
    fn spans(scope: &str) -> Vec<&str> {
        let separators: Vec<usize> = scope.match_indices(['/', ':']).map(|(index, _)| index).collect();
        let starts = std::iter::once(0).chain(separators.iter().map(|index| index + 1));
        let mut spans = Vec::new();
        for start in starts {
            spans.push(&scope[start..]);
            spans.extend(separators.iter().filter(|&&end| end >= start).map(|&end| &scope[start..end]));
        }
        spans
    }
    pub fn main() { println!("{:?}", spans("a/bc:d")); }
}
fn main() { ch1::main(); ch2::main(); ch3::main(); ch4::main(); ch6::main(); anc::main(); src105::main(); chain_read::main(); iter_eq::main(); extend_chain::main(); spans2::main(); }
