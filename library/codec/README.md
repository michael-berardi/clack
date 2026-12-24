# codec

Lives in library/encoding; the package is `codec` because the standard library owns the name `encoding`.

URL-safe base64 and UUIDs. Standard base64 and hex are already `std::encoding::base64` and `std::encoding::hex`.

```
let token = codec::url_encode(&codec::random_bytes(32).unwrap());
let id = codec::uuid_v4();
```

## Functions

- `url_encode(&bytes)`, `url_decode(text)` (no padding), `url_decode_padded(text)`.
- `uuid_v4()`, `uuid_v4_simple()`, `uuid_parse(text)`, `uuid_version(text)`.
- `random_bytes(n)`: from the operating system.

## Does not do

- Only version 4 UUIDs are made.
