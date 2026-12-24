// BufRead by its parts: `fill_buf` and `consume`, in generic functions, through `&mut` and `dyn`, and for a reader of the program's own.
use std::io::{self, BufRead, BufReader, Cursor, Read, Write};

fn frame<R: BufRead>(reader: &mut R, most: usize) -> io::Result<Option<Vec<u8>>> {
    fn drop_rest(reader: &mut impl BufRead) -> io::Result<()> {
        loop {
            let chunk = reader.fill_buf()?;
            if chunk.is_empty() {
                return Ok(());
            }
            match chunk.iter().position(|&b| b == b'\n') {
                Some(at) => {
                    reader.consume(at + 1);
                    return Ok(());
                }
                None => {
                    let n = chunk.len();
                    reader.consume(n);
                }
            }
        }
    }
    let mut all: Vec<u8> = Vec::new();
    loop {
        let chunk = reader.fill_buf()?;
        if chunk.is_empty() {
            return Ok(if all.is_empty() { None } else { Some(all) });
        }
        match chunk.iter().position(|&b| b == b'\n') {
            Some(at) => {
                all.extend_from_slice(&chunk[..=at]);
                reader.consume(at + 1);
                return Ok(Some(all));
            }
            None => {
                let n = chunk.len();
                let over = n > most.saturating_sub(all.len());
                if !over {
                    all.extend_from_slice(chunk);
                }
                reader.consume(n);
                if over {
                    drop_rest(reader)?;
                    return Ok(Some(b"too large".to_vec()));
                }
            }
        }
    }
}

struct Slow {
    text: Vec<u8>,
    at: usize,
    piece: usize,
}
impl Read for Slow {
    fn read(&mut self, out: &mut [u8]) -> io::Result<usize> {
        let n = self.piece.min(out.len()).min(self.text.len() - self.at);
        out[..n].copy_from_slice(&self.text[self.at..self.at + n]);
        self.at += n;
        Ok(n)
    }
}

struct Letters {
    left: Vec<u8>,
}
impl Read for Letters {
    fn read(&mut self, out: &mut [u8]) -> io::Result<usize> {
        let n = {
            let from = self.fill_buf()?;
            let n = from.len().min(out.len());
            out[..n].copy_from_slice(&from[..n]);
            n
        };
        self.consume(n);
        Ok(n)
    }
}
impl BufRead for Letters {
    fn fill_buf(&mut self) -> io::Result<&[u8]> {
        Ok(&self.left)
    }
    fn consume(&mut self, n: usize) {
        self.left.drain(..n);
    }
}

fn count(from: &mut dyn BufRead) -> io::Result<usize> {
    let mut n = 0;
    loop {
        let used = from.fill_buf()?.len();
        if used == 0 {
            return Ok(n);
        }
        n += used;
        from.consume(used);
    }
}

fn read_all(from: &mut dyn Read) -> io::Result<String> {
    let mut s = String::new();
    from.read_to_string(&mut s)?;
    Ok(s)
}
fn say<W: Write>(to: &mut W, what: &str) -> io::Result<()> {
    writeln!(to, "{what}")?;
    to.flush()
}
fn say_dyn(to: &mut dyn Write, what: &str) -> io::Result<()> {
    write!(to, "{}", what)
}

fn main() -> io::Result<()> {
    let text = b"one\ntwo two\na line that is longer than most\nlast".to_vec();
    let mut r = BufReader::with_capacity(4, Slow { text: text.clone(), at: 0, piece: 3 });
    while let Some(line) = frame(&mut r, 12)? {
        println!("{:?}", String::from_utf8_lossy(&line));
    }
    let mut c = Cursor::new(text.clone());
    println!("{}", c.fill_buf()?.len());
    c.consume(4);
    println!("{:?}", c.fill_buf()?.first());
    println!("{}", c.position());
    let mut line = String::new();
    c.read_line(&mut line)?;
    println!("{line:?}");
    println!("{}", count(&mut c)?);
    let mut l = Letters { left: b"ab\ncd\nef".to_vec() };
    println!("{:?}", frame(&mut l, 100)?.map(|b| b.len()));
    let mut s = String::new();
    println!("{} {:?}", l.read_line(&mut s)?, s);
    println!("{:?}", read_all(&mut l)?);
    for line in (Letters { left: b"x\r\ny\nz".to_vec() }).lines() {
        println!("{}", line?);
    }
    let mut part = Cursor::new("first second").take(7);
    println!("{}", part.fill_buf()?.len());
    part.consume(5);
    println!("{:?}", part.fill_buf()?);
    println!("{}", part.limit());
    let c = Cursor::new(vec![1u8, 2]);
    println!("{:?} {}", c.clone(), c.position());
    let mut out: Vec<u8> = Vec::new();
    say(&mut out, "to a list")?;
    say_dyn(&mut out, "and dyn")?;
    println!("{:?}", String::from_utf8(out).unwrap());
    Ok(())
}
