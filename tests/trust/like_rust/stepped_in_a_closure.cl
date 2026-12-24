fn plan(raw: Vec<String>, dead: Vec<bool>) -> Vec<String> { let mut values = raw.into_iter(); dead.into_iter().map(|d| if d { String::new() } else { values.next().unwrap_or_default() }).collect() }
fn slots(mut slots: Vec<(u32, bool)>, blocked: &[u32]) -> Vec<(u32, u32)> {
    slots.retain(|(slot, _)| !blocked.contains(slot)); slots.sort_unstable_by_key(|(slot, _)| *slot);
    let mut targets = (1..=9).filter(|slot| !blocked.contains(slot));
    slots.into_iter().filter_map(|(source, _p)| { let target = targets.next()?; (source != target).then_some((source, target)) }).collect()
}
fn main() {
    println!("{:?}", plan(vec!["a".into(), "b".into()], vec![false, true, false, false]));
    println!("{:?}", slots(vec![(3, true), (2, false), (7, true), (9, false)], &[1, 3]));
    let mut left = vec![1, 2, 3].into_iter(); let mut sum = 0; (0..2).for_each(|_| sum += left.next().unwrap()); println!("{sum} {:?}", left.collect::<Vec<_>>());
    let mut n = [5, 6, 7].iter().peekable(); let all: Vec<i32> = (0..3).map(|i| { let a = *n.next().unwrap(); a * i + n.peek().map_or(0, |b| **b) }).collect(); println!("{all:?}");
}
