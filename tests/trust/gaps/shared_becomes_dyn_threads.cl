use std::sync::{Arc, Weak};
trait Job: Send + Sync { fn run(&self, n: usize) -> usize; }
trait Named: Send + Sync { fn name(&self) -> String; }
struct Add { by: usize, label: String }
impl Job for Add { fn run(&self, n: usize) -> usize { n + self.by } }
impl Named for Add { fn name(&self) -> String { self.label.clone() } }
fn main() {
    let mut total = 0;
    for round in 0..200 {
        let a = Arc::new(Add { by: round % 3, label: format!("job {round}") });
        let w: Weak<dyn Job> = Arc::downgrade(&a) as Weak<dyn Job>;
        let mut all = Vec::new();
        for n in 0..4 {
            let (a, w) = (a.clone(), w.clone());
            all.push(std::thread::spawn(move || {
                let plain = Arc::downgrade(&a);
                let named: Arc<dyn Named> = a.clone();
                let job: Arc<dyn Job> = a;
                let l = named.name().len(); drop(named);
                let r = job.run(n); drop(job);
                let late: Weak<dyn Named> = plain;
                let up = w.upgrade().map(|j| j.run(0)).unwrap_or(round % 3);
                r + up - round % 3 + l - l + late.upgrade().map(|_| 0).unwrap_or(0)
            }));
        }
        drop(a);
        for t in all { total += t.join().unwrap(); }
        assert!(w.upgrade().is_none());
    }
    println!("{total}");
}
