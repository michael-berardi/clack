# color

Text styles for the terminal. Each style is a function that wraps text in escape codes, or returns it unchanged when colors are off.

## Example

```clack
fn main() {
    let on = color::enabled(None);
    println!("{}", color::red("error:", on));
    println!("{}", color::bold("done", on));
    let s = color::green("ok", true);
    println!("{} {}", color::visible_width(s.as_str()), color::strip(s.as_str()));
}
```

With `[dependencies]` set to `color = { path = "../clack/library/color" }`. Output when stdin is a terminal and `NO_COLOR` is not set: the first two lines are colored; the last prints `2 ok`.

## Functions

- `enabled(force: Option<bool>) -> bool`: `Some(true)` and `Some(false)` force it; `None` uses `auto()`.
- `auto() -> bool`: false when `NO_COLOR` is set and not empty, or when stdin is not a terminal.
- `red`, `green`, `yellow`, `blue`, `magenta`, `cyan`, `gray`, `bold`, `dim`, `underline`: `(text: &str, on: bool) -> String`.
- `paint(text, code, on) -> String`: your own code, such as `"38;5;208"`.
- `strip(text: &str) -> String`: removes `ESC [ ... final` sequences.
- `visible_width(text: &str) -> usize`: characters left after `strip`.

## What it does not do

- It cannot tell whether stdout is a terminal. `std::io` only offers `is_tty()` for stdin, so `auto()` uses that.
- Styles do not nest: the reset code after the inner text ends every style.
- Width counts characters. Wide characters (such as CJK) and combining marks are not counted as screen cells.
- It removes only `ESC [` sequences. Other escapes lose the ESC byte only.
