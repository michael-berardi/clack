trait Model { type State; fn init(&self) -> Self::State; }
trait Real<M: Model> { fn reset(&mut self, s: &M::State); }
struct Q; struct Ring { n: i64 }
impl Model for Q { type State = i64; fn init(&self) -> i64 { 4 } }
impl Real<Q> for Ring { fn reset(&mut self, s: &i64) { self.n = *s; } }
fn drive<M: Model, R: Real<M>>(m: &M, r: &mut R) { r.reset(&m.init()); }
fn main() { let mut r = Ring { n: 0 }; drive(&Q, &mut r); println!("{}", r.n); }
