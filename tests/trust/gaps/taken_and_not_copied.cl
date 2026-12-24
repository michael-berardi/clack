// What is taken into a list, a tuple or a case, out of an option or into a thread is the one there is, never a copy: what is sent arrives
use std::sync::{Arc, Mutex};
struct State<T> { queue: Vec<T>, senders: usize }
struct Channel<T> { state: Mutex<State<T>> }
struct Sender<T> { channel: Arc<Channel<T>> }
struct Receiver<T> { channel: Arc<Channel<T>> }
fn bounded<T>() -> (Sender<T>, Receiver<T>) { let c = Arc::new(Channel { state: Mutex::new(State { queue: Vec::new(), senders: 1 }) }); (Sender { channel: c.clone() }, Receiver { channel: c }) }
impl<T> Sender<T> { fn send(&self, v: T) { self.channel.state.lock().unwrap().queue.push(v); } }
impl<T> Drop for Sender<T> { fn drop(&mut self) { self.channel.state.lock().unwrap().senders -= 1; } }
struct Eng { taps: Vec<Sender<f64>> }
impl Eng { fn subscribe(&mut self, t: Sender<f64>) { self.taps.push(t); } fn emit(&mut self) { for t in self.taps.iter() { t.send(1.0); } } }
fn n(r: &Receiver<f64>) -> usize { r.channel.state.lock().unwrap().queue.len() }
fn other(r: &Receiver<f64>) -> Receiver<f64> { Receiver { channel: r.channel.clone() } }
fn p0_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = [a]; l[0].send(1.0); }).join().unwrap(); } println!("0: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p0_1() { let (a, ra) = bounded(); { let ra = other(&ra); let f = move || { let l = [a]; l[0].send(1.0); }; f(); } println!("0: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p0_2() { let (a, ra) = bounded(); { let l = [a]; l[0].send(1.0); } println!("0: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p1_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = vec![a]; l[0].send(1.0); }).join().unwrap(); } println!("1: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p2_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = (a, 1); l.0.send(1.0); }).join().unwrap(); } println!("2: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p2_1() { let (a, ra) = bounded(); { let ra = other(&ra); let f = move || { let l = (a, 1); l.0.send(1.0); }; f(); } println!("2: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p2_2() { let (a, ra) = bounded(); { let l = (a, 1); l.0.send(1.0); } println!("2: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p3_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = (1, a); l.1.send(1.0); }).join().unwrap(); } println!("3: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p4_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some(a); l.unwrap().send(1.0); }).join().unwrap(); } println!("4: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p4_1() { let (a, ra) = bounded(); { let ra = other(&ra); let f = move || { let l = Some(a); l.unwrap().send(1.0); }; f(); } println!("4: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p4_2() { let (a, ra) = bounded(); { let l = Some(a); l.unwrap().send(1.0); } println!("4: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p5_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some(a); if let Some(x) = &l { x.send(1.0); } }).join().unwrap(); } println!("5: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p6_0() { let (a, ra) = bounded(); { let l: Result<_, i32> = Ok(a); if let Ok(x) = l { x.send(1.0); } } println!("6: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p7_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some((a, 2)); if let Some((x, _)) = l { x.send(1.0); } }).join().unwrap(); } println!("7: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p8_0() { let (a, ra) = bounded(); { let l = { a }; l.send(1.0); } println!("8: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p9_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = if n(&ra) == 0 { Some(a) } else { None }; l.unwrap().send(1.0); }).join().unwrap(); } println!("9: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p10_0() { let (a, ra) = bounded(); { let l = match n(&ra) { 0 => a, _ => panic!() }; l.send(1.0); } println!("10: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p11_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = loop { break a; }; l.send(1.0); }).join().unwrap(); } println!("11: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p12_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Arc::new(a); l.send(1.0); }).join().unwrap(); } println!("12: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p12_1() { let (a, ra) = bounded(); { let ra = other(&ra); let f = move || { let l = Arc::new(a); l.send(1.0); }; f(); } println!("12: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p12_2() { let (a, ra) = bounded(); { let l = Arc::new(a); l.send(1.0); } println!("12: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p13_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = vec![Some(a)]; for x in l { x.unwrap().send(1.0); } }).join().unwrap(); } println!("13: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p14_0() { let (a, ra) = bounded(); { let l = [a]; for x in l { x.send(1.0); } } println!("14: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p15_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { for x in [a] { x.send(1.0); } }).join().unwrap(); } println!("15: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p16_0() { let (a, ra) = bounded(); { let l = Mutex::new(a); l.lock().unwrap().send(1.0); } println!("16: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p17_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let mut l = None; if n(&ra) == 0 { l = Some(a); } l.unwrap().send(1.0); }).join().unwrap(); } println!("17: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p18_0() { let (a, ra) = bounded(); { let l = vec![vec![a]]; l[0][0].send(1.0); } println!("18: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p19_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some(a).map(|x| (x, 1)); l.unwrap().0.send(1.0); }).join().unwrap(); } println!("19: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p20_0() { let (a, ra) = bounded(); { let l = std::iter::once(a).collect::<Vec<_>>(); l[0].send(1.0); } println!("20: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p21_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let g = move || { let l = Some(a); l.unwrap().send(1.0); }; g(); }).join().unwrap(); } println!("21: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p22_0() { let (a, ra) = bounded(); { let g = Box::new(move || { let l = [a]; l[0].send(1.0); }) as Box<dyn FnOnce()>; g(); } println!("22: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p23_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some(a); l.as_ref().unwrap().send(1.0); l.as_ref().unwrap().send(1.0); }).join().unwrap(); } println!("23: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p24_0() { let (a, ra) = bounded(); { let l = Some(a); l.expect("one").send(1.0); println!("{}", ra.channel.state.lock().unwrap().senders); } println!("24: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p25_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l: Result<Sender<f64>, i32> = Ok(a); l.unwrap().send(1.0); println!("{}", ra.channel.state.lock().unwrap().senders); }).join().unwrap(); } println!("25: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p26_0() { let (a, ra) = bounded(); { let l: Result<i32, Sender<f64>> = Err(a); l.unwrap_err().send(1.0); } println!("26: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p27_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some(a); l.unwrap_or_else(|| panic!()).send(1.0); }).join().unwrap(); } println!("27: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p28_0() { let (a, ra) = bounded(); { let mut l = Some(a); l.take().unwrap().send(1.0); println!("{}", l.is_none()); } println!("28: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p29_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let mut l = Some(a); l.as_mut().unwrap().send(1.0); println!("{}", l.is_some()); }).join().unwrap(); } println!("29: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p30_0() { let (a, ra) = bounded(); { let l = (Some(a), 1); l.0.unwrap().send(1.0); } println!("30: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p31_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some(a); let m = l.unwrap(); m.send(1.0); m.send(1.0); }).join().unwrap(); } println!("31: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p32_0() { let (a, ra) = bounded(); { let l = Some(Eng { taps: vec![a] }); l.unwrap().emit(); } println!("32: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p33_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let mut l = Some(Eng { taps: vec![a] }); if let Some(e) = &mut l { e.emit(); } if let Some(mut e) = l { e.emit(); } }).join().unwrap(); } println!("33: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p34_0() { let (a, ra) = bounded(); { let l = Some(Box::new(a)); l.unwrap().send(1.0); } println!("34: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p35_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some(Arc::new(a)); l.unwrap().send(1.0); }).join().unwrap(); } println!("35: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p36_0() { let (a, ra) = bounded(); { let l = Some(a); let r = l.as_ref().map(|x| { x.send(1.0); 1 }).unwrap(); println!("{}", r); } println!("36: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p37_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Some(a); fn go(l: Option<Sender<f64>>) -> Option<i32> { l?.send(1.0); Some(1) } println!("{:?}", go(l)); }).join().unwrap(); } println!("37: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p38_0() { let (a, ra) = bounded(); { fn go(l: Result<Sender<f64>, String>) -> Result<i32, String> { let m = l?; m.send(1.0); Ok(1) } println!("{:?}", go(Ok(a))); } println!("38: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p39_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { fn go(l: Eng) -> Option<usize> { let t = l.taps.into_iter().next()?; t.send(1.0); Some(1) } println!("{:?}", go(Eng { taps: vec![a] })); }).join().unwrap(); } println!("39: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p40_0() { let (a, ra) = bounded(); { let l = (a, 1); let (x, _) = l; x.send(1.0); } println!("40: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p41_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = vec![(a, 1)]; for (x, k) in l { x.send(k as f64); } }).join().unwrap(); } println!("41: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p42_0() { let (a, ra) = bounded(); { let mut l = vec![a]; l.pop().unwrap().send(1.0); } println!("42: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p43_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let mut l = vec![a]; let x = l.remove(0); x.send(1.0); }).join().unwrap(); } println!("43: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p44_0() { let (a, ra) = bounded(); { let mut l = std::collections::HashMap::new(); l.insert(1, a); l.get(&1).unwrap().send(1.0); l.remove(&1).unwrap().send(1.0); } println!("44: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p45_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = Eng { taps: vec![a] }; let Eng { taps } = l; taps[0].send(1.0); }).join().unwrap(); } println!("45: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p46_0() { let (a, ra) = bounded(); { let l = vec![a]; l.into_iter().for_each(|x| x.send(1.0)); } println!("46: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p47_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let l = vec![a]; let m: Vec<_> = l.into_iter().map(|x| Some(x)).collect(); for x in m { if let Some(x) = x { x.send(1.0); } } }).join().unwrap(); } println!("47: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p48_0() { let (a, ra) = bounded(); { let (l, k) = (a, 2); l.send(1.0); println!("{}", k); } println!("48: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn p49_0() { let (a, ra) = bounded(); { let ra = other(&ra); std::thread::spawn(move || { let c = std::cell::RefCell::new(Some(a)); c.borrow_mut().take().unwrap().send(1.0); }).join().unwrap(); } println!("49: {} {}", n(&ra), ra.channel.state.lock().unwrap().senders); }
fn main() { p0_0(); p0_1(); p0_2(); p1_0(); p2_0(); p2_1(); p2_2(); p3_0(); p4_0(); p4_1(); p4_2(); p5_0(); p6_0(); p7_0(); p8_0(); p9_0(); p10_0(); p11_0(); p12_0(); p12_1(); p12_2(); p13_0(); p14_0(); p15_0(); p16_0(); p17_0(); p18_0(); p19_0(); p20_0(); p21_0(); p22_0(); p23_0(); p24_0(); p25_0(); p26_0(); p27_0(); p28_0(); p29_0(); p30_0(); p31_0(); p32_0(); p33_0(); p34_0(); p35_0(); p36_0(); p37_0(); p38_0(); p39_0(); p40_0(); p41_0(); p42_0(); p43_0(); p44_0(); p45_0(); p46_0(); p47_0(); p48_0(); p49_0(); }
