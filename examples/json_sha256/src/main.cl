fn main() {
    let raw = "{\"z\": 1, \"a\": [true, null, \"hello\"]}";
    let val = std::json::parse(raw).unwrap();
    let canon = std::json::stringify_canonical(val);
    let digest = std::crypto::sha256::str(canon);
    println!("canonical: {}", canon);
    println!("sha256:    {}", digest);
}

#[test]
fn test_nist_sha256_and_canonical_json() {
    assert_eq!(
    std::crypto::sha256::str(""),
    "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
    );
    assert_eq!(
    std::crypto::sha256::str("abc"),
    "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
    );
    let j = std::json::parse("{\"b\":2,\"a\":1}").unwrap();
    assert_eq!(std::json::stringify_canonical(j), "{\"a\":1,\"b\":2}");
}
