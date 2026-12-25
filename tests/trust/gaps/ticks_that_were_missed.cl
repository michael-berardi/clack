// What an interval does after a late tick, as tokio does it: caught up at once, a whole period from now, or at the next one that fits.
// What a tick gives is when it was due, so this does not depend on how busy the machine is.
use std::time::Duration;
use tokio::time::{interval, interval_at, sleep, Instant, Interval, MissedTickBehavior};
async fn due(late: Option<MissedTickBehavior>) -> (u128, u128) {
    let mut t: Interval = interval(Duration::from_millis(100)); if let Some(l) = late { t.set_missed_tick_behavior(l); }
    let first = t.tick().await; sleep(Duration::from_millis(250)).await; let second = t.tick().await; let third = t.tick().await;
    ((second - first).as_micros(), (third - first).as_micros())
}
#[tokio::main]
async fn main() {
    println!("{:?}", due(None).await); println!("{:?}", due(Some(MissedTickBehavior::Burst)).await);
    let (a, b) = due(Some(MissedTickBehavior::Delay)).await; println!("{} {}", a, b >= 350000);
    let (a, b) = due(Some(MissedTickBehavior::Skip)).await; println!("{} {} {}", a, b >= 300000, b % 100000);
    let start = Instant::now() + Duration::from_millis(40); let mut t = interval_at(start, Duration::from_millis(30));
    let at = t.tick().await; println!("{} {:?} {:?}", at == start, t.period(), t.missed_tick_behavior());
    let from = Instant::now(); t.reset(); println!("{}", t.tick().await - from >= Duration::from_millis(30));
    let from = Instant::now(); t.reset_after(Duration::from_millis(5)); println!("{}", t.tick().await - from >= Duration::from_millis(5));
    t.reset_at(start); println!("{} {}", t.tick().await == start, MissedTickBehavior::default() == MissedTickBehavior::Burst);
}
