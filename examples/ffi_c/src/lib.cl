#[repr(C)]
pub struct Vec2 {
    pub x: f64,
    pub y: f64,
}

#[no_mangle]
pub extern "C" fn clack_add_i64_export(a: i64, b: i64) -> i64 {
    a + b
}

#[no_mangle]
pub extern "C" fn clack_vec2_dot(a: Vec2, b: Vec2) -> f64 {
    a.x * b.x + a.y * b.y
}
