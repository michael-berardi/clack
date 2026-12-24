use std::collections::*;
struct K(String);
struct W {
    v: Vec<K>,
    m: BTreeMap<i32, Vec<K>>,
}
fn main() {
    let w = vec![W {
        v: vec![K("a".to_string()), K("bb".to_string())],
        m: BTreeMap::from([(1, vec![K("q".to_string())])]),
    }];
    let h = HashMap::from([(1, w)]);
    println!(
        "{}",
        h.values()
            .flat_map(|w| w.iter())
            .flat_map(|w| w.v.iter())
            .map(|k| k.0.len())
            .sum::<usize>()
    );
    println!(
        "{}",
        h.values()
            .flat_map(|w| w.iter().flat_map(|w| w.v.iter()))
            .map(|k| k.0.clone())
            .collect::<String>()
    );
    println!(
        "{}",
        h[&1]
            .iter()
            .flat_map(|w| w.m.values())
            .flat_map(|v| v.iter())
            .map(|k| k.0.as_str())
            .collect::<Vec<_>>()
            .join("")
    );
}
