//! Two clerks sell the seats of a small hall. The design is checked first, then the code, then the code under every interleaving.
use model::{explore, follows, lives, linearizable, Fair, Goal, Model, Object, Real, Recorder, Search, Verdict};
use std::sync::{Arc, Mutex};

#[derive(Clone, PartialEq, Eq, Hash, Debug)]
struct Hall { free: u8, sold: u8, looks: [Option<u8>; 2] }

#[derive(Clone, Debug)]
enum Step { Look(usize), Sell(usize) }

/// careful: a clerk looks and sells in one step. Else another may sell in between.
struct Desk { seats: u8, careful: bool }

impl Model for Desk {
    type State = Hall;
    type Action = Step;
    fn init(&self) -> Vec<Hall> { vec![Hall { free: self.seats, sold: 0, looks: [None, None] }] }
    fn actions(&self, s: &Hall, out: &mut Vec<Step>) {
        for i in 0..2 { if s.looks[i].is_none() { if s.free > 0 { out.push(Step::Look(i)); } } else { out.push(Step::Sell(i)); } }
    }
    fn step(&self, s: &Hall, a: &Step) -> Option<Hall> {
        let mut n = s.clone();
        match a {
            Step::Look(i) => { if self.careful { n.free -= 1; n.sold += 1; } else { n.looks[*i] = Some(s.free); } }
            Step::Sell(i) => { n.free = s.looks[*i].unwrap() - 1; n.sold += 1; n.looks[*i] = None; }
        }
        Some(n)
    }
    fn check(&self, s: &Hall) -> Result<(), String> {
        if s.free + s.sold == self.seats { Ok(()) } else { Err(format!("{} seats, and {} sold with {} free", self.seats, s.sold, s.free)) }
    }
    fn is_end(&self, s: &Hall) -> bool { s.free == 0 }
    fn fair(&self, a: &Step) -> Fair { Fair::Weak(0) }
}

/// The code: what is free, behind a lock.
#[derive(Clone)]
struct Till { free: Arc<Mutex<u8>> }
impl Till {
    fn new(seats: u8) -> Till { Till { free: Arc::new(Mutex::new(seats)) } }
    fn sell(&self) -> bool { let mut f = self.free.lock().unwrap(); if *f == 0 { return false; } *f -= 1; true }
}
impl Real<Desk> for Till {
    fn reset(&mut self, s: &Hall) { *self.free.lock().unwrap() = s.free; }
    fn apply(&mut self, a: &Step) -> Result<(), String> { if self.sell() { Ok(()) } else { Err("sold out".to_string()) } }
    fn agrees(&self, s: &Hall) -> Result<(), String> { let f = *self.free.lock().unwrap(); if f == s.free { Ok(()) } else { Err(format!("{} are free, not {}", f, s.free)) } }
}

/// The same as an object that answers one call after the other.
struct Seats(u8);
#[derive(Clone, Debug)]
enum Ask { Sell }
impl Object for Seats {
    type State = u8;
    type Op = Ask;
    type Ret = bool;
    fn init(&self) -> u8 { self.0 }
    fn apply(&self, s: &u8, op: &Ask) -> (u8, bool) { if *s == 0 { (0, false) } else { (*s - 1, true) } }
}

fn sold_out(m: &Desk, s: &Hall) -> bool { s.free == 0 }

fn main() {
    println!("two steps: {}", explore(&Desk { seats: 3, careful: false }, Search::all()).verdict);
    println!("one step: {}", explore(&Desk { seats: 3, careful: true }, Search::all()).verdict);
}

#[test]
fn the_design_holds() {
    let m = Desk { seats: 5, careful: true };
    let sp = explore(&m, Search::all());
    sp.verdict.must_hold();
    lives(&m, &sp, "it sells out", &Goal::Eventually(sold_out)).must_hold();
    explore(&Desk { seats: 5, careful: false }, Search::all()).verdict.must_break("seats");
}

#[test]
fn the_code_follows_the_design() {
    let v = follows(&Desk { seats: 5, careful: true }, &mut Till::new(5), 1, 200, 20);
    match v { Verdict::Sampled { runs, .. } => assert_eq!(runs, 200), v => panic!("{}", v) }
}

/// `clack test -- --schedules all` tries every interleaving of the clerks.
#[test(simulated)]
fn clerks_at_once() {
    let hall = Till::new(2);
    let log: Recorder<Ask, bool> = Recorder::new();
    let mut clerks = Vec::new();
    for i in 0..3u32 {
        let (hall, log) = (hall.clone(), log.clone());
        clerks.push(std::thread::spawn(move || { let c = log.start(i, Ask::Sell); let sold = hall.sell(); log.end(c, sold); }));
    }
    for c in clerks { c.join().unwrap(); }
    linearizable(&Seats(2), &log.history(), 10000).must_hold();
}
