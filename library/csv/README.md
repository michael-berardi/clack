# csv

Reads and writes CSV as RFC 4180 has it. Rows come back as lists of fields, or as maps by the header line.

```
fn main() {
    let text = "name,note\nAda,\"likes \"\"tea\"\", and\nbiscuits\"\nÉmile,\n";
    let rows = csv::parse(text).unwrap();
    println!("rows: {}", rows.len());
    let people = csv::records(text).unwrap();
    println!("{} has note: {}", people[0].get("name").unwrap(), people[0].get("note").unwrap());
    let tabs = csv::parse_with("a\tb\n1\t2\n", '\t').unwrap();
    println!("tab field: {}", tabs[1][1]);
    let semi = csv::records_with("x;y\n1;2\n", ';').unwrap();
    println!("semicolon y: {}", semi[0].get("y").unwrap());
    print!("{}", csv::write(&rows));
    match csv::records("a,b\n1\n") {
        Ok(_) => println!("no error"),
        Err(e) => println!("error: {}", e),
    }
}
```

Output:

```
rows: 3
Ada has note: likes "tea", and
biscuits
tab field: 2
semicolon y: 2
name,note
Ada,"likes ""tea"", and
biscuits"
Émile,
error: line 2: 1 fields, but the header has 2
```

## Functions

- `parse(text) -> Result<Vec<Vec<String>>, String>`: comma separated rows.
- `parse_with(text, sep)`: the same with another separator, such as `'\t'` or `';'`.
- `records(text) -> Result<Vec<Map<String, String>>, String>`: one map per row, keyed by the header line.
- `records_with(text, sep)`: the same with another separator.
- `write(&rows) -> String`: rows as text, one line per row, each ending in `\n`.
- `write_with(&rows, sep) -> Result<String, String>`: the same with another separator.

Fields are quoted only when they hold the separator, a quote, or a line break.
Reading accepts quoted fields, doubled quotes, line breaks inside quotes, CRLF and LF, and a leading byte order mark.

## Errors

Every error names the line where the row starts or where the fault is: a quote that is never closed, a quote inside an unquoted field, text after a closing quote, a row with another number of fields than the header (`records` only), a repeated column name. The separator must be a printable ASCII character or a tab, and not a quote.

## What it does not do

- `parse` does not check that all rows have the same length.
- A blank line is a row with one empty field.
- A lone CR is a line break; it is not an error.
- Writing uses LF, not CRLF.
- It reads the whole text at once, not a stream.
