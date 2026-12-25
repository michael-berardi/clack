use std::borrow::Borrow; use std::collections::{HashMap, HashSet, VecDeque, BTreeSet, BTreeMap}; use std::path::Path;
#[derive(Clone, Debug)] struct Use { n: u64, name: String }
fn sum(all: impl Iterator<Item = impl Borrow<Use>>, by: u64) -> u64 { let mut t = 0; for u in all { let u: &Use = u.borrow(); t += u.n * by; } t }
fn sum2(all: impl Iterator<Item = impl std::borrow::Borrow<Use>>) -> u64 { sum(all, 2) }
fn main() {
    let v = vec![Use { n: 1, name: "a".into() }, Use { n: 2, name: "b".into() }];
    println!("{} {}", sum(v.iter(), 1), sum2(v.iter()));
    println!("{}", sum(v.iter().map(|x| x), 1));
    println!("{}", sum(v.clone().into_iter(), 3));
    let mut d: VecDeque<u8> = VecDeque::new(); let b: &[u8] = &[1, 2, 3, 4]; d.extend(b); d.extend(&b[2..]); println!("{:?}", d);
    let mut w: Vec<u8> = Vec::new(); w.extend(b); w.extend(&b[1..3]); w.extend(b.iter()); w.extend(vec![9]); println!("{:?}", w);
    let mut h: HashSet<i32> = HashSet::new(); h.extend(&[1, 2, 2]); println!("{}", h.len());
    let mut s = String::new(); s.extend(['a', 'b'].iter()); s.extend(vec!["x", "y"]); println!("{s}");
    let mut bs: BTreeSet<u8> = BTreeSet::new(); bs.extend(b.iter()); println!("{:?}", bs);
    let mut m: HashMap<u8, i32> = HashMap::new(); m.extend(&HashMap::from([(1u8, 2)])); m.extend([(3u8, 4)]); m.extend(BTreeMap::from([(5u8, 6)]).iter()); let mut k: Vec<_> = m.iter().collect(); k.sort(); println!("{:?}", k);
    let names = ["a", "b"]; let mut n: HashSet<&str> = HashSet::new(); n.extend(names.iter()); n.extend(&names); n.extend(names); println!("{}", n.len());
}
