struct E { w: Vec<f32>, b: Vec<f32> }
impl E { fn run(&self, enc: &[f32], d: usize) -> Vec<f32> {
    let t = enc.len() / d; let mut projected = vec![0f32; t * 2];
    for (row, out) in enc.chunks_exact(d).zip(projected.chunks_exact_mut(2)) {
        for (o, (w, b)) in out
            .iter_mut()
            .zip(self.w.chunks_exact(d).zip(&self.b))
        {
            *o = b + w.iter().zip(row).map(|(a, b)| a * b).sum::<f32>();
        }
    }
    projected } }
fn main() {
    let e = E { w: vec![1.0, 2.0, 3.0, 4.0], b: vec![0.5, 0.25] }; println!("{:?}", e.run(&[1.0, 1.0, 2.0, 0.0], 2));
    let mut stereo = vec![0u8; 16]; for frame in stereo[4..].chunks_exact_mut(6) { frame[2..].copy_from_slice(&(-0.25f32).to_le_bytes()); } println!("{:?}", stereo);
    const SR: usize = 2; let mut audio = vec![1.0f32; 10]; for v in &mut audio[3 * SR - 2..3 * SR + 2] { *v = 0.0; } println!("{:?}", audio);
    'a: for (i, c) in audio.chunks_mut(3).enumerate() { for x in c.iter() { if *x == 0.0 { println!("{}", i); continue 'a; } } c[0] = 5.0; if i == 3 { break 'a; } } println!("{:?}", audio);
}
