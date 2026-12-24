// What is read out of a list of `&'static str` lasts, however it is found.
struct V { v: Vec<&'static str>, n: i64 }
impl V {
    fn f1(&mut self, o: &V) { self.v.extend(o.v.iter()); }
    fn f2(&mut self, o: &V) { for x in &o.v { self.v.push(x); } }
    fn f3(&mut self, o: &V) { self.v = o.v.iter().copied().collect(); }
    fn f4(&mut self, o: &V) { self.v = o.v.iter().map(|x| *x).collect(); }
    fn f5(&mut self, o: &V) { let x = o.v.iter().find(|x| x.len() > 1).unwrap(); self.v.push(x); }
    fn f6(&mut self, o: &V) { let x: &'static str = o.v.iter().find(|x| x.len() > 1).unwrap(); self.v.push(x); }
    fn f7(&mut self, o: &V) { self.v.extend(o.v.iter().filter(|x| x.len() > 1)); }
    fn f8(&mut self, o: &V) { self.v.extend(o.v.iter().rev()); }
    fn f9(&mut self, o: &V) { self.v.push(o.v.iter().max_by_key(|x| x.len()).unwrap()); }
}
fn main() {
    let mut w = V { v: vec!["a"], n: 1 };
    {
        let o = V { v: vec!["kk", "l"], n: 1 };
        w.f1(&o); println!("{:?} {}", w.v, w.n);
        w.f2(&o); println!("{:?} {}", w.v, w.n);
        w.f3(&o); println!("{:?} {}", w.v, w.n);
        w.f4(&o); println!("{:?} {}", w.v, w.n);
        w.f5(&o); println!("{:?} {}", w.v, w.n);
        w.f6(&o); println!("{:?} {}", w.v, w.n);
        w.f7(&o); println!("{:?} {}", w.v, w.n);
        w.f8(&o); println!("{:?} {}", w.v, w.n);
        w.f9(&o); println!("{:?} {}", w.v, w.n);
    }
    println!("{}", std::thread::spawn(move || w.v.join(" ")).join().unwrap());
}
