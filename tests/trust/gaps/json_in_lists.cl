mod jmap {
    use serde_json::Value;
    fn f(line: &str) -> Option<String> {
        let obj = serde_json::from_str::<Value>(line).ok()?;
        let map = obj.as_object()?;
        let mut extras: Vec<(&String, &Value)> = map
            .iter()
            .filter(|(k, _)| !matches!(k.as_str(), "at" | "level" | "msg"))
            .collect();
        extras.sort_by(|(a, _), (b, _)| a.cmp(b));
        let mut out = String::new();
        for (k, v) in extras { out.push_str(&format!("{k}={v} ")); }
        Some(out)
    }
    pub fn main() { println!("{:?}", f("{\"at\":1,\"z\":[2],\"b\":\"q\"}")); }
}
mod jm6 {
    use serde_json::Value;
    pub fn main() { let v: Value = serde_json::from_str("{\"b\":1}").unwrap(); let map = v.as_object().unwrap(); let e = map.iter().collect::<Vec<_>>(); println!("{}", e.len()); }
}
mod jm9 {
    use std::collections::BTreeMap;
    pub fn main() { let mut m: BTreeMap<String, i64> = BTreeMap::new(); m.insert("b".into(), 1); let map = &m;
      let e: Vec<(&String, &i64)> = map.iter().collect(); println!("{}", e.len()); }
}
mod reserve2 {
    use serde::{Deserialize, Serialize};
    #[derive(Debug, Clone, Serialize, Deserialize, PartialEq)] struct Binding { home: std::path::PathBuf, session: String }
    struct T<'a> { d: &'a Vec<i32>, open: bool }
    struct Row<'a> { v: &'a [i32] }
    impl<'a> Row<'a> { fn get<X: From<i32>>(&self, i: usize) -> Result<X, i32> { Ok(X::from(self.v[i])) } }
    impl<'a> T<'a> { fn row<X, F: FnOnce(&Row<'_>) -> Result<X, i32>>(&self, s: &str, p: [&str; 1], f: F) -> Result<X, i32> { let _ = (s, p); f(&Row { v: self.d }) } fn commit(mut self) -> Result<(), i32> { self.open = false; Ok(()) } }
    impl<'a> Drop for T<'a> { fn drop(&mut self) { println!("tx gone {} {}", self.d.len(), self.open); } }
    fn begin(d: &mut Vec<i32>) -> Result<T<'_>, i32> { Ok(T { d, open: true }) }
    fn cause(s: &str, e: i32) -> String { format!("{s}: {e}") }
    fn reserve(d: &mut Vec<i32>, text: &str, id: &str, b: &Binding) -> Result<Binding, String> {
        let tx = begin(d).map_err(|e| cause("a", e))?;
        let (before, consent): (i64, i64) = tx.row("q", [id], |r| Ok((r.get(0)?, r.get(1)?))).map_err(|e| cause("c", e))?;
        if before != 1 || consent != 2 { return Err("used".into()); }
        let original = serde_json::to_string(b).map_err(|_| "x")?;
        let original = serde_json::from_str(&original).map_err(|_| "parse")?;
        tx.commit().map_err(|e| cause("d", e))?;
        Ok(original)
    }
    pub fn main() { let b = Binding { home: "/x".into(), session: "s".into() }; println!("{:?}", reserve(&mut vec![1, 2], "1", "i", &b)); println!("{:?}", reserve(&mut vec![1, 3], "1", "i", &b)); }
}
mod f7 {
    use std::io::Write; use std::path::Path;
    struct Tp { path: std::path::PathBuf, armed: bool }
    impl Drop for Tp { fn drop(&mut self) { println!("gone {}", self.armed); } }
    struct Nt { path: Tp, file: Vec<u8> }
    impl Nt { fn new_in<P: AsRef<Path>>(d: P) -> std::io::Result<Nt> { Ok(Nt { path: Tp { path: d.as_ref().join("f"), armed: true }, file: vec![] }) } fn path(&self) -> &Path { &self.path.path } }
    impl Write for Nt { fn write(&mut self, b: &[u8]) -> std::io::Result<usize> { self.file.write(b) } fn flush(&mut self) -> std::io::Result<()> { Ok(()) } }
    fn control(home: &Path, a: &[&str]) -> Result<String, String> { Ok(format!("{} {}", home.display(), a.join(" "))) }
    fn apply(t: &str) -> Result<(), String> { println!("{t}"); Ok(()) }
    fn go(home: &Path, key: &str) -> Result<(), String> {
        let entry = key.to_string();
        let mut file = Nt::new_in(home).map_err(|_| "CREATE")?;
        file.write_all(
            serde_json::to_string(&serde_json::json!([entry])).map_err(|_| "RULE")?.as_bytes(),
        ).map_err(|_| "WRITE")?;
        let text = control(home, &["apply", "--json", file.path().to_str().ok_or("PATH")?])?;
        apply(&text)
    }
    pub fn main() { println!("{:?} {:?}", go(Path::new("/a"), "k"), go(Path::new("/a"), "j")); }
}
mod serde_paths {
    use serde::Serialize;
    use serde_json::value::Value;
    use serde_json::ser::{to_string, to_vec};
    #[derive(Serialize)] struct Row { a: i32 }
    fn additional(row: &impl Serialize) -> serde_json::Value { serde_json::value::to_value(row).unwrap_or(serde_json::Value::Null) }
    pub fn main() {
        println!("{} {}", additional(&Row { a: 3 }), additional(&vec![1, 2]));
        let v: Value = serde_json::de::from_str("{\"b\":[1]}").unwrap(); println!("{} {}", to_string(&v).unwrap(), to_vec(&v).unwrap().len());
        let mut m = serde_json::map::Map::new(); m.insert("k".to_string(), Value::Null); println!("{}", Value::Object(m));
    }
}
fn main() { jmap::main(); jm6::main(); jm9::main(); reserve2::main(); f7::main(); serde_paths::main(); }
