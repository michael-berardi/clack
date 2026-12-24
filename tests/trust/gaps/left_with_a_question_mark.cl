mod g1 {
    struct Nt { p: String, f: Vec<u8> }
    impl Drop for Nt { fn drop(&mut self) { println!("gone"); } }
    impl Nt { fn path(&self) -> &str { &self.p } }
    impl std::io::Write for Nt { fn write(&mut self, b: &[u8]) -> std::io::Result<usize> { self.f.write(b) } fn flush(&mut self) -> std::io::Result<()> { Ok(()) } }
    fn mk() -> Result<Nt, i32> { Ok(Nt { p: "p".into(), f: vec![] }) }
    fn s(k: &str) -> Result<String, i32> { Ok(k.to_string()) }
    use std::io::Write;
    fn go() -> Result<(), String> { let mut file = mk().map_err(|_| "C")?; file.write_all(s("k").map_err(|_| "R")?.as_bytes()).map_err(|_| "W")?; println!("{}", file.path()); Ok(()) }
    pub fn main() { println!("{:?}", go()); }
}
mod g4 {
    struct Nt { p: String, f: Vec<u8> }
    impl Drop for Nt { fn drop(&mut self) { println!("gone"); } }
    impl Nt { fn path(&self) -> &str { &self.p } }
    impl std::io::Write for Nt { fn write(&mut self, b: &[u8]) -> std::io::Result<usize> { self.f.write(b) } fn flush(&mut self) -> std::io::Result<()> { Ok(()) } }
    fn mk() -> Result<Nt, i32> { Ok(Nt { p: "p".into(), f: vec![] }) }
    fn s(k: &str) -> Result<String, i32> { Ok(k.to_string()) }
    use std::io::Write;
    fn go() -> Result<(), String> { let mut file = mk().map_err(|_| "C")?; let r = file.write_all(s("k").map_err(|_| "R")?.as_bytes()); r.map_err(|_| "W")?; println!("{}", file.path()); Ok(()) }
    pub fn main() { println!("{:?}", go()); }
}
mod dropc {
    struct F { n: String }
    impl F { fn new() -> Result<F, i32> { Ok(F { n: "x".to_string() }) } fn w(&mut self, b: &[u8]) -> Result<(), i32> { self.n.push_str(std::str::from_utf8(b).unwrap()); Ok(()) } fn p(&self) -> &std::path::Path { std::path::Path::new(&self.n) } }
    impl Drop for F { fn drop(&mut self) { println!("gone {}", self.n); } }
    fn control(a: &[&str]) -> Result<String, String> { Ok(a.join(" ")) }
    fn check(t: &str) -> Result<(), String> { println!("check {t}"); Ok(()) }
    fn f() -> Result<(), String> {
        let mut file = F::new().map_err(|_| "no")?;
        file.w("ab".to_string().as_bytes()).map_err(|_| "bad")?;
        let text = control(&["apply", file.p().to_str().ok_or("path")?])?;
        check(&text)
    }
    struct T<'a> { d: &'a mut Vec<i32> }
    impl<'a> T<'a> { fn put(&self, v: i32) -> Result<usize, String> { Ok(self.d.len() + v as usize) } fn row<T, F: FnOnce(&i32) -> Result<T, String>>(&self, s: &str, p: [&str; 1], f: F) -> Result<T, String> { let _ = (s, p); f(&self.d[0]) } fn commit(self) -> Result<(), String> { self.d.push(9); Ok(()) } }
    impl<'a> Drop for T<'a> { fn drop(&mut self) { println!("tx gone {}", self.d.len()); } }
    fn begin(d: &mut Vec<i32>) -> Result<T<'_>, i32> { Ok(T { d }) }
    fn cause(s: &str, e: String) -> String { format!("{s}: {e}") }
    fn reserve(d: &mut Vec<i32>, text: &str, id: &str) -> Result<i32, String> {
        let tx = begin(d).map_err(|e| cause("a", e.to_string()))?;
        tx.put(3).map_err(|e| cause("b", e))?;
        let (before, consent, original): (String, bool, String) = tx.row("q", [id], |r| Ok((r.to_string(), *r > 0, "7".to_string()))).map_err(|e| cause("c", e))?;
        if before != text || !consent { return Err("used".into()); }
        let original = original.parse::<i32>().map_err(|_| "parse")?;
        tx.commit().map_err(|e| cause("d", e))?;
        Ok(original)
    }
    pub fn main() { println!("{:?}", f()); let mut v = vec![1]; println!("{:?}", reserve(&mut v, "1", "i")); println!("{:?}", reserve(&mut v, "2", "i")); println!("{v:?}"); }
}
mod borrowed_drop {
    struct F(String); impl Drop for F { fn drop(&mut self) { println!("drop {}", self.0); } } impl F { fn name(&self) -> &str { &self.0 } }
    struct S { f: Option<F>, bad: Option<String> }
    impl S { fn receipt(&self) -> String { if let Some(e) = &self.bad { return e.clone(); } let Some(f) = &self.f else { return "none".into() }; f.name().to_string() } }
    fn mk(n: &str) -> Result<(F, String), String> { Ok((F(n.to_string()), n.to_uppercase())) }
    pub fn main() {
        let s = S { f: Some(F("a".into())), bad: None }; println!("{}", s.receipt());
        let plan = vec!["x".to_string(), "y".to_string()]; let mut fresh: Vec<(&String, F, String, String)> = Vec::new();
        let r = (|| -> Result<(), String> { for rel in &plan { let (from, name) = mk("from")?; let (parent, dest) = mk(rel)?; let temp = format!("t{rel}");
            fresh.push((rel, parent, dest, temp)); let (_, parent, _, temp) = fresh.last().unwrap(); println!("{} {} {} {}", from.name(), name, parent.name(), temp); }
            let mut ordered: Vec<_> = fresh.iter().filter(|(rel, ..)| *rel != "x").collect(); ordered.extend(fresh.iter().filter(|(rel, ..)| *rel == "x"));
            for (_, parent, dest, temp) in ordered { println!("{} {dest} {temp}", parent.name()); } Ok(()) })();
        println!("{r:?} {}", fresh.len());
    }
}
mod split_first {
    fn glob(pattern: &[u8], text: &[u8]) -> bool {
        let Some((&first, rest)) = pattern.split_first() else { return text.is_empty(); };
        let at = match first { b'(' => Some(0), b'?' | b'*' if rest.first() == Some(&b'(') => Some(1), _ => None };
        if at.is_some() { return false; }
        match first {
            b'*' => (0..=text.len()).any(|skip| glob(rest, &text[skip..])),
            b'?' => !text.is_empty() && glob(rest, &text[1..]),
            byte => text.first() == Some(&byte) && glob(rest, &text[1..]),
        }
    }
    pub fn main() { println!("{} {} {}", glob(b"a*c", b"abbc"), glob(b"a?", b"a"), glob(b"?(", b"a")); }
}
mod clone_from {
    #[derive(Clone, Debug, Default, PartialEq)] struct Counts { a: u64, model: Option<String> }
    struct S { usage: Counts, generation: u32 }
    impl S { fn id(&self, id: Option<String>) -> Option<String> { id.map(|id| format!("{}\0message:{id}", self.generation)) }
      fn set(&mut self, model: Option<String>) { self.usage.model.clone_from(&model); } }
    pub fn main() {
        let c = Counts { a: 1, model: Some("m".into()) };
        let mut model = None; model.clone_from(&c.model); println!("{model:?}");
        let mut u = Counts::default(); u.clone_from(&c); println!("{u:?}");
        let mut s = S { usage: u, generation: 3 }; s.set(Some("k".into())); s.set(None); println!("{:?} {:?}", s.usage, s.id(Some("z".into())));
        let mut t = String::from("a"); t.clone_from(&"b".to_string()); let mut v = vec![1]; v.clone_from(&vec![2, 3]); println!("{t} {v:?}");
    }
}
mod args_vec {
    struct Pv { args: Vec<Vec<u8>>, n: usize }
    fn parse<'a>(segments: &[Vec<&'a [u8]>]) -> Pv {
        let exec = &segments[segments.len() - 1];
        let args = &exec[1..];
        Pv { n: args.len(), args: args.iter().map(|arg| arg.to_vec()).collect() }
    }
    pub fn main() { let p = parse(&[vec![b"a".as_slice(), b"bc".as_slice(), b"d".as_slice()]]); println!("{:?} {}", p.args, p.n); }
}
mod ranges_lent {
    fn first_group(pattern: &str) -> Option<(&str, Vec<&str>, &str)> {
        let (mut start, mut alternatives) = (1usize, Vec::new());
        for (i, b) in pattern.bytes().enumerate() {
            if b == b',' { alternatives.push(&pattern[start..i]); start = i + 1; }
            if b == b'}' {
                alternatives.push(&pattern[start..i]);
                if alternatives.len() == 1 && alternatives[0].contains("..") { alternatives[0] = "*"; }
                return Some((&pattern[..1], alternatives, &pattern[i + 1..]));
            }
        }
        None
    }
    fn scopes(value: &str) -> Vec<&str> {
        let (mut scopes, mut start) = (Vec::new(), 0);
        for (index, c) in value.char_indices() { if c == ',' { scopes.push(&value[start..index]); start = index + c.len_utf8(); } }
        scopes.push(&value[start..]);
        scopes.retain(|scope| !scope.is_empty());
        scopes
    }
    pub fn main() { println!("{:?} {:?}", first_group("{a,b}c"), first_group("{1..3}")); println!("{:?}", scopes("a,,b,c")); }
}
mod tuple_arms {
    #[derive(Debug)] enum Change { Installed, Updated { from: String }, Unchanged, Held { version: String }, Finished }
    struct P { version: String, change: Change }
    fn cmp(a: &str, b: &str) -> Result<std::cmp::Ordering, String> { Ok(a.cmp(b)) }
    fn go(installed: Option<String>, bundled: &str, held: bool, done: bool) -> Result<P, String> {
        let (version, change) = match installed {
            None => { (bundled.to_string(), Change::Installed) }
            Some(installed) => match cmp(bundled, &installed)? {
                std::cmp::Ordering::Greater if held => { (installed.clone(), Change::Held { version: bundled.to_string() }) }
                std::cmp::Ordering::Greater => { (bundled.to_string(), Change::Updated { from: installed.clone() }) }
                _ => (installed.clone(), if done { Change::Finished } else { Change::Unchanged }),
            },
        };
        Ok(P { version, change })
    }
    pub fn main() { for (i, b, h, d) in [(None, "2", false, false), (Some("1"), "2", true, false), (Some("1"), "2", false, false), (Some("2"), "2", false, true), (Some("2"), "2", false, false)] {
        let p = go(i.map(str::to_string), b, h, d).unwrap(); println!("{} {:?}", p.version, p.change); } }
}
fn main() { g1::main(); g4::main(); dropc::main(); borrowed_drop::main(); split_first::main(); clone_from::main(); args_vec::main(); ranges_lent::main(); tuple_arms::main(); }
