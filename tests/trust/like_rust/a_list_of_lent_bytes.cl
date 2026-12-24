struct F; impl F { fn lineage(&self, p: &[(&str, &[u8], Option<&str>)]) { for (n, b, o) in p { println!("{n} {} {o:?}", b.len()); } } }
fn main() { let names: &[&str] = &["a", "b"]; let olds: Vec<_> = names.iter().map(|n| (*n, format!("{n}{n}!").into_bytes())).collect();
    let priors: Vec<_> = olds.iter().map(|(name, old)| (*name, old.as_slice(), None)).collect(); F.lineage(&priors);
    let some: Vec<_> = olds.iter().map(|(name, old)| (*name, &old[1..], Some("s"))).collect(); F.lineage(&some); }
