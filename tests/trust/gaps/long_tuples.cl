use std::collections::{HashMap, HashSet, BTreeSet, BTreeMap};
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)] enum P { A, B }
fn main() {
    let mut m: HashMap<(P, Option<String>, bool, i64, String), i64> = HashMap::new();
    *m.entry((P::A, None, true, 1, "x".into())).or_insert_with(|| 0) += 5; *m.entry((P::A, None, true, 1, "x".into())).or_insert_with(|| 0) += 5; *m.entry((P::B, None, true, 1, "x".into())).or_default() += 1;
    let mut v: Vec<_> = m.into_iter().collect(); v.sort(); println!("{:?}", v);
    let mut b: BTreeSet<(P, Option<String>, bool, i64, String)> = BTreeSet::new(); b.insert((P::B, None, false, 3, "q".into())); b.insert((P::A, Some("z".into()), false, 3, "q".into())); println!("{:?}", b);
    println!("{}", (1, 2, 3, 4, 5, 6) < (1, 2, 3, 4, 6, 0));
    let mut s: HashSet<(u8, u8, u8, u8, u8, u8, u8)> = HashSet::new(); s.insert((1, 2, 3, 4, 5, 6, 7)); println!("{}", s.contains(&(1, 2, 3, 4, 5, 6, 7)));
    let d: (i32, String, bool, u8, f64) = Default::default(); println!("{:?}", d);
    println!("{:?}", (1, 2, 3, 4).cmp(&(1, 2, 0, 9)));
}
