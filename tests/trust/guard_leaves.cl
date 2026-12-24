#[derive(Debug, Clone, Copy, PartialEq)] enum K { A, B } struct E { k: K } impl E { fn kind(&self) -> K { self.k } } enum R { M, I(String) } fn mk() -> Result<u8, E> { Err(E { k: K::B }) }
fn rd() -> Result<u8, R> { let f = match mk() { Ok(f) => f, Err(e) if e.kind() == K::A => { return Err(R::M); } Err(e) => { return Err(R::I("b".to_string())); } }; Ok(f) }
fn main() { match rd() { Ok(x) => println!("ok {x}"), Err(R::M) => println!("M"), Err(R::I(s)) => println!("err [{s}]") } }
