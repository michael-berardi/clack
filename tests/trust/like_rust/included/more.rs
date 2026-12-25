fn made() -> BTreeMap<String, i64> { let mut m = BTreeMap::new(); m.insert("k".to_string(), parts::deep()); m } fn mine_of(n: i64) -> i64 { n * 10 }
