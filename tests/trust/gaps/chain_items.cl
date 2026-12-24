use std::collections::{BTreeMap, HashMap, HashSet};
trait Kind { fn kind(&self) -> String; }
impl Kind for str { fn kind(&self) -> String { format!("text {}", self) } }
impl Kind for char { fn kind(&self) -> String { format!("char {}", self) } }
impl Kind for u8 { fn kind(&self) -> String { format!("u8 {}", self) } }
impl Kind for usize { fn kind(&self) -> String { format!("usize {}", self) } }
impl Kind for i32 { fn kind(&self) -> String { format!("i32 {}", self) } }
impl<T: Kind + ?Sized> Kind for &T { fn kind(&self) -> String { (**self).kind() } }
impl<A: Kind, B: Kind> Kind for (A, B) { fn kind(&self) -> String { format!("({}, {})", self.0.kind(), self.1.kind()) } }
impl<T: Kind> Kind for Option<T> { fn kind(&self) -> String { match self { Some(x) => format!("Some {}", x.kind()), None => "None".to_string() } } }
fn say<T: Kind>(t: T) { println!("{}", t.kind()); }
fn main() {
    let text = String::from("a.bc=d.e"); let list = vec![3, 1, 2]; let words = vec!["x".to_string(), "y".to_string()];
    let map: BTreeMap<String, i32> = BTreeMap::from([("k".to_string(), 1), ("l".to_string(), 2)]);
    say(text.split('.').nth(1)); say(text.split('.').last()); say(text.split('.').next()); say(text.split('.').rev().next());
    say(text.chars().nth(1)); say(text.chars().last()); say(text.bytes().nth(2)); say(text.char_indices().nth(1)); say(text.char_indices().last());
    say(list.iter().nth(1)); say(list.iter().last()); say(list.iter().copied().nth(1)); say(list.iter().copied().last()); say(list.iter().enumerate().last()); say(list.iter().max()); say(list.iter().copied().min());
    say(words.iter().last()); say(words.iter().nth(5)); say(words.iter().cloned().last()); say(words.iter().map(|w| w.len()).last()); say(words.iter().map(|w| w.as_str()).last());
    say(map.iter().last()); say(map.iter().nth(1)); say(map.keys().last()); say(map.values().nth(0)); say(map.keys().next()); say(map.values().copied().max());
    say(text.lines().last()); say(text.split_whitespace().nth(0)); say(text.rsplit('.').nth(0)); say(text.trim()); say(text.trim_end_matches('e')); say(text.split_once('=')); say(text.strip_prefix("a")); say(text.find('b'));
    say(words.into_iter().last()); say((0..4).last().unwrap()); say((0..4usize).nth(2));
}
