# keychain

Reads, saves and deletes passwords and secrets in the macOS Keychain, by service and account. macOS only.

Items are the same ones the Rust `keyring` crate (3.x, `apple-native`) makes: generic passwords in the user's default keychain.

## Example

```
keychain::set("com.example.app", "access-key", "s3cret").unwrap();
if let Some(value) = keychain::get("com.example.app", "access-key").unwrap() {
    println!("{}", value.len());
}
keychain::delete("com.example.app", "access-key").unwrap();
```

## Functions

- `get(service, account) -> Result<Option<String>, String>`: `None` when there is no such item.
- `set(service, account, password) -> Result<(), String>`: makes the item or replaces what it holds.
- `delete(service, account) -> Result<bool, String>`: `false` when there was none.
- `get_secret` and `set_secret`: the same with `Vec<u8>`.
- `login()` and `at(path)`: a `Keychain` with these five as methods, on the default keychain or on one keychain file.

Errors name the service, the account and the system's status, never the secret.

## Good to know

- macOS decides by code signature who may read an item without asking. A program that takes over items from an older one must be signed with the same team and identifier, or the user is asked.
- An empty service or account is refused, because the system reads it as "any".
- It uses the `SecKeychain` calls, which Apple marks deprecated. They are what reads the login keychain's file items.
- The tests make their own keychain file with `/usr/bin/security` and delete it.
