// Derived from Anthropic Rattle's bank example (Apache-2.0), adapted for Clack.

struct Account {
    id: i64,
    owner: String,
    cents: i64,
}

#[total]
fn format_dollars(cents: i64) -> String
    requires { cents >= 0 }
{
    let whole = cents / 100;
    let rem = cents % 100;
    if rem < 10 {
        format!("{}.0{}", whole, rem)
    } else {
        format!("{}.{}", whole, rem)
    }
}

fn transfer(from_cents: i64, to_cents: i64, amount: i64) -> Result<i64, String> {
    if amount < 0 {
        return Err("negative transfer amount");
    }
    if from_cents < amount {
        return Err(format!(
        "insufficient funds: needed {} but had {}",
        format_dollars(amount),
        format_dollars(from_cents)
        ));
    }
    Ok(to_cents + amount)
}

fn main() {
    let ines = Account {
        id: 1, owner: "Ines", cents: 12050
    };
    let tomas = Account {
        id: 2, owner: "Tomas", cents: 3000
    };
    let r1 = transfer(ines.cents, tomas.cents, 2525);
    assert!(r1.is_ok());
    println!("{} -> {}: new balance ${}", ines.owner, tomas.owner, format_dollars(r1.unwrap()));
    let r2 = transfer(tomas.cents, ines.cents, 90000);
    assert!(r2.is_err());
    println!("blocked overdraft: ok");
}

#[test]
fn test_bank_transfers() {
    assert_eq!(format_dollars(12050), "120.50");
    assert_eq!(format_dollars(5), "0.05");
    assert_eq!(transfer(1000, 500, 250).unwrap(), 750);
    assert!(transfer(100, 500, 250).is_err());
}
