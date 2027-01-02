#!/usr/bin/env bash
# Comprehensive correctness, drop-safety, stress, and performance regression tests for
# BTreeMap, BTreeSet, VecDeque, HashMap, HashSet, and DefaultHasher (debug and --release).
set -euo pipefail
cd "$(dirname "$0")/../.."
CLACK=${CLACK:-$PWD/build/clack}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
export CLACK_CACHE_DIR=$WORK/cache

cat > "$WORK/correctness.cl" << 'CL_EOF'
use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet, VecDeque};
use std::collections::btree_map::Entry as BEntry;
use std::collections::hash_map::{DefaultHasher, Entry as HEntry};
use std::hash::{Hash, Hasher};
use std::ops::Bound;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::atomic::{AtomicUsize, Ordering as AOrd};

static DROPS: AtomicUsize = AtomicUsize::new(0);

// Intentionally NOT Clone to verify BTreeMap/VecDeque/HashMap/HashSet never require Clone.
#[derive(Debug, PartialEq, Eq, PartialOrd, Ord)]
struct Tracked {
    k: u64,
    tag: u64,
}
impl Tracked {
    fn new(k: u64, tag: u64) -> Tracked { Tracked { k: k, tag: tag } }
}
impl Drop for Tracked {
    fn drop(&mut self) { DROPS.fetch_add(1, AOrd::Relaxed); }
}
impl Hash for Tracked {
    fn hash<H: Hasher>(&self, state: &mut H) { self.k.hash(state); self.tag.hash(state); }
}

fn lcg(x: u64) -> u64 { x.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407) }

fn test_btreemap() {
    // 1. Multi-level pseudo-random inserts, overwrites, lookups, forward/reverse/interleaved iter
    let mut m: BTreeMap<u64, u64> = BTreeMap::new();
    let mut keys: Vec<u64> = Vec::new();
    let mut s = 42u64;
    for i in 0..2000u64 {
        s = lcg(s);
        let k = s % 100000;
        if m.insert(k, i).is_none() { keys.push(k); }
    }
    keys.sort();
    assert_eq!(m.len(), keys.len());
    assert!(!m.is_empty());
    assert_eq!(m.first_key_value().unwrap().0, &keys[0]);
    assert_eq!(m.last_key_value().unwrap().0, &keys[keys.len() - 1]);

    // Forward iteration matches sorted keys
    let mut got: Vec<u64> = Vec::new();
    for (k, _) in m.iter() { got.push(*k); }
    assert_eq!(got, keys);

    // Reverse iteration matches reversed sorted keys
    let mut rev: Vec<u64> = Vec::new();
    for (k, _) in m.iter().rev() { rev.push(*k); }
    rev.reverse();
    assert_eq!(rev, keys);

    // Interleaved double-ended iteration
    {
        let mut it = m.iter();
        let mut lo = 0usize;
        let mut hi = keys.len();
        let mut turn = 0usize;
        while lo < hi {
            if turn % 2 == 0 {
                let (k, _) = it.next().unwrap();
                assert_eq!(*k, keys[lo]);
                lo += 1;
            } else {
                let (k, _) = it.next_back().unwrap();
                hi -= 1;
                assert_eq!(*k, keys[hi]);
            }
            assert_eq!(it.len(), hi - lo);
            turn += 1;
        }
        assert!(it.next().is_none());
        assert!(it.next_back().is_none());
    }

    // Mutate all values via iter_mut & values_mut
    for (_, v) in m.iter_mut() { *v += 100; }
    m.values_mut().for_each(|v| *v += 1);
    for k in &keys {
        assert!(m.contains_key(k));
        assert!(*m.get(k).unwrap() >= 101);
        assert_eq!(m.get_key_value(k).unwrap().0, k);
        assert_eq!(m[k], *m.get(k).unwrap());
    }

    // 2. Heavy removals triggering leaf/internal deletes, left/right borrows, merges, root collapse
    let half = keys.len() / 2;
    for i in 0..half {
        let idx = (i * 7919) % keys.len();
        let k = keys[idx];
        let _ = m.remove(&k);
    }
    let mut prev: Option<u64> = None;
    let mut count = 0usize;
    for (k, _) in &m {
        if let Some(p) = prev { assert!(*k > p); }
        prev = Some(*k);
        count += 1;
    }
    assert_eq!(count, m.len());

    // Remove everything remaining
    let rem_keys: Vec<u64> = m.keys().copied().collect();
    for k in rem_keys { assert!(m.remove(&k).is_some()); }
    assert!(m.is_empty());
    assert_eq!(m.len(), 0);
    assert!(m.first_key_value().is_none());
    assert!(m.last_key_value().is_none());
    assert!(m.pop_first().is_none());
    assert!(m.pop_last().is_none());

    // 3. Re-insert into recycled arena nodes & test pop_first / pop_last alternating
    for i in 0..1000u64 { m.insert(i * 3, i); }
    let mut lo = 0u64;
    let mut hi = 999u64;
    let mut step = 0u64;
    while !m.is_empty() {
        if step % 2 == 0 {
            let (k, v) = m.pop_first().unwrap();
            assert_eq!(k, lo * 3); assert_eq!(v, lo);
            lo += 1;
        } else {
            let (k, v) = m.pop_last().unwrap();
            assert_eq!(k, hi * 3); assert_eq!(v, hi);
            hi = hi.wrapping_sub(1);
        }
        step += 1;
    }
    assert_eq!(step, 1000);

    // 4. Entry API across multi-level splits
    let mut em: BTreeMap<i32, i32> = BTreeMap::new();
    for i in 0..400i32 {
        let k = (i * 137) % 400;
        *em.entry(k).or_insert(0) += 1;
        *em.entry(k).and_modify(|v| *v += 10).or_insert(999) += 1;
    }
    assert_eq!(em.len(), 400);
    for i in 0..400i32 { assert_eq!(em[&i], 12); }
    *em.entry(500).or_insert_with(|| 77) += 3;
    assert_eq!(em[&500], 80);
    *em.entry(501).or_insert_with_key(|k| *k * 2) += 1;
    assert_eq!(em[&501], 1003);
    match em.entry(500) {
        BEntry::Occupied(mut e) => {
            assert_eq!(*e.key(), 500);
            assert_eq!(*e.get(), 80);
            let old = e.insert(88);
            assert_eq!(old, 80);
            assert_eq!(e.remove_entry(), (500, 88));
        }
        BEntry::Vacant(_) => panic!("expected occupied"),
    }
    assert!(!em.contains_key(&500));
    match em.entry(500) {
        BEntry::Vacant(e) => {
            assert_eq!(*e.key(), 500);
            let mut occ = e.insert_entry(42);
            *occ.get_mut() += 8;
            assert_eq!(occ.remove(), 50);
        }
        BEntry::Occupied(_) => panic!("expected vacant"),
    }
    assert!(!em.contains_key(&500));

    // 5. Range & range_mut with all bounds + rev + interleaved
    let mut rm: BTreeMap<i32, i32> = BTreeMap::new();
    for i in 0..200i32 { rm.insert(i * 2, i); }
    let mut ri = rm.range(20..40);
    assert_eq!(ri.len(), 10);
    assert_eq!(ri.next().map(|(k, _)| *k), Some(20));
    assert_eq!(ri.len(), 9);
    assert_eq!(ri.next_back().map(|(k, _)| *k), Some(38));
    assert_eq!(ri.len(), 8);
    let r_rest: Vec<i32> = ri.map(|(k, _)| *k).collect();
    assert_eq!(r_rest, vec![22, 24, 26, 28, 30, 32, 34, 36]);
    assert_eq!(rm.range(..).len(), 200);
    assert_eq!(rm.range((Bound::Included(21), Bound::Included(21))).len(), 0);
    assert_eq!(rm.range_mut(100..=110).len(), 6);
    let r1: Vec<i32> = rm.range(20..40).map(|(k, _)| *k).collect();
    assert_eq!(r1, vec![20, 22, 24, 26, 28, 30, 32, 34, 36, 38]);
    let r2: Vec<i32> = rm.range(20..=40).rev().map(|(k, _)| *k).collect();
    assert_eq!(r2, vec![40, 38, 36, 34, 32, 30, 28, 26, 24, 22, 20]);
    let r3: Vec<i32> = rm.range((Bound::Excluded(20), Bound::Excluded(26))).map(|(k, _)| *k).collect();
    assert_eq!(r3, vec![22, 24]);
    let r4: Vec<i32> = rm.range((Bound::Included(21), Bound::Included(21))).map(|(k, _)| *k).collect();
    assert!(r4.is_empty());
    let r5: Vec<i32> = rm.range((Bound::Excluded(20), Bound::Included(20))).map(|(k, _)| *k).collect();
    assert!(r5.is_empty());
    let r6: Vec<i32> = rm.range((Bound::Included(396), Bound::Unbounded)).map(|(k, _)| *k).collect();
    assert_eq!(r6, vec![396, 398]);
    let r7: Vec<i32> = rm.range((Bound::Unbounded, Bound::Excluded(6))).map(|(k, _)| *k).collect();
    assert_eq!(r7, vec![0, 2, 4]);
    for (_, v) in rm.range_mut(100..=110) { *v += 1000; }
    assert_eq!(rm[&100], 1050);
    assert_eq!(rm[&110], 1055);
    assert_eq!(rm[&112], 56);

    // 6. PartialEq across differently shaped trees (ascending vs descending insertion order) + retain + into_iter
    let mut a: BTreeMap<i32, i32> = BTreeMap::new();
    let mut b: BTreeMap<i32, i32> = BTreeMap::new();
    for i in 0..300i32 { a.insert(i, i * 2); }
    for i in (0..300i32).rev() { b.insert(i, i * 2); }
    assert_eq!(a, b);
    let mut ha = DefaultHasher::new(); a.hash(&mut ha);
    let mut hb = DefaultHasher::new(); b.hash(&mut hb);
    assert_eq!(ha.finish(), hb.finish());

    a.retain(|k, v| { *v += 1; *k % 3 == 0 });
    assert_eq!(a.len(), 100);
    let mut idx = 0i32;
    for (k, v) in a.into_iter() {
        assert_eq!(k, idx * 3);
        assert_eq!(v, idx * 6 + 1);
        idx += 1;
    }
    assert_eq!(idx, 100);

    // 7. Non-Clone Drop safety
    DROPS.store(0, AOrd::Relaxed);
    {
        let mut dm: BTreeMap<Tracked, Tracked> = BTreeMap::new();
        for i in 0..200u64 {
            dm.insert(Tracked::new((i * 53) % 200, 1), Tracked::new(i, 2));
        }
        // Overwrite 50 values -> 50 value drops + 50 key drops (new key dropped? wait: insert keeps old key, drops new key)
        for i in 0..50u64 {
            let old = dm.insert(Tracked::new(i, 1), Tracked::new(i + 1000, 2));
            assert!(old.is_some());
        }
        // Remove 75 entries
        for i in 0..75u64 {
            let removed = dm.remove_entry(&Tracked::new(i, 1));
            assert!(removed.is_some());
        }
        dm.retain(|k, _| k.k % 2 == 0);
    }
    // Created: 200*2 + 50*2 = 500 + 75 temporary lookup keys = 575 Tracked objects total
    assert_eq!(DROPS.load(AOrd::Relaxed), 575);
}

fn test_btreeset() {
    let mut s1: BTreeSet<i32> = BTreeSet::new();
    let mut s2: BTreeSet<i32> = BTreeSet::new();
    for i in 0..200i32 { assert!(s1.insert(i)); assert!(!s1.insert(i)); }
    for i in (0..200i32).rev() { assert!(s2.insert(i)); }
    assert_eq!(s1, s2);
    assert_eq!(s1.first(), Some(&0));
    assert_eq!(s1.last(), Some(&199));
    assert_eq!(s1.replace(50), Some(50));
    assert_eq!(s1.replace(500), None);
    assert_eq!(s1.take(&500), Some(500));
    let mut sri = s1.range(10..15);
    assert_eq!(sri.len(), 5);
    assert_eq!(sri.next(), Some(&10));
    assert_eq!(sri.len(), 4);
    assert_eq!(sri.next_back(), Some(&14));
    assert_eq!(sri.len(), 3);
    assert_eq!(s1.range(500..600).len(), 0);
    assert_eq!(s1.range(..).len(), 200);
    assert_eq!(s1.range(10..15).copied().collect::<Vec<_>>(), vec![10, 11, 12, 13, 14]);
    assert_eq!(s1.range(10..15).rev().copied().collect::<Vec<_>>(), vec![14, 13, 12, 11, 10]);

    let a: BTreeSet<i32> = (0..100).collect();
    let b: BTreeSet<i32> = (50..150).collect();
    assert_eq!(a.union(&b).len(), 150);
    assert_eq!(a.intersection(&b).len(), 50);
    assert_eq!(a.difference(&b).len(), 50);
    assert_eq!(a.symmetric_difference(&b).len(), 100);
    assert!((&a & &b).len() == 50);
    assert!((&a | &b).len() == 150);
    assert!((&a ^ &b).len() == 100);
    assert!((&a - &b).len() == 50);
    let mut c = a.clone();
    c.retain(|x| *x % 2 == 0);
    assert_eq!(c.len(), 50);
    assert_eq!(c.pop_first(), Some(0));
    assert_eq!(c.pop_last(), Some(98));
}

fn test_vecdeque() {
    // 1. Wraparound + power-of-2 growth + push_front/push_back/pop_front/pop_back
    let mut d: VecDeque<i32> = VecDeque::new();
    for i in 0..500i32 { d.push_front(i); }
    assert_eq!(d.len(), 500);
    assert_eq!(*d.front().unwrap(), 499);
    assert_eq!(*d.back().unwrap(), 0);
    for i in (0..500i32).rev() { assert_eq!(d.pop_front(), Some(i)); }
    assert!(d.is_empty());

    // Wrapped ring buffer equality vs unwrapped
    let mut w: VecDeque<i32> = VecDeque::with_capacity(8);
    for i in 0..5i32 { w.push_back(i); }
    for _ in 0..4 { let _ = w.pop_front(); }
    for i in 5..12i32 { w.push_back(i); }
    let u: VecDeque<i32> = (4..12i32).collect();
    assert_eq!(w, u);
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![4, 5, 6, 7, 8, 9, 10, 11]);
    assert_eq!(w.iter().rev().copied().collect::<Vec<_>>(), vec![11, 10, 9, 8, 7, 6, 5, 4]);

    // Full-capacity rotate_left and rotate_right (O(1) path)
    w.rotate_left(3);
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![7, 8, 9, 10, 11, 4, 5, 6]);
    w.rotate_right(3);
    assert_eq!(w, u);

    // Non-full rotate_left and rotate_right
    w.push_back(12); // grows to cap 16, len 9
    w.rotate_left(2);
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![6, 7, 8, 9, 10, 11, 12, 4, 5]);
    w.rotate_right(2);
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![4, 5, 6, 7, 8, 9, 10, 11, 12]);

    // insert / remove in both halves + swap + split_off + drain + retain
    w.insert(0, 3);
    w.insert(2, 99);
    w.insert(8, 88);
    w.insert(w.len(), 13);
    assert_eq!(w.remove(2), Some(99));
    assert_eq!(w.remove(7), Some(88));
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13]);
    w.swap(0, 10);
    w.swap(0, 10);
    assert_eq!(w.binary_search(&7), Ok(4));
    assert_eq!(w.partition_point(|x| *x < 8), 5);

    let drained = w.drain(2..5);
    assert_eq!(drained, vec![5, 6, 7]);
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![3, 4, 8, 9, 10, 11, 12, 13]);
    let tail = w.split_off(4);
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![3, 4, 8, 9]);
    assert_eq!(tail.iter().copied().collect::<Vec<_>>(), vec![10, 11, 12, 13]);
    let mut tail = tail;
    w.append(&mut tail);
    assert!(tail.is_empty());
    w.retain(|x| *x % 2 == 0);
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![4, 8, 10, 12]);
    w.truncate(2);
    assert_eq!(w.iter().copied().collect::<Vec<_>>(), vec![4, 8]);
    w.clear();
    assert!(w.is_empty());
    w.push_front(77);
    assert_eq!(w.pop_back(), Some(77));

    // Drop safety across all mutating operations
    DROPS.store(0, AOrd::Relaxed);
    {
        let mut dq: VecDeque<Tracked> = VecDeque::with_capacity(4);
        for i in 0..100u64 {
            if i % 2 == 0 { dq.push_front(Tracked::new(i, 0)); } else { dq.push_back(Tracked::new(i, 0)); }
        }
        for _ in 0..20 { let _ = dq.pop_front(); }
        for _ in 0..20 { let _ = dq.pop_back(); }
        let _ = dq.remove(5);
        let _ = dq.drain(10..20);
        dq.retain(|t| t.k % 2 == 0);
        dq.truncate(5);
        dq.clear();
        dq.push_back(Tracked::new(999, 0));
    }
    assert_eq!(DROPS.load(AOrd::Relaxed), 101);

    // Panic safety of VecDeque::retain (no None holes, exact drops after catch_unwind)
    DROPS.store(0, AOrd::Relaxed);
    {
        let mut pdq: VecDeque<Tracked> = VecDeque::with_capacity(8);
        for i in 0..5u64 { pdq.push_back(Tracked::new(i, 0)); }
        for _ in 0..3 { let _ = pdq.pop_front(); }
        for i in 5..12u64 { pdq.push_back(Tracked::new(i, 0)); }
        // Wrapped ring buffer now holds 3, 4, 5, 6, 7, 8, 9, 10, 11 (len 9)
        let res = catch_unwind(AssertUnwindSafe(|| {
            pdq.retain(|t| {
                if t.k == 7 { panic!("boom in retain"); }
                t.k % 2 == 1
            });
        }));
        assert!(res.is_err());
        // Items before 7 that matched (k % 2 == 1) are 3 and 5; no None holes allowed.
        assert_eq!(pdq.len(), 2);
        let keys: Vec<u64> = pdq.iter().map(|t| t.k).collect();
        assert_eq!(keys, vec![3, 5]);
        assert_eq!(pdq[0].k, 3);
        assert_eq!(pdq[1].k, 5);
        pdq.push_back(Tracked::new(99, 0));
        assert_eq!(pdq.len(), 3);
        assert_eq!(pdq.pop_front().unwrap().k, 3);
        assert_eq!(pdq.pop_front().unwrap().k, 5);
        assert_eq!(pdq.pop_front().unwrap().k, 99);
        assert!(pdq.is_empty());
    }
    // Created 12 + 1 = 13 Tracked items; all 13 must drop cleanly.
    assert_eq!(DROPS.load(AOrd::Relaxed), 13);
}

fn test_hashmap_hashset_hasher() {
    // 1. HashMap with_capacity, reserve, insert/overwrite, entry, remove, retain, clear+reuse
    let mut hm: HashMap<u64, u64> = HashMap::with_capacity(1000);
    for i in 0..1000u64 { assert_eq!(hm.insert(i * 17, i), None); }
    for i in 0..1000u64 { assert_eq!(hm.insert(i * 17, i + 1), Some(i)); }
    hm.reserve(2000);
    for i in 1000..3000u64 { assert_eq!(hm.insert(i * 17, i + 1), None); }
    assert_eq!(hm.len(), 3000);
    for i in 0..3000u64 { assert_eq!(hm.get(&(i * 17)), Some(&(i + 1))); }
    for i in 0..1500u64 { assert_eq!(hm.remove(&(i * 34)), Some(i * 2 + 1)); }
    assert_eq!(hm.len(), 1500);

    // Entry API including VacantEntry cached slot + growth
    for i in 0..500u64 {
        let k = i * 17;
        match hm.entry(k) {
            HEntry::Vacant(e) => { *e.insert(99) += 1; }
            HEntry::Occupied(mut e) => { *e.get_mut() += 10; }
        }
    }
    hm.retain(|k, _| *k % 2 == 1);
    let kept = hm.len();
    assert!(kept > 0);
    hm.clear();
    assert!(hm.is_empty());
    assert_eq!(hm.get(&17), None);
    hm.insert(17, 42);
    assert_eq!(hm.get(&17), Some(&42));

    // 2. HashSet without vals Vec
    let mut hs: HashSet<u64> = HashSet::with_capacity(1000);
    for i in 0..2000u64 { assert!(hs.insert(i * 31)); }
    for i in 0..2000u64 { assert!(!hs.insert(i * 31)); }
    assert_eq!(hs.len(), 2000);
    for i in 0..1000u64 { assert!(hs.remove(&(i * 62))); assert!(!hs.remove(&(i * 62))); }
    assert_eq!(hs.len(), 1000);
    assert_eq!(hs.take(&31), Some(31));
    assert!(!hs.contains(&31));
    hs.retain(|x| *x < 5000);
    let drained = hs.drain();
    assert!(hs.is_empty());
    assert!(!drained.is_empty());
    hs.clear();
    hs.reserve(50);
    for i in 0..50u64 { hs.insert(i); }
    let hs2: HashSet<u64> = (25..75u64).collect();
    assert_eq!((&hs & &hs2).len(), 25);
    assert_eq!((&hs | &hs2).len(), 75);
    assert_eq!((&hs ^ &hs2).len(), 50);
    assert_eq!((&hs - &hs2).len(), 25);

    // 3. Drop safety on HashMap & HashSet
    DROPS.store(0, AOrd::Relaxed);
    {
        let mut dm: HashMap<Tracked, Tracked> = HashMap::with_capacity(64);
        for i in 0..100u64 { dm.insert(Tracked::new(i, 1), Tracked::new(i, 2)); }
        for i in 0..40u64 { let _ = dm.remove(&Tracked::new(i, 1)); }
        dm.clear();
        let mut ds: HashSet<Tracked> = HashSet::with_capacity(64);
        for i in 0..80u64 { ds.insert(Tracked::new(i, 3)); }
        for i in 0..30u64 { let _ = ds.take(&Tracked::new(i, 3)); }
    }
    // dm: 100*2 + 40 lookup keys = 240; ds: 80 + 30 lookup keys = 110 -> total 350
    assert_eq!(DROPS.load(AOrd::Relaxed), 350);

    // 4. DefaultHasher chunking invariance (unaligned writes == single write)
    let mut data: Vec<u8> = Vec::new();
    for i in 0..73usize { data.push((i * 37 + 11) as u8); }
    for len in 0..=72usize {
        let mut h1 = DefaultHasher::new();
        h1.write(&data[..len]);
        let d1 = h1.finish();

        // Split at every 1..=9 byte chunk pattern
        let mut h2 = DefaultHasher::new();
        let mut pos = 0usize;
        let mut step = 1usize;
        while pos < len {
            let end = if pos + step > len { len } else { pos + step };
            h2.write(&data[pos..end]);
            pos = end;
            step = (step % 9) + 1;
        }
        assert_eq!(d1, h2.finish());
    }
}

fn main() {
    test_btreemap();
    test_btreeset();
    test_vecdeque();
    test_hashmap_hashset_hasher();
    println!("ALL_CORRECTNESS_OK");
}
CL_EOF

for mode in "" --release; do
  "$CLACK" build $mode -o "$WORK/corr" "$WORK/correctness.cl" > "$WORK/log" 2>&1 || { cat "$WORK/log"; echo "FAIL correctness build $mode"; exit 1; }
  out=$("$WORK/corr")
  [ "$out" = "ALL_CORRECTNESS_OK" ] || { echo "FAIL correctness run $mode: $out"; exit 1; }
  echo "ok   correctness & drop-safety (${mode:-debug})"
done

cat > "$WORK/perf.cl" << 'CL_EOF'
use std::collections::{BTreeMap, HashMap, HashSet, VecDeque};
use std::collections::hash_map::DefaultHasher;
use std::hash::Hasher;
use std::time::Instant;

fn lcg(x: u64) -> u64 { x.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407) }

fn main() {
    let mut sum = 0u64;

    // 1. BTreeMap N=10000
    let t0 = Instant::now();
    let mut bt: BTreeMap<u64, u64> = BTreeMap::new();
    let mut s = 123456789u64;
    for i in 0..10000u64 { s = lcg(s); bt.insert(s, i); }
    let t_bt_ins = t0.elapsed().as_micros();
    let t1 = Instant::now();
    s = 123456789u64;
    for _ in 0..10000u64 { s = lcg(s); if let Some(v) = bt.get(&s) { sum = sum.wrapping_add(*v); } }
    let t_bt_get = t1.elapsed().as_micros();
    let t2 = Instant::now();
    s = 123456789u64;
    for _ in 0..5000u64 { s = lcg(s); if let Some(v) = bt.remove(&s) { sum = sum.wrapping_add(v); } }
    let t_bt_rem = t2.elapsed().as_micros();
    let t_bt_tot = t0.elapsed().as_micros();
    assert_eq!(bt.len(), 5000);

    // 2. VecDeque N=50000
    let t3 = Instant::now();
    let mut dq: VecDeque<u64> = VecDeque::new();
    for i in 0..50000u64 { dq.push_front(i); }
    let t_dq_pf = t3.elapsed().as_micros();
    let t4 = Instant::now();
    for _ in 0..50000u64 { if let Some(x) = dq.pop_front() { sum = sum.wrapping_add(x); } }
    let t_dq_popf = t4.elapsed().as_micros();
    let t5 = Instant::now();
    for i in 0..50000u64 {
        dq.push_back(i);
        if dq.len() > 256 { if let Some(x) = dq.pop_front() { sum = sum.wrapping_add(x); } }
    }
    while let Some(x) = dq.pop_back() { sum = sum.wrapping_add(x); }
    let t_dq_churn = t5.elapsed().as_micros();
    let t_dq_tot = t3.elapsed().as_micros();
    assert!(dq.is_empty());

    // 3. HashMap N=50000
    let t6 = Instant::now();
    let mut hm: HashMap<u64, u64> = HashMap::with_capacity(50000);
    for i in 0..50000u64 { hm.insert(i.wrapping_mul(2654435761), i); }
    let t_hm_cap_ins = t6.elapsed().as_micros();
    let t7 = Instant::now();
    for i in 0..50000u64 { if let Some(v) = hm.get(&i.wrapping_mul(2654435761)) { sum = sum.wrapping_add(*v); } }
    let t_hm_get = t7.elapsed().as_micros();
    let t8 = Instant::now();
    let mut hm2: HashMap<u64, u64> = HashMap::new();
    for i in 0..50000u64 { hm2.insert(i.wrapping_mul(2654435761), i); }
    let t_hm_new_ins = t8.elapsed().as_micros();
    assert_eq!(hm.len(), 50000);
    assert_eq!(hm2.len(), 50000);

    // 4. HashSet N=50000
    let t9 = Instant::now();
    let mut hs: HashSet<u64> = HashSet::with_capacity(50000);
    for i in 0..50000u64 { hs.insert(i.wrapping_mul(2654435761)); }
    let t_hs_cap_ins = t9.elapsed().as_micros();
    let t10 = Instant::now();
    for i in 0..50000u64 { if hs.contains(&i.wrapping_mul(2654435761)) { sum = sum.wrapping_add(1); } }
    let t_hs_get = t10.elapsed().as_micros();
    let t11 = Instant::now();
    let mut hs2: HashSet<u64> = HashSet::new();
    for i in 0..50000u64 { hs2.insert(i.wrapping_mul(2654435761)); }
    let t_hs_new_ins = t11.elapsed().as_micros();
    assert_eq!(hs.len(), 50000);
    assert_eq!(hs2.len(), 50000);

    // 5. DefaultHasher::write 4MB
    let buf = vec![42u8; 1024];
    let t12 = Instant::now();
    let mut h = DefaultHasher::new();
    for _ in 0..4096 { h.write(&buf); }
    sum = sum.wrapping_add(h.finish());
    let t_hash = t12.elapsed().as_micros();

    println!("bt_ins={} bt_get={} bt_rem={} bt_tot={}", t_bt_ins, t_bt_get, t_bt_rem, t_bt_tot);
    println!("dq_pf={} dq_popf={} dq_churn={} dq_tot={}", t_dq_pf, t_dq_popf, t_dq_churn, t_dq_tot);
    println!("hm_cap_ins={} hm_get={} hm_new_ins={}", t_hm_cap_ins, t_hm_get, t_hm_new_ins);
    println!("hs_cap_ins={} hs_get={} hs_new_ins={}", t_hs_cap_ins, t_hs_get, t_hs_new_ins);
    println!("hash_4mb={} sum={}", t_hash, sum);

    // Sanity guards against quadratic regression (in release mode; debug skips strict ms check via env)
    if std::env::var("CHECK_PERF").is_ok() {
        assert!(t_bt_tot < 50000, "BTreeMap N=10000 too slow: {} us", t_bt_tot);
        assert!(t_dq_tot < 50000, "VecDeque N=50000 too slow: {} us", t_dq_tot);
        assert!(t_hm_cap_ins < 50000, "HashMap N=50000 too slow: {} us", t_hm_cap_ins);
        assert!(t_hs_cap_ins < 50000, "HashSet N=50000 too slow: {} us", t_hs_cap_ins);
    }
}
CL_EOF

for mode in "" --release; do
  "$CLACK" build $mode -o "$WORK/perf" "$WORK/perf.cl" > "$WORK/log" 2>&1 || { cat "$WORK/log"; echo "FAIL perf build $mode"; exit 1; }
  echo "--- perf (${mode:-debug}) ---"
  if [ "$mode" = "--release" ]; then
    CHECK_PERF=1 "$WORK/perf"
  else
    "$WORK/perf"
  fi
done
echo "ok   collections perf & regression checks passed"
