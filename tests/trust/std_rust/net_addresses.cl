use std::collections::{BTreeSet, HashMap};
use std::net::{AddrParseError, IpAddr, Ipv4Addr, Ipv6Addr, SocketAddr, SocketAddrV4, SocketAddrV6, ToSocketAddrs};
use std::str::FromStr;

fn v4(s: &str) {
    match s.parse::<Ipv4Addr>() {
        Ok(a) => println!("{:?} {} {:?} {} {} {} {} {} {} {} {} {}", s, a, a.octets(), a.is_unspecified(), a.is_loopback(), a.is_private(), a.is_link_local(), a.is_multicast(), a.is_broadcast(), a.is_documentation(), a.to_ipv6_compatible(), a.to_ipv6_mapped()),
        Err(e) => println!("{:?} {} {:?}", s, e, e),
    }
}
fn v6(s: &str) {
    match s.parse::<Ipv6Addr>() {
        Ok(a) => println!("{:?} {} {:?} {} {} {} {} {} {:?} {:?} {}", s, a, a.segments(), a.is_unspecified(), a.is_loopback(), a.is_multicast(), a.is_unique_local(), a.is_unicast_link_local(), a.to_ipv4(), a.to_ipv4_mapped(), a.to_canonical()),
        Err(e) => println!("{:?} {} {:?}", s, e, e),
    }
}
fn ip(s: &str) {
    match s.parse::<IpAddr>() {
        Ok(IpAddr::V4(a)) => println!("{:?} four {} {}", s, a, a.is_loopback()),
        Ok(IpAddr::V6(a)) => println!("{:?} six {} {}", s, a, a.is_loopback() || a.to_ipv4_mapped().is_some_and(|m| m.is_loopback())),
        Err(e) => println!("{:?} {} {:?}", s, e, e),
    }
}
fn socket(s: &str) {
    match s.parse::<SocketAddr>() {
        Ok(a) => println!("{:?} {} {:?} {} {} {} {}", s, a, a, a.ip(), a.port(), a.is_ipv4(), a.is_ipv6()),
        Err(e) => println!("{:?} {} {:?}", s, e, e),
    }
    match SocketAddrV4::from_str(s) { Ok(a) => println!("  four {} {}", a.ip(), a.port()), Err(e) => println!("  {}", e) }
    match SocketAddrV6::from_str(s) { Ok(a) => println!("  six {} {} {} {}", a.ip(), a.port(), a.flowinfo(), a.scope_id()), Err(e) => println!("  {}", e) }
}
fn public_ip(ip: IpAddr) -> bool {
    match ip {
        IpAddr::V4(a) => { let [a, b, c, _] = a.octets(); !(a == 0 || a == 10 || a == 127 || a >= 224 || (a == 100 && (64..=127).contains(&b)) || (a == 203 && b == 0 && c == 113)) }
        IpAddr::V6(a) => { let s = a.segments(); (s[0] & 0xe000) == 0x2000 && s[0] != 0x2002 }
    }
}
fn literal_ip(host: &str) -> Option<IpAddr> { host.trim_matches(['[', ']']).parse().ok() }
fn first<A: ToSocketAddrs>(a: A) -> String {
    match a.to_socket_addrs() { Ok(mut all) => match all.next() { Some(x) => x.to_string(), None => "none".to_string() }, Err(e) => format!("{} {:?} {:?}", e, e.kind(), e) }
}
fn read(s: &str) -> Result<IpAddr, AddrParseError> { let a: Ipv4Addr = s.parse()?; Ok(IpAddr::V4(a)) }

fn main() {
    for s in ["1.2.3.4", "0.0.0.0", "127.9.9.9", "10.0.0.1", "172.16.0.1", "172.32.0.1", "192.168.3.4", "169.254.1.1", "224.0.0.1", "240.0.0.1", "255.255.255.255", "192.0.2.1",
        "198.51.100.7", "203.0.113.9", "", "1.2.3", "1.2.3.4.5", "1.2.3.256", "01.2.3.4", "1.2.3.0004", " 1.2.3.4", "1.2.3.4 ", "a.b.c.d", "1..2.3", "1.2.3.+4"] { v4(s); }
    for s in ["::", "::1", "1::", "2001:db8::1", "2001:0db8:0000:0000:0001:0000:0000:0001", "1:0:0:2:0:0:0:3", "1:0:2:3:4:5:6:7", "1:2:3:4:5:6:7:8", "::ffff:127.0.0.1", "::ffff:7f00:1", "::1.2.3.4",
        "1:2:3:4:5:6:1.2.3.4", "64:ff9b::1.2.3.4", "fe80::1", "fc00::1", "fd12:3456::", "ff02::1", "FE80::ABCD", "::ffff:0:0", "1:2:3:4:5:6:7::", "::2:3:4:5:6:7:8", "1::3:4:5:6:7:8", "0:0:1::",
        "", ":", ":::", "1:2:3:4:5:6:7", "1:2:3:4:5:6:7:8:9", "12345::", "g::", "::1::", "1:2:3:4:5:6:7:1.2.3.4", "::1.2.3", "fe80::1%3", "[::1]", "1:2:3:4:5:6:7:8::"] { v6(s); }
    for s in ["127.0.0.1", "::1", "::ffff:127.0.0.1", "localhost", "", "8.8.8.8", "1.2.3.4:5"] { ip(s); }
    for s in ["127.0.0.1:80", "127.0.0.1", "[::1]:443", "[fe80::1%7]:22", "[::1]", "::1:80", "1.2.3.4:65536", "1.2.3.4:", "1.2.3.4:00080", "[::ffff:1.2.3.4]:1", "localhost:80", "[1.2.3.4]:80", "[::1%]:1", "[::1%4294967296]:1"] { socket(s); }

    let a = Ipv4Addr::new(192, 168, 0, 7);
    let b = Ipv6Addr::new(0x2001, 0xdb8, 0, 0, 1, 0, 0, 1);
    println!("{} {} {}", Ipv4Addr::LOCALHOST, Ipv4Addr::UNSPECIFIED, Ipv4Addr::BROADCAST);
    println!("{} {} {} {}", Ipv6Addr::LOCALHOST, Ipv6Addr::UNSPECIFIED, Ipv4Addr::BITS, Ipv6Addr::BITS);
    println!("[{:>15}] [{:<15}] [{:^15}] [{:>20}] [{:15?}]", a, a, a, b, a);
    println!("{} {}", u32::from(a), Ipv4Addr::from(3232235527u32));
    println!("{} {}", a.to_bits(), Ipv4Addr::from_bits(1));
    println!("{} {} {}", Ipv4Addr::from([1, 2, 3, 4]), Ipv6Addr::from([1u16, 2, 3, 4, 5, 6, 7, 8]), Ipv6Addr::from([0u8, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]));
    println!("{:?}", b.octets());
    let c: IpAddr = a.into();
    let d = IpAddr::from(b);
    println!("{} {} {} {}", c, d, c < d, c == a);
    println!("{:?} {:?}", IpAddr::from([9, 8, 7, 6]), c.max(d));
    println!("{} {} {}", a & Ipv4Addr::new(255, 255, 0, 0), a | Ipv4Addr::new(0, 0, 9, 0), !a);
    println!("{:?}", a.cmp(&Ipv4Addr::LOCALHOST));
    println!("{} {} {} {}", d.is_ipv4(), d.is_ipv6(), c.is_ipv4(), IpAddr::V4(Ipv4Addr::LOCALHOST).is_loopback());
    println!("{} {} {}", c.is_multicast(), c.is_unspecified(), IpAddr::V6(Ipv4Addr::LOCALHOST.to_ipv6_mapped()).to_canonical());

    let mut s = SocketAddr::new(c, 8080);
    println!("{} {}", s, s.ip());
    s.set_port(9);
    println!("{}", s);
    s.set_ip(d);
    println!("{} {:?} [{:>30}]", s, s, s);
    let mut six = SocketAddrV6::new(b, 1, 2, 3);
    println!("{} {} {}", six, six.flowinfo(), six.scope_id());
    six.set_scope_id(0); six.set_port(77); six.set_flowinfo(5); six.set_ip(Ipv6Addr::LOCALHOST);
    println!("{} {}", six, SocketAddr::V6(six));
    let mut four = SocketAddrV4::new(a, 1);
    four.set_port(2); four.set_ip(Ipv4Addr::LOCALHOST);
    println!("{} {}", four, SocketAddr::from(four));
    println!("{}", SocketAddr::from(([127, 0, 0, 1], 3000)));
    println!("{}", SocketAddr::from((a, 3000)));
    match s { SocketAddr::V4(x) => println!("four {}", x.ip()), SocketAddr::V6(x) => println!("six {}", x.ip()) }

    let mut seen: HashMap<IpAddr, u32> = HashMap::new();
    for x in ["1.1.1.1", "::1", "1.1.1.1", "::2", "0:0:0:0:0:0:0:1"] { *seen.entry(x.parse().unwrap()).or_insert(0) += 1; }
    println!("{:?} {:?} {}", seen.get(&IpAddr::V6(Ipv6Addr::LOCALHOST)), seen.get(&"1.1.1.1".parse::<IpAddr>().unwrap()), seen.len());
    let sorted: BTreeSet<SocketAddr> = ["[::1]:1", "2.2.2.2:1", "1.1.1.1:9", "1.1.1.1:2"].iter().map(|x| x.parse().unwrap()).collect();
    println!("{:?}", sorted);
    let mut all: Vec<Ipv4Addr> = vec!["9.9.9.9".parse().unwrap(), Ipv4Addr::new(1, 1, 1, 1), a];
    all.sort();
    println!("{:?}", all);

    println!("{} {} {}", public_ip("8.8.8.8".parse().unwrap()), public_ip("10.1.1.1".parse().unwrap()), public_ip("2606:4700::1111".parse().unwrap()));
    println!("{:?} {:?} {:?}", literal_ip("[::1]"), literal_ip("1.2.3.4"), literal_ip("example.com"));
    println!("{:?} {:?}", read("1.2.3.4"), read("x"));

    println!("{}", first("127.0.0.1:80"));
    println!("{}", first("[::1]:80".to_string()));
    println!("{}", first(("10.0.0.1", 443)));
    println!("{}", first(("10.0.0.2".to_string(), 443)));
    println!("{} {}", first((c, 1)), first((a, 2)));
    println!("{} {}", first((b, 3)), first(s));
    println!("{}", first(&s));
    println!("{}", first(&[s, SocketAddr::from(four)][..]));
    println!("{}", first(vec![SocketAddr::from(four)].as_slice()));
    println!("{}", first("nothing"));
    println!("{}", first("host:port"));
    println!("{}", first("host:70000"));
    let named: Vec<SocketAddr> = ("localhost", 81).to_socket_addrs().unwrap().filter(|a| a.is_ipv4()).collect();
    println!("{:?}", named);
}
