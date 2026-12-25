trait Has { type S: Clone; fn init(&self) -> Self::S; fn see(&self, s: &Self::S) -> i64; }
struct Kept<S> { it: S }
struct Pair;
impl Has for Pair { type S = [u8; 2]; fn init(&self) -> [u8; 2] { [1, 2] } fn see(&self, s: &[u8; 2]) -> i64 { s[1] as i64 } }
fn one<X: Has>(m: &X) -> i64 { let t = Kept { it: m.init() }; let now = t.it.clone(); m.see(&now) }
fn two<X: Has>(m: &X) -> i64 { let a = m.init(); let b = &a; let t = Kept { it: b.clone() }; m.see(&t.it) }
fn len(x: &[u8; 2]) -> usize { x.len() }
fn main() {
    println!("{} {}", one(&Pair), two(&Pair));
    let a = [1u8, 2u8];
    let mut b = a.clone();
    b[0] = 9;
    println!("{} {:?} {:?}", len(&b), a, b);
    let names = ["a".to_string(), "b".to_string()];
    let mut more = names.clone();
    more[1].push('c');
    println!("{:?} {:?}", names, more);
    let all = vec![[1i64, 2, 3]; 2];
    let again: Vec<[i64; 3]> = all.iter().map(|x| x.clone()).collect();
    println!("{:?} {:?}", again, all[0].clone().iter().sum::<i64>());
}
