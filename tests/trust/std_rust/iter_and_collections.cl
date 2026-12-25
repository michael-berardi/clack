use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::collections::hash_map::Entry as HashEntry;
use std::collections::btree_map::Entry as BTreeEntry;
use std::ops::Bound;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::{Duration, UNIX_EPOCH};

fn main() {
    // SystemTime wide spans
    let y200 = Duration::from_secs(200 * 365 * 86400);
    let fut = UNIX_EPOCH.checked_add(y200).unwrap();
    let past = UNIX_EPOCH.checked_sub(y200).unwrap();
    println!("st_span={} {}", fut.duration_since(past).unwrap().as_secs(), past.duration_since(fut).unwrap_err().duration().as_secs());
    let big = UNIX_EPOCH.checked_add(Duration::from_secs(10_000_000_000));
    println!("st_big={} {:?}", big.is_some(), big.unwrap().duration_since(UNIX_EPOCH).unwrap());
    let past_ns = UNIX_EPOCH.checked_sub(Duration::from_nanos(1)).unwrap();
    let fut_ns = UNIX_EPOCH.checked_add(Duration::from_nanos(1)).unwrap();
    println!("st_ord={} {} {:?}", past_ns < UNIX_EPOCH, UNIX_EPOCH < fut_ns, fut_ns.duration_since(past_ns).unwrap());

    // Duration padding & from_secs_f64(-0.0)
    let d = Duration::from_millis(1234);
    println!("dur_pad=|{:10?}|{:>10?}|{:<10?}|{:^10?}|{:*>10.2?}| neg0={:?}", d, d, d, d, d, Duration::from_secs_f64(-0.0));

    // Command Debug deduplication & env_remove / env_clear
    let mut c1 = Command::new("/bin/echo");
    c1.current_dir("/tmp").env("FOO", "1").env("BAR", "2").env("FOO", "3").env_remove("BAR").arg("hello");
    println!("c1={:?}", c1);
    let mut c2 = Command::new("/bin/echo");
    c2.env_clear().env("FOO", "1").env_remove("BAR");
    println!("c2={:?}", c2);

    // Path extension valid
    let mut pb = PathBuf::from("foo.txt");
    println!("path={:?} {} {:?}", Path::new("foo.txt").with_extension("rs"), pb.set_extension("md"), pb);

    // Lazy zip & infinite second iterator
    let a = vec![1, 2];
    let b = vec![10, 20, 30, 40];
    let mut b_calls = 0;
    let z1: Vec<(i32, i32)> = a.iter().copied().zip(b.iter().inspect(|_| { b_calls += 1; }).copied()).collect();
    println!("zip_short={:?} b_calls={}", z1, b_calls);
    let mut f_calls = 0;
    let zf: Vec<(i32, i32)> = vec![1, 2].into_iter().zip(vec![5, 10, 15, 20, 25].into_iter().inspect(|_| { f_calls += 1; }).filter(|x| *x >= 10)).collect();
    println!("zip_filt={:?} f_calls={}", zf, f_calls);
    let mut it = vec![100, 200, 300, 400].into_iter();
    let zbr: Vec<(i32, i32)> = vec![1, 2].into_iter().zip(it.by_ref()).collect();
    println!("zip_byref={:?} rest={:?}", zbr, it.next());
    let zinf: Vec<(i32, i32)> = [1, 2, 3].iter().copied().zip(std::iter::repeat(9)).collect();
    let mut seq = 10;
    let zrw: Vec<(i32, i32)> = [1, 2, 3].iter().copied().zip(std::iter::repeat_with(|| { seq += 1; seq })).collect();
    let zrev: Vec<(i32, i32)> = [1, 2].iter().copied().zip((0..=4).rev()).collect();
    println!("zip_inf={:?} rw={:?}({}) rev={:?}", zinf, zrw, seq, zrev);

    // sort_by_cached_key & is_sorted_by_key
    let mut vals: Vec<(i32, i32)> = vec![(3, 0), (1, 1), (2, 2), (1, 3), (3, 4), (2, 5), (0, 6)];
    let mut key_calls = 0;
    vals.sort_by_cached_key(|x| { key_calls += 1; x.0 });
    println!("cached_sort={:?} calls={}", vals, key_calls);
    let mut strs = vec!["bbb".to_string(), "a".to_string(), "cc".to_string(), "dd".to_string()];
    let mut scalls = 0;
    strs.sort_by_cached_key(|s| { scalls += 1; s.len() });
    println!("cached_strs={:?} scalls={}", strs, scalls);
    let mut c0 = 0; let r0 = Vec::<i32>::new().is_sorted_by_key(|x| { c0 += 1; *x });
    let mut c1 = 0; let r1 = vec![42].is_sorted_by_key(|x| { c1 += 1; *x });
    let mut c5 = 0; let r5 = vec![1, 2, 3, 4, 5].is_sorted_by_key(|x| { c5 += 1; *x });
    println!("sorted_key={}({}) {}({}) {}({})", r0, c0, r1, c1, r5, c5);

    // rfold, Peekable::next_if_eq, scan accumulator inference, chunk_by temporary
    println!("rfold={}", [1, 2, 3, 4].iter().rfold(String::new(), |acc, x| format!("{}{}", acc, x)));
    let mut pk = [10, 20, 30].iter().copied().peekable();
    println!("pk={:?} {:?} {:?}", pk.next_if_eq(&99), pk.next_if_eq(&10), pk.peek());
    let mut pkc = "abc".chars().peekable();
    println!("pkc={:?} {:?} {:?}", pkc.next_if_eq(&'x'), pkc.next_if_eq(&'a'), pkc.next());
    let sc: Vec<String> = [1, 2, 3, 4].iter().scan(0, |acc, x| { *acc += *x; Some(format!("{}", *acc)) }).collect();
    println!("scan={:?}", sc);
    println!("cb={:?}", vec![1, 1, 2, 3, 3, 3, 1].chunk_by(|a, b| a == b).collect::<Vec<_>>());

    // HashMap & BTreeMap Entry::Occupied / Vacant
    let mut hm: HashMap<String, i32> = HashMap::new();
    match hm.entry("k".to_string()) { HashEntry::Vacant(e) => { e.insert(42); } HashEntry::Occupied(mut e) => { *e.get_mut() += 1; } }
    match hm.entry("k".to_string()) { HashEntry::Vacant(e) => { e.insert(0); } HashEntry::Occupied(mut e) => { *e.get_mut() += 1; } }
    let old = match hm.entry("k".to_string()) { HashEntry::Occupied(mut e) => e.insert(100), HashEntry::Vacant(_) => -1 };
    let rem = match hm.entry("k".to_string()) { HashEntry::Occupied(e) => e.remove(), HashEntry::Vacant(_) => -1 };
    println!("hm_entry={} {} {}", old, rem, hm.len());

    let mut bm: BTreeMap<i32, i32> = BTreeMap::new();
    match bm.entry(10) { BTreeEntry::Vacant(e) => { e.insert(100); } BTreeEntry::Occupied(mut e) => { *e.get_mut() += 1; } }
    match bm.entry(10) { BTreeEntry::Vacant(e) => { e.insert(0); } BTreeEntry::Occupied(mut e) => { *e.get_mut() += 5; } }
    let brem = match bm.entry(10) { BTreeEntry::Occupied(e) => e.remove_entry(), BTreeEntry::Vacant(_) => (0, 0) };
    println!("bm_entry={:?} {}", brem, bm.len());

    // std::ops::Bound with BTreeMap & BTreeSet
    let mut m: BTreeMap<i32, i32> = BTreeMap::new();
    for i in [10, 20, 30, 40, 50] { m.insert(i, i * 10); }
    println!("bm_bounds={:?} {:?} {:?} {:?} {:?}",
        m.range((Bound::Excluded(10), Bound::Excluded(50))).collect::<Vec<_>>(),
        m.range((Bound::Excluded(10), Bound::Included(40))).collect::<Vec<_>>(),
        m.range((Bound::Unbounded, Bound::Excluded(30))).collect::<Vec<_>>(),
        m.range((Bound::Excluded(30), Bound::Unbounded)).collect::<Vec<_>>(),
        m.range((Bound::Excluded(10), Bound::Included(10))).collect::<Vec<_>>());
    let mut s: BTreeSet<i32> = BTreeSet::new();
    for i in [10, 20, 30, 40, 50] { s.insert(i); }
    println!("bs_bounds={:?}", s.range((Bound::Excluded(10), Bound::Excluded(50))).collect::<Vec<_>>());
}
