use std::sync::Arc;
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::{Duration, Instant};

async fn test_interval_cancel_safe() {
    // Cancelling Interval::tick() in timeout() must not advance the next tick deadline.
    let mut iv = tokio::time::interval(Duration::from_millis(400));
    let _ = iv.tick().await; // immediate first tick; next is at +400ms
    let t0 = Instant::now();
    // Two 20ms timeouts cancel tick() early; next tick must still be at +400ms, not +1200ms.
    let r1 = tokio::time::timeout(Duration::from_millis(20), iv.tick()).await;
    let r2 = tokio::time::timeout(Duration::from_millis(20), iv.tick()).await;
    assert!(r1.is_err());
    assert!(r2.is_err());
    let _ = iv.tick().await;
    let elapsed_a = t0.elapsed();
    // If ticks were consumed on cancel, elapsed would be >= 1200ms.
    println!("interval_timeout_ok={}", elapsed_a < Duration::from_millis(950));

    // Cancelling Interval::tick() in select! must not starve the interval.
    let mut iv2 = tokio::time::interval(Duration::from_millis(120));
    let _ = iv2.tick().await;
    let mut saw_tick = false;
    for _ in 0..12 {
        let w = tokio::select! {
            _ = iv2.tick() => 1,
            _ = tokio::time::sleep(Duration::from_millis(35)) => 0,
        };
        if w == 1 { saw_tick = true; break; }
    }
    println!("interval_select_ok={}", saw_tick);
}

fn test_runtime_shutdown() {
    // shutdown_timeout cancels pending tasks so they do not complete after shutdown.
    let done1 = Arc::new(AtomicBool::new(false));
    let d1 = done1.clone();
    {
        let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap();
        let _h = rt.spawn(async move {
            tokio::time::sleep(Duration::from_millis(250)).await;
            d1.store(true, Ordering::Release);
        });
        rt.shutdown_timeout(Duration::from_millis(30));
    }
    std::thread::sleep(Duration::from_millis(320));
    println!("shutdown_timeout_cancelled={}", !done1.load(Ordering::Acquire));

    // Drop of Runtime also cancels pending tasks (including tasks spawned via Handle).
    let done2 = Arc::new(AtomicBool::new(false));
    let d2 = done2.clone();
    {
        let rt = tokio::runtime::Runtime::new().unwrap();
        let handle = rt.handle();
        let _h = handle.spawn(async move {
            tokio::time::sleep(Duration::from_millis(250)).await;
            d2.store(true, Ordering::Release);
        });
    }
    std::thread::sleep(Duration::from_millis(320));
    println!("drop_cancelled={}", !done2.load(Ordering::Acquire));
}

fn main() {
    let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap();
    rt.block_on(test_interval_cancel_safe());
    test_runtime_shutdown();
}
