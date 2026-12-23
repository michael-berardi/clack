# glob

Matches file paths against patterns written like shell and `.gitignore` patterns, and lists the files in a folder that match.

## Example

```
fn main() {
    println!("{}", glob::matches("src/**/*.{rs,toml}", "src/a/b/lib.rs").unwrap()); // true
    let paths = vec!["a.rs".to_string(), "b.md".to_string()];
    for f in glob::filter("*.rs", &paths).unwrap() {
        println!("{}", f); // a.rs
    }
    for f in glob::walk(".", "**/*.rs").unwrap() {
        println!("{}", f);
    }
}
```

## Pattern

- `*` any run of characters except `/`. `?` one character except `/`.
- `[abc]`, `[a-z]`, `[!a]` or `[^a]`: one character from or not from the set. `]` first, or `-` first or last, is itself.
- `**` as a whole folder name: `**/x` matches `x` in any folder, `a/**/b` has any number of folders between, `a/**` matches everything below `a`. Elsewhere it acts like `*`.
- `{a,b}` alternatives, which may be nested and empty (`x{,y}`).
- `\` makes the next character plain.
- Paths use `/`. Matching is by whole character, so non-ASCII text works.

## Functions

- `matches(pattern, path) -> Result<bool, String>`: the pattern must match the whole path.
- `compile(pattern) -> Result<Pattern, String>` and `is_match(&Pattern, path) -> bool`: compile once, match many times.
- `filter(pattern, &Vec<String>) -> Result<Vec<String>, String>`: the paths that match, in their order.
- `walk(folder, pattern) -> Result<Vec<String>, String>`: files below `folder` whose path relative to it matches, sorted. Links are skipped.

Errors name the position of an open `[` or `{`, a backwards range such as `[z-a]`, and a final `\`. A stray `}` or `,` outside braces is plain text.

Matching takes time in proportion to path length times pattern length. `a*a*a*a*a*b` against 10,000 letters `a` is instant.

## Does not do

- No `!` to negate a whole pattern, and no rule that `*` skips names starting with a dot.
- No case-insensitive matching.
- `walk` returns files only, never folders, and reads every folder below the start.
- Link detection compares real paths, because `std::fs` has no link test.
