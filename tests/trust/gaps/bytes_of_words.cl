mod tv {
    struct Q; impl Q { fn to_vec(self) -> Vec<u8> { vec![1] } fn len(&self) -> i32 { 3 } }
    struct S { a: Vec<Vec<u8>> }
    fn f(args: &[&[u8]]) -> S { S { a: args.iter().map(|arg| arg.to_vec()).collect() } }
    pub fn main() { let x: Vec<&[u8]> = vec![b"ab", b"c"]; println!("{:?} {:?}", f(&x).a, Q.to_vec()); let v: Vec<Vec<u8>> = x.iter().map(|w| w.to_vec()).collect(); println!("{v:?} {}", Q.len()); println!("{:?}", x.iter().map(|w| w.len()).sum::<usize>()); }
}
mod bytesw {
    use std::os::unix::ffi::OsStrExt; use std::path::Path;
    struct P { args: Vec<Vec<u8>>, ids: Vec<usize> }
    #[derive(Debug, PartialEq, Clone)] enum Sw { Word(Vec<u8>), Operator(&'static str) }
    fn run(segs: &[&[Sw]], session: &str) -> Result<P, &'static str> {
        const UNREAD: &str = "no";
        let exec: Vec<&[u8]> = segs[0].iter().map(|w| match w { Sw::Word(b) => Ok(b.as_slice()), Sw::Operator(_) => Err(UNREAD) }).collect::<Result<_, _>>()?;
        let mut at = 0; let mut assigned: Vec<(&[u8], &[u8])> = Vec::new();
        while let Some(word) = exec.get(at) {
            if *word == b"-u" { at += 2; }
            else if let Some(equals) = word.iter().position(|byte| *byte == b'=') { let (name, value) = (&word[..equals], &word[equals + 1..]); if assigned.iter().any(|(seen, _)| *seen == name) { return Err(UNREAD); } assigned.push((name, value)); at += 1; }
            else { break; }
        }
        let launcher = Path::new(std::ffi::OsStr::from_bytes(exec.get(at).ok_or(UNREAD)?));
        if exec.get(at + 1) != Some(&b"--child".as_slice()) || exec.len() < at + 3 { return Err(UNREAD); }
        if launcher.file_name() != Some(std::ffi::OsStr::new("safe")) { return Err("launcher"); }
        let value = |name: &str| assigned.iter().find(|(seen, _)| *seen == name.as_bytes()).map(|(_, value)| *value);
        if value("S") != Some(session.as_bytes()) { return Err("session"); }
        let args = &exec[at + 2..];
        let mut ids = Vec::new();
        let pi = |name: &[u8]| matches!(name, b"pi" | b"steak-pi");
        if pi(args[0].rsplit(|byte| *byte == b'/').next().unwrap_or_default()) && args.ends_with(&[b"--tui-mode".as_slice(), b"regular".as_slice()]) { ids.push(args[..args.len() - 2].len()); }
        ids.push(args.len());
        Ok(P { ids, args: args.iter().map(|arg| arg.to_vec()).collect() })
    }
    pub fn main() { let w = |s: &str| Sw::Word(s.as_bytes().to_vec()); let v = vec![w("-u"), w("X"), w("S=main"), w("/x/safe"), w("--child"), w("/bin/pi"), w("--tui-mode"), w("regular")];
      let p = run(&[v.as_slice()], "main").unwrap(); println!("{:?} {:?}", p.args, p.ids); println!("{:?}", run(&[v.as_slice()], "b").map(|p| p.ids)); }
}
mod lits {
    #[derive(Debug, PartialEq)] enum W { Word(Vec<u8>), Op(&'static str) }
    fn id(h: &str, args: &[&[u8]]) -> String { format!("{h}{}", args.len()) }
    fn pre(tmux: &[u8]) -> Vec<Vec<W>> {
        let preamble = |option: &'static str, setting: &'static str| -> Vec<W> {
            let word = |bytes: &[u8]| W::Word(bytes.to_vec());
            vec![word(b"/usr"), word(tmux), word(option.as_bytes()), word(setting.as_bytes()), W::Op("||")]
        };
        vec![preamble("a", "on"), preamble("b", "off")]
    }
    pub fn main() {
        let whole: Vec<Vec<u8>> = vec![b"bin/pi".to_vec(), b"--tui-mode".to_vec(), b"regular".to_vec()];
        let exec: Vec<&[u8]> = whole.iter().map(|w| w.as_slice()).collect();
        let args = &exec[0..];
        let mut ids = Vec::new();
        let pi = |name: &[u8]| matches!(name, b"pi" | b"steak-pi");
        if pi(args[0].rsplit(|byte| *byte == b'/').next().unwrap_or_default()) && args.ends_with(&[b"--tui-mode".as_slice(), b"regular".as_slice()]) { ids.push(id("x", &args[..args.len() - 2])); }
        ids.push(id("y", args));
        let all: Vec<Vec<u8>> = args.iter().map(|arg| arg.to_vec()).collect();
        println!("{ids:?} {all:?} {:?}", pre(b"t"));
    }
}
fn main() { tv::main(); bytesw::main(); lits::main(); }
