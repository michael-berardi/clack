use std::collections::{BTreeSet, HashMap, HashSet};
use std::path::{Path, PathBuf};
#[derive(PartialEq, Debug, Clone, Eq, Hash)]
struct At { dir: PathBuf, n: i64 }
#[derive(PartialEq, Clone)]
enum E { None, One(PathBuf, i64), Two { all: Vec<PathBuf>, s: String }, In(At) }
#[derive(PartialEq)] struct Out { e: Option<E>, at: Vec<At> }
fn main() {
    let a = PathBuf::from("/h/x/"); let b = Path::new("/h/./x");
    let one: Option<PathBuf> = Some(a.clone());
    println!("{} {} {}", a == b, a.as_path() == b, &a == &b.to_path_buf());
    println!("{} {}", one.as_deref() != Some(b), one == Some(b.to_path_buf()));
    println!("{}", (a.clone(), 1) == (b.to_path_buf(), 1));
    println!("{} {}", vec![a.clone()] == vec![b.to_path_buf()], vec![a.clone()].contains(&b.to_path_buf()));
    println!("{}", At { dir: a.clone(), n: 1 } == At { dir: b.into(), n: 1 });
    let set: HashSet<PathBuf> = [a.clone(), b.to_path_buf()].into_iter().collect();
    println!("{} {}", set.len(), set.contains(Path::new("/h//x")));
    let tree: BTreeSet<PathBuf> = [a.clone(), b.to_path_buf(), PathBuf::from("/h/x-y"), PathBuf::from("/h/x/z")].into_iter().collect();
    println!("{} {:?}", tree.len(), tree.iter().nth(1));
    let mut map: HashMap<PathBuf, i64> = HashMap::new(); *map.entry(a.clone()).or_insert(0) += 1; *map.entry(b.to_path_buf()).or_insert(0) += 1;
    println!("{:?}", map.values().collect::<Vec<_>>());
    println!("{:?} {:?}", a.cmp(&b.to_path_buf()), Path::new("/a/b").partial_cmp(Path::new("/a.b")));
    let r: Result<PathBuf, i64> = Ok(a.clone()); println!("{}", r == Ok(b.to_path_buf()));
    assert_eq!(one.as_deref(), Some(b)); assert_eq!(a, b);
    let mut v = vec![PathBuf::from("/a.b"), PathBuf::from("/a/b")]; v.sort(); println!("{v:?}"); let mut d = vec![a.clone(), b.to_path_buf()]; d.dedup(); println!("{}", d.len());
    println!("{}", matches!((Some(a.as_path()), Some(b)), (Some(x), Some(y)) if x == y));
    let two = E::Two { all: vec![a.clone()], s: "k/".into() };
    println!("{} {} {}", two == E::Two { all: vec![b.to_path_buf()], s: "k/".into() }, two == E::Two { all: vec![b.to_path_buf()], s: "k".into() }, E::One(a.clone(), 1) != E::One(b.to_path_buf(), 1));
    println!("{} {}", E::None == E::None, E::None == two);
    let at = |p: &Path| At { dir: p.to_path_buf(), n: 3 };
    println!("{}", Out { e: Some(E::In(at(&a))), at: vec![at(b)] } == Out { e: Some(E::In(at(b))), at: vec![at(&a)] });
    println!("{} {}", Some(("a/".to_string(), a.clone())) == Some(("a".to_string(), a.clone())), Some(("a/", &a)) == Some(("a/", &b.to_path_buf())));
    assert_ne!(one, None);
    let pairs = [(a.clone(), 2), (b.to_path_buf(), 1)]; println!("{:?}", pairs.iter().position(|p| *p == (PathBuf::from("/h/x"), 1)));
}
