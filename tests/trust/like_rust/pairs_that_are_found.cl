#[derive(Clone, Debug)] struct M { id: String }
fn add(ms: &mut Vec<(M, bool)>, ext: Vec<M>) { for m in ext { if let Some((e, b)) = ms.iter_mut().find(|(x, _)| x.id == m.id) { if !*b { *e = m; } } else { ms.push((m, false)); } } }
fn main() {
    let mut v = vec![(M { id: "a".into() }, false), (M { id: "c".into() }, true)];
    add(&mut v, vec![M { id: "a".into() }, M { id: "b".into() }, M { id: "c".into() }]); println!("{:?}", v);
    let names: Vec<(String, i32)> = vec![("a".into(), 1), ("b".into(), 2)];
    println!("{:?}", names.iter().find(|(n, _)| n == "b").map(|(n, i)| (n.clone(), i + 1)));
    println!("{:?}", names.iter().filter(|(_, i)| *i > 1).map(|(n, _)| n.as_str()).collect::<Vec<_>>());
    let kept: Vec<String> = names.clone().into_iter().filter(|(n, _)| n != "a").map(|(n, _)| n).collect(); println!("{kept:?}");
    let mut names = names; names.retain(|(n, i)| n != "a" || *i > 5); println!("{names:?}");
    if let Some((_, c)) = names.iter_mut().find(|(n, _)| n == "b") { *c += 5; } println!("{names:?} {:?}", names.iter().position(|(n, _)| n == "b"));
    println!("{:?}", names.into_iter().find(|(_, i)| *i == 7));
}
