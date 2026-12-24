use std::cmp::*;
use std::collections::*;
#[derive(Debug, PartialEq, Eq, Clone, Copy)]
struct St {
    cost: u32,
    at: usize,
}
impl Ord for St {
    fn cmp(&self, o: &Self) -> Ordering {
        o.cost.cmp(&self.cost).then_with(|| self.at.cmp(&o.at))
    }
}
impl PartialOrd for St {
    fn partial_cmp(&self, o: &Self) -> Option<Ordering> {
        Some(self.cmp(o))
    }
}
fn dij(g: &Vec<Vec<(usize, u32)>>, s: usize) -> Vec<Option<u32>> {
    let mut d: Vec<Option<u32>> = vec![None; g.len()];
    let mut h = BinaryHeap::new();
    d[s] = Some(0);
    h.push(St { cost: 0, at: s });
    while let Some(St { cost, at }) = h.pop() {
        if d[at].map_or(false, |x| cost > x) {
            continue;
        }
        for &(to, w) in &g[at] {
            let n = St { cost: cost + w, at: to };
            if d[to].map_or(true, |x| n.cost < x) {
                h.push(n);
                d[to] = Some(n.cost);
            }
        }
    }
    d
}
fn t0() {
    println!("{:?}", dij(&vec![vec![(1, 4), (2, 1)], vec![(3, 1)], vec![(1, 2)], vec![], vec![]], 0));
}
fn t1() {
    let mut h = BinaryHeap::new();
    for x in [5, 3, 8, 1, 9, 2, 7] {
        h.push(x);
    }
    println!("{:?} {:?} {}", h, h.peek(), h.len());
    while let Some(x) = h.pop() {
        print!("{x} {:?} ", h);
    }
}
fn t2() {
    let mut h = BinaryHeap::from(vec![4, 1, 7, 3, 9, 9, 2]);
    println!("{:?}", h);
    h.extend(vec![10, 0]);
    println!("{:?} {:?}", h.len(), h.into_sorted_vec());
}
fn t3() {
    let mut h: BinaryHeap<Reverse<(u32, String)>> = BinaryHeap::new();
    h.push(Reverse((2, "b".into())));
    h.push(Reverse((1, "a".into())));
    if let Some(Reverse((n, s))) = h.pop() {
        println!("{n} {s}");
    }
    println!("{:?}", h.peek());
}
fn t4() {
    let h: BinaryHeap<i32> = (1..6).collect();
    println!("{:?} {:?}", h.iter().sum::<i32>(), h.into_vec());
}
fn t5() {
    let mut h: BinaryHeap<(u32, &str)> = vec![(1, "a"), (5, "b")].into_iter().collect();
    println!("{:?}", h.pop().map(|(n, s)| format!("{n}{s}")));
    h.clear();
    println!("{}", h.is_empty());
}
fn t6() {
    let a: BTreeSet<i32> = (1..5).collect();
    let b: BTreeSet<i32> = (3..8).collect();
    println!("{:?} {:?} {:?} {:?}", &a - &b, &a & &b, &a | &b, &a ^ &b);
}
fn t7() {
    let a: HashSet<String> = ["x", "y"].iter().map(|s| s.to_string()).collect();
    let b: HashSet<String> = HashSet::from(["y".to_string()]);
    println!("{:?} {:?}", &a - &b, (&a | &b).len());
}
fn t8() {
    let mut seen = HashSet::new();
    let mut v = vec![3, 1, 3, 2, 1];
    v.retain(|x| seen.insert(*x));
    println!("{:?}", v);
}
fn t9() {
    let mut n = 0;
    let mut s: BTreeSet<i32> = (0..6).collect();
    s.retain(|x| {
        n += x;
        x % 2 == 0
    });
    println!("{n} {:?}", s);
}
fn t10() {
    let mut n = 0;
    let mut s: HashMap<i32, i32> = (0..6).map(|i| (i, i)).collect();
    s.retain(|_, x| {
        n += *x;
        *x += 1;
        *x % 2 == 0
    });
    println!("{n} {:?}", s.len());
}
fn t11() {
    let mut n = 0;
    let mut s: VecDeque<i32> = (0..6).collect();
    s.retain(|x| {
        n += x;
        x % 2 == 0
    });
    println!("{n} {:?}", s);
}
fn main() {
    println!("-- 0");
    t0();
    println!("-- 1");
    t1();
    println!("-- 2");
    t2();
    println!("-- 3");
    t3();
    println!("-- 4");
    t4();
    println!("-- 5");
    t5();
    println!("-- 6");
    t6();
    println!("-- 7");
    t7();
    println!("-- 8");
    t8();
    println!("-- 9");
    t9();
    println!("-- 10");
    t10();
    println!("-- 11");
    t11();
}
