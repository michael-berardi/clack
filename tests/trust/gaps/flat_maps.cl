use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet, VecDeque};
fn f(runs: Option<HashMap<String, i32>>, r: HashSet<String>, y: bool) -> Vec<(String, i32)> { let mut v: Vec<(String, i32)> = runs.iter().flatten().filter_map(|(id, run)| { if r.contains(id) { return None; } let s = run.clone(); y.then_some((id.clone(), s)) }).collect(); v.sort(); v }
fn main() {
    let m = HashMap::from([("a".to_string(), 1), ("b".to_string(), 2), ("c".to_string(), 3)]);
    println!("{:?} {:?} {:?}", f(Some(m.clone()), HashSet::from(["b".to_string()]), true), f(None, HashSet::new(), true), f(Some(m), HashSet::new(), false));
    let sets = vec![BTreeSet::from([3, 1]), BTreeSet::new(), BTreeSet::from([7])]; let n: Vec<&i32> = sets.iter().flatten().collect(); println!("{:?} {}", n, sets.iter().flatten().sum::<i32>());
    let all: Vec<i32> = sets.into_iter().flatten().collect(); println!("{:?}", all);
    let mut maps = [BTreeMap::from([("x", 1)]), BTreeMap::from([("y", 2), ("z", 3)])]; for m in maps.iter_mut() { for v in m.values_mut() { *v += 10; } } println!("{:?}", maps);
    let owned: Vec<(&str, i32)> = maps.into_iter().flatten().collect(); println!("{:?}", owned);
    let q = Some(VecDeque::from([1, 2])); for x in q.iter().flatten() { print!("{} ", x); } println!();
    let words = vec![Some("a".to_string()), None]; println!("{:?} {}", words.iter().flatten().collect::<Vec<_>>(), words.iter().flatten().next().unwrap());
}
