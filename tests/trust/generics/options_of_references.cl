struct Q { v: Vec<String> }
impl Q { fn at(&self) -> Option<&String> { Some(&self.v[0]) } }
enum T { Leaf, Node(Q), Many(Vec<Q>) }
fn a(t: &T) -> Option<&String> { match t { T::Leaf => None, T::Node(l) => l.at(), T::Many(m) => m[0].at() } }
fn b(t: &T) -> Option<&String> { match t { T::Leaf => None, T::Node(l) => { let q = &l.v; Some(&q[0]) } T::Many(m) => m[0].at() } }
fn main() { println!("{:?} {:?}", a(&T::Node(Q { v: vec!["a".to_string()] })), b(&T::Many(vec![Q { v: vec!["c".to_string()] }]))); }
