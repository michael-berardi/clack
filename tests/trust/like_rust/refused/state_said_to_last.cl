// CL4005
struct App { n: i64 }
struct State<'a, T> { of: &'a T }
struct Handle { a: App }
impl Handle { fn state(&self) -> State<'static, App> { State { of: &self.a } } }
fn f() -> State<'static, App> { let h = Handle { a: App { n: 1 } }; h.state() }
fn main() { println!("{}", f().of.n); }
