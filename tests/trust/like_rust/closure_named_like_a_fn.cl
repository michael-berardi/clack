mod board {
 pub mod model { #[derive(Debug, Clone, Copy, PartialEq)] pub enum Route { Go, Sonnet, Other }
  impl Route { pub fn of(p: &str) -> Option<Route> { match p { "go" => Some(Route::Go), "s" => Some(Route::Sonnet), "o" => Some(Route::Other), _ => None } } }
  #[derive(Debug)] pub struct Readiness { pub ready: bool, pub detail: String }
  impl Readiness { pub(crate) fn ready(message: impl Into<String>) -> Self { Readiness { ready: true, detail: message.into() } } }
  pub mod tests { use super::*; fn ready() -> Readiness { Readiness::ready("mine") } pub fn go() { println!("{:?}", ready()); } } }
 #[derive(Debug)] pub struct Step { done: bool, detail: String }
 fn step(done: bool, detail: impl Into<String>) -> Step { Step { done, detail: detail.into() } }
 fn model_step(text: &str, ready: &dyn Fn(model::Route) -> model::Readiness) -> Step {
  match model::Route::of(text) { Some(route @ (model::Route::Go | model::Route::Sonnet)) => { let readiness = ready(route); if readiness.ready { step(true, readiness.detail) } else { step(false, readiness.detail) } }
     Some(_) => step(true, "own"), None => step(false, "none") } }
 #[derive(Debug)] pub struct Status { model: Step, ready: bool }
 fn status_from(t: &str, ready: &dyn Fn(model::Route) -> model::Readiness) -> Status { let model = model_step(t, ready); let ready = [&model, &step(true, "")].iter().all(|s| s.done); Status { model, ready } }
 struct Host { n: u8 }
 fn route_readiness(h: &Host) -> impl Fn(model::Route) -> model::Readiness + '_ { move |r| model::Readiness { ready: h.n == 1, detail: format!("{:?}", r) } }
 pub fn status(t: &str) -> Status { let host = Host { n: 1 }; let s = status_from(t, &route_readiness(&host)); s }
 mod tests { use super::*;
  pub fn a() { let ready = |_: model::Route| model::Readiness::ready("ok"); println!("{:?}", status_from("go", &ready)); let s = status_from("go", &ready); println!("{:?}", s); }
  pub fn b() { let ready = |r: model::Route| { assert_ne!(r, model::Route::Other); model::Readiness::ready("ok") }; println!("{:?}", model_step("s", &ready)); println!("{:?}", model_step("s", &|_: model::Route| model::Readiness::ready("in"))); assert!(status_from("go", &ready).model.done); let blocked = |_: model::Route| model::Readiness { ready: false, detail: "no".into() }; let s = status_from("go", &blocked); println!("{:?}", s); let host = Host { n: 2 }; let s = status_from("go", &route_readiness(&host)); println!("{:?}", s); let ready = |_: model::Route| model::Readiness::ready("ok"); assert!(status_from("go", &ready).model.done); } }
 pub fn all() { model::tests::go(); tests::a(); tests::b(); } }
fn main() { println!("{:?}", board::status("go")); board::all(); }
