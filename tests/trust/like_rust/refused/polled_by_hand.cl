// CL3005
use std::task::{Context, Poll};
struct Once(i32);
impl std::future::Future for Once { type Output = i32; fn poll(self: std::pin::Pin<&mut Self>, _cx: &mut Context<'_>) -> Poll<i32> { Poll::Ready(self.0) } }
fn main() {}
