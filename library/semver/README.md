# semver

Reads, prints, orders and bumps version numbers written as Semantic Versioning 2.0.0.

## Example

```
let a = semver::parse("1.0.0-rc.1").unwrap();
let b = semver::parse("1.0.0").unwrap();
println!("{}", semver::compare(&a, &b));                       // -1
println!("{}", semver::to_text(&semver::next_minor(&b).unwrap())); // 1.1.0
```

## Functions

- `parse(text) -> Result<Version, String>`: reads `major.minor.patch[-pre][+build]`. The error names the part at fault.
- `to_text(&v) -> String`: prints the version, with pre-release and build parts.
- `compare(&a, &b) -> i64`: -1, 0 or 1, in the order the specification gives. Build parts are ignored.
- `next_major`, `next_minor`, `next_patch`: the next version. They clear lower numbers, pre-release and build.
- `is_compatible(&base, &candidate) -> bool`: true when `candidate` is not older than `base` and has the same major, or the same minor while major is 0.
- `newest(&list) -> Option<usize>`: index of the highest version in a `Vec<Version>`.

A `Version` has `major`, `minor`, `patch` (`i64`), `pre` and `build` (`Vec<String>`).

## Does not do

- No ranges such as `^1.2` or `>=1.0`.
- Numbers above 18 digits are an error. A leading `v` or spaces are an error.
