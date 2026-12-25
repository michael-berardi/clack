// Searches in a VecDeque and in a list, also for what is there several times.
use std::collections::VecDeque;
fn main() {
    let d: VecDeque<i32> = vec![1, 3, 3, 3, 5, 8].into_iter().collect(); let v = vec![1, 3, 3, 3, 5, 8];
    for x in 0..10 { print!("{:?}/{:?} ", d.binary_search(&x), v.binary_search(&x)); } println!();
    println!("{:?} {:?} {}", d.binary_search_by(|y| y.cmp(&5)), d.binary_search_by_key(&16, |y| y * 2), d.partition_point(|y| *y < 4));
    println!("{:?} {:?} {}", v.binary_search_by(|y| y.cmp(&5)), v.binary_search_by_key(&16, |y| y * 2), v.partition_point(|y| *y < 4));
    let e: VecDeque<String> = VecDeque::new(); println!("{:?}", e.binary_search(&"a".to_string())); let one = vec!["b".to_string()]; println!("{:?} {:?}", one.binary_search(&"a".to_string()), one.binary_search(&"c".to_string()));
    let same = [7; 9]; println!("{:?} {:?}", same.binary_search(&7), same.to_vec().binary_search(&7));
}
