// CL3003
// Returning a tuple field is not diverging
fn bad() -> ! { let x = (1, 2); return x.0; }
fn main() { bad(); }
