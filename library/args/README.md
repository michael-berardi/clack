# args

Reads command-line arguments. You describe the flags, options and positional arguments once. The parser checks the arguments and gives you the results by name. It can also print the help text.

## Example

```clack
fn main() {
    let mut p = args::new("greet", "Greets people.");
    p.flag("loud", "l", "Shout.");
    p.option("name", "n", "NAME", "Who to greet.", true);
    p.positional("greeting", "The word to use.", false);
    match p.parse_env() {
        Ok(m) => {
            println!("loud={} name={}", m.flag("loud"), m.value("name").unwrap());
            println!("greeting={}", m.value("greeting").unwrap_or(String::from("hello")));
        }
        Err(e) => println!("error: {}", e),
    }
}
```

`greet -l --name=Ann hi` prints `loud=true name=Ann` and `greeting=hi`. `greet --nme x` prints `error: unknown option --nme; did you mean --name?`.

## Accepted

`--name value`, `--name=value`, `-n value`, `-nvalue`, `-abc` (joined short flags, the last may take a value), `--` (everything after it is positional), `-` (positional), repeated options and flags.

## Functions

- `args::new(prog, about) -> Parser`
- `Parser.flag(name, short, help)`: no value. Use `""` for no short name.
- `Parser.option(name, short, meta, help, required)`: takes a value; `meta` is its name in the help.
- `Parser.positional(name, help, required)`: filled in the order declared.
- `Parser.rest(name, help, required)`: takes all remaining positionals; declare it last.
- `Parser.parse(&Vec<String>) -> Result<Matches, String>`: arguments without the program name.
- `Parser.parse_env() -> Result<Matches, String>`: reads `std::env::args()` and skips the first.
- `Parser.help() -> String`
- `Matches.flag(name) -> bool`, `count(name) -> usize`, `value(name) -> Option<String>` (the last one given), `values(name) -> Vec<String>`.

Positionals are found by their name too. Names must be unique; `parse` returns an error if one is declared twice.

## What it does not do

- No `--help` of its own: declare a flag `help` and print `Parser.help()`.
- No numbers or types: values are strings.
- A value is whatever follows the option, even if it starts with `-`.
- Negative numbers such as `-5` are read as options; put them after `--`.
- No subcommands, no `-n=value` (the value would be `=value`), no environment fallbacks.
- Help columns line up by bytes, so names with non-ASCII letters may be off by a space.
