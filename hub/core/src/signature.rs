//! The ed25519 signature of the catalog (Bible B20, II.4). The release signs the exact bytes of
//! NULL-JSFX-Catalog.json with a key kept only in the secret of the GitHub environment
//! "release" (tools/catalog_sign.py, tools/release_catalog.sh) and attaches the signature as
//! NULL-JSFX-Catalog.json.sig. The Hub knows the public keys of hub/catalog-keys.txt, built in.
//! While that file holds no key the Hub takes the catalog as before; once it holds one, a
//! catalog without a good signature from one of them is refused, so a catalog or release
//! changed by someone who cannot use that secret is never installed from.

use ed25519_dalek::{Signature, VerifyingKey};

/// The signature's asset name, next to the catalog in the same release.
pub const SIG_FILE: &str = "NULL-JSFX-Catalog.json.sig";

const KEYS_FILE: &str = include_str!("../../catalog-keys.txt");
const SIG_PREFIX: &str = "ed25519 ";

/// The public keys built into this Hub. With NULL_JSFX_HUB_RELEASES set (a test server, which
/// already decides everything the Hub downloads), NULL_JSFX_HUB_CATALOG_KEYS may stand in for
/// them: public key lines separated by `;`.
pub fn keys() -> Result<Vec<[u8; 32]>, String> {
    if std::env::var_os("NULL_JSFX_HUB_RELEASES").is_some() {
        if let Ok(list) = std::env::var("NULL_JSFX_HUB_CATALOG_KEYS") {
            return parse_keys(&list.replace(';', "\n"));
        }
    }
    parse_keys(KEYS_FILE)
}

/// Public keys from lines of `ssh-ed25519 AAAA... comment` (or a bare base64 key); `#` starts
/// a comment line.
pub fn parse_keys(text: &str) -> Result<Vec<[u8; 32]>, String> {
    let mut keys = Vec::new();
    for line in text.lines().map(str::trim).filter(|l| !l.is_empty() && !l.starts_with('#')) {
        keys.push(parse_key(line).ok_or_else(|| format!("not an ed25519 public key: {line}"))?);
    }
    Ok(keys)
}

fn parse_key(line: &str) -> Option<[u8; 32]> {
    let mut parts = line.split_whitespace();
    let first = parts.next()?;
    if first == "ssh-ed25519" {
        let blob = base64(parts.next()?)?;
        // string "ssh-ed25519", string <32 bytes>
        let (kind, rest) = ssh_string(&blob)?;
        let (key, rest) = ssh_string(rest)?;
        return (kind == b"ssh-ed25519" && rest.is_empty()).then(|| key.try_into().ok()).flatten();
    }
    base64(first)?.try_into().ok()
}

fn ssh_string(b: &[u8]) -> Option<(&[u8], &[u8])> {
    let n = u32::from_be_bytes(b.get(..4)?.try_into().ok()?) as usize;
    let body = b.get(4..4 + n)?;
    Some((body, &b[4 + n..]))
}

/// Standard base64 with padding, as Python's base64 module writes it.
fn base64(s: &str) -> Option<Vec<u8>> {
    let s = s.trim().as_bytes();
    if s.len() % 4 != 0 {
        return None;
    }
    let val = |c: u8| -> Option<u32> {
        Some(match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' => 62,
            b'/' => 63,
            _ => return None,
        } as u32)
    };
    let mut out = Vec::with_capacity(s.len() / 4 * 3);
    for (i, chunk) in s.chunks(4).enumerate() {
        let last = i == s.len() / 4 - 1;
        let pad = chunk.iter().rev().take_while(|&&c| c == b'=').count();
        if pad > 2 || (pad > 0 && !last) {
            return None;
        }
        let mut n = 0u32;
        for &c in &chunk[..4 - pad] {
            n = (n << 6) | val(c)?;
        }
        n <<= 6 * pad as u32;
        let bytes = n.to_be_bytes();
        out.extend_from_slice(&bytes[1..4 - pad]);
    }
    Some(out)
}

/// Checks `sig` (the text of NULL-JSFX-Catalog.json.sig, or None when the release has none)
/// on the exact bytes of the catalog against `keys`. No keys: nothing to check.
pub fn check(catalog: &[u8], sig: Option<&str>, keys: &[[u8; 32]]) -> Result<(), String> {
    if keys.is_empty() {
        return Ok(());
    }
    let sig = sig.ok_or(SIG_MISSING)?;
    let raw = sig
        .trim()
        .strip_prefix(SIG_PREFIX)
        .and_then(base64)
        .and_then(|b| <[u8; 64]>::try_from(b).ok())
        .ok_or(SIG_UNREADABLE)?;
    let signature = Signature::from_bytes(&raw);
    for key in keys {
        if let Ok(k) = VerifyingKey::from_bytes(key) {
            if k.verify_strict(catalog, &signature).is_ok() {
                return Ok(());
            }
        }
    }
    Err(SIG_BAD.into())
}

// the window shows these in Greek by their exact text (hub/ui/i18n.js)
pub const SIG_MISSING: &str = "The latest release has no signature on its catalog, so the Hub does not use it. Try again later.";
pub const SIG_UNREADABLE: &str = "The signature of the latest release's catalog cannot be read, so the Hub does not use it.";
pub const SIG_BAD: &str = "The catalog of the latest release is not signed by NULL JSFX, so the Hub does not use it. If a release came out just now, try again in a few minutes.";

#[cfg(test)]
mod tests {
    use super::*;

    // RFC 8032 7.1 test 1's public key; the signature on CATALOG is the one
    // tests/catalog_sign_test.py makes with its secret key (the same bytes in Python and Rust)
    const PUBLIC: &str = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAINdamAGCsQq31Uv+08lkBzoO4XLz2qYjJa8CGmj3B1Ea test";
    const CATALOG: &[u8] = b"{\"layout\": 1, \"version\": \"4.7\"}\n";
    const SIG: &str = "ed25519 VhY8VlL2tKT2IMu61UTaQbYogyqHoiqDgUXBXFxjw0Z72gQ2ELWnulcQ9HqWQyc/S5u/g4DxM4jrCiZj2CzMDw==\n";

    fn key() -> Vec<[u8; 32]> {
        parse_keys(PUBLIC).unwrap()
    }

    #[test]
    fn rfc_key_parses() {
        let k = key();
        assert_eq!(k.len(), 1);
        assert_eq!(k[0][..4], [0xd7, 0x5a, 0x98, 0x01]);
        // a bare base64 key is the same key
        assert_eq!(parse_keys("11qYAYKxCrfVS/7TyWQHOg7hcvPapiMlrwIaaPcHURo=").unwrap(), k);
    }

    #[test]
    fn shared_vector() {
        assert_eq!(check(CATALOG, Some(SIG), &key()), Ok(()));
    }

    #[test]
    fn refused() {
        let k = key();
        assert!(check(b"{\"layout\": 1, \"version\": \"4.8\"}\n", Some(SIG), &k).is_err(), "changed catalog");
        assert!(check(CATALOG, None, &k).is_err(), "no signature");
        assert!(check(CATALOG, Some("ed25519 AAAA"), &k).is_err(), "short signature");
        assert!(check(CATALOG, Some(&SIG.replace("ed25519", "rsa")), &k).is_err(), "other prefix");
        let mut other = k[0];
        other[0] ^= 1;
        assert!(check(CATALOG, Some(SIG), &[other]).is_err(), "other key");
        // one good key among several is enough
        assert_eq!(check(CATALOG, Some(SIG), &[other, k[0]]), Ok(()));
    }

    #[test]
    fn no_keys_no_check() {
        assert_eq!(check(b"anything", None, &[]), Ok(()));
    }

    #[test]
    fn built_in_file_parses() {
        assert!(parse_keys(KEYS_FILE).is_ok());
        assert!(parse_keys("ssh-ed25519 !!!").is_err());
        assert!(parse_keys("# only a comment\n\n").unwrap().is_empty());
    }

    #[test]
    fn base64_strict() {
        assert_eq!(base64("TWFu").unwrap(), b"Man");
        assert_eq!(base64("TWE=").unwrap(), b"Ma");
        assert_eq!(base64("TQ==").unwrap(), b"M");
        assert!(base64("TQ=").is_none());
        assert!(base64("T===").is_none());
        assert!(base64("TQ==TWFu").is_none());
        assert!(base64("TW-u").is_none());
    }
}
