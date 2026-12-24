use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

const WAIT: Duration = Duration::from_millis(1500);

fn now_ms() -> u128 { match SystemTime::now().duration_since(UNIX_EPOCH) { Ok(d) => d.as_millis(), Err(_) => 0 } }

fn main() {
    let d = Duration::from_secs(90) + Duration::from_millis(250);
    println!("{:?} {} {} {}", d, d.as_secs(), d.as_millis(), d.as_secs_f64());
    println!("{:?} {:?} {:?} {:?}", WAIT, Duration::from_micros(15), Duration::from_nanos(1), Duration::ZERO);
    println!("{:.1?} {:.2?}", Duration::from_micros(1234567), Duration::from_secs_f64(0.5));
    println!("{:?} {:?}", d * 2, d / 4);
    println!("{:?} {:?}", d.checked_sub(Duration::from_secs(100)), d.saturating_sub(Duration::from_secs(100)));
    println!("{} {}", d > WAIT, d == Duration::new(90, 250_000_000));
    println!("{:?}", d.min(WAIT));
    println!("{} {}", d.subsec_millis(), d.subsec_nanos());
    let mut total = Duration::default();
    for i in 0..4 { total += Duration::from_secs(i); }
    println!("{:?} {}", total, total.is_zero());
    let start = Instant::now();
    std::thread::sleep(Duration::from_millis(20));
    let took = start.elapsed();
    println!("{}", took >= Duration::from_millis(20) && took < Duration::from_secs(5));
    let end = start + Duration::from_secs(1);
    println!("{} {:?}", end > start, end - start);
    println!("{:?}", start.saturating_duration_since(end));
    println!("{:?} {:?}", end.checked_duration_since(start), start.checked_duration_since(end));
    println!("{}", now_ms() > 1_600_000_000_000);
    let t = UNIX_EPOCH + Duration::from_secs(5);
    println!("{:?}", t.duration_since(UNIX_EPOCH));
    match UNIX_EPOCH.duration_since(t) { Ok(_) => println!("?"), Err(e) => println!("{} {:?}", e, e.duration()) }
}
