enum E<V> { A(Box<E<V>>), B(V) }
impl<V> E<V> { fn get(&self, k: &i64) -> Option<&V> { match self { E::A(l) => if *k < 1 { None } else { l.get(k) }, E::B(v) => Some(v) } } }
fn main() { println!("{:?}", E::A(Box::new(E::B(4))).get(&1)); }
