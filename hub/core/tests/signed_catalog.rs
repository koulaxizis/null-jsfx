//! The signed catalog (Bible B20) through fetch_catalog, against a local server with the layout
//! of GitHub releases. Its own test binary: it sets NULL_JSFX_HUB_RELEASES and
//! NULL_JSFX_HUB_CATALOG_KEYS, which the tests of flow.rs must not see.

use ed25519_dalek::{Signer, SigningKey};
use null_hub_core::{signature, Hub};
use std::collections::BTreeMap;
use std::io::{BufRead, BufReader, Write};
use std::net::TcpListener;
use std::path::Path;
use std::sync::{Arc, Mutex};

type Files = Arc<Mutex<BTreeMap<String, Vec<u8>>>>;

fn serve(files: Files) -> String {
    let listener = TcpListener::bind("127.0.0.1:0").unwrap();
    let base = format!("http://{}", listener.local_addr().unwrap());
    std::thread::spawn(move || {
        for stream in listener.incoming() {
            let mut stream = stream.unwrap();
            let mut reader = BufReader::new(stream.try_clone().unwrap());
            let mut line = String::new();
            reader.read_line(&mut line).unwrap();
            loop {
                let mut h = String::new();
                if reader.read_line(&mut h).unwrap() == 0 || h == "\r\n" {
                    break;
                }
            }
            let path = line.split_whitespace().nth(1).unwrap_or("/").to_string();
            let _ = match files.lock().unwrap().get(&path).cloned() {
                Some(b) => {
                    let _ = write!(stream, "HTTP/1.1 200 OK\r\nContent-Length: {}\r\nConnection: close\r\n\r\n", b.len());
                    stream.write_all(&b)
                }
                None => write!(stream, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"),
            };
        }
    });
    base
}

fn b64(b: &[u8]) -> String {
    const A: &[u8] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut out = String::new();
    for c in b.chunks(3) {
        let n = (c[0] as u32) << 16 | (*c.get(1).unwrap_or(&0) as u32) << 8 | *c.get(2).unwrap_or(&0) as u32;
        for i in 0..4 {
            out.push(if i <= c.len() { A[(n >> (18 - 6 * i) & 63) as usize] as char } else { '=' });
        }
    }
    out
}

const CATALOG: &str = r#"{"schema":1,"version":"9.1","repo":"x","packages":{"jsfx":"a.zip","native":{}},"hub":{"version":"9.1"},"plugins":[]}"#;

fn fetch(data: &Path) -> Result<String, String> {
    Hub::open(data.to_path_buf()).fetch_catalog().map(|c| c.version)
}

#[test]
fn signed_catalog() {
    let tmp = tempfile::tempdir().unwrap();
    let data = tmp.path().join("data");
    let files: Files = Arc::new(Mutex::new(BTreeMap::new()));
    files.lock().unwrap().insert("/latest/download/NULL-JSFX-Catalog.json".into(), CATALOG.as_bytes().to_vec());
    std::env::set_var("NULL_JSFX_HUB_RELEASES", serve(files.clone()));

    let key = SigningKey::from_bytes(&[7u8; 32]);
    let other = SigningKey::from_bytes(&[8u8; 32]);
    let sig_of = |k: &SigningKey, text: &str| format!("ed25519 {}\n", b64(&k.sign(text.as_bytes()).to_bytes()));
    let sig_path = format!("/download/9.1/{}", signature::SIG_FILE);

    // no key known (today's Hubs): the catalog is taken as before, signature or not
    std::env::set_var("NULL_JSFX_HUB_CATALOG_KEYS", "");
    assert_eq!(fetch(&data), Ok("9.1".into()));

    // a key known: no signature, a bad one, another key's and a changed catalog are refused
    std::env::set_var("NULL_JSFX_HUB_CATALOG_KEYS", format!("# test\n;{}", b64(key.verifying_key().as_bytes())));
    assert_eq!(fetch(&data), Err(signature::SIG_MISSING.into()));
    files.lock().unwrap().insert(sig_path.clone(), b"ed25519 nonsense".to_vec());
    assert_eq!(fetch(&data), Err(signature::SIG_UNREADABLE.into()));
    files.lock().unwrap().insert(sig_path.clone(), sig_of(&other, CATALOG).into_bytes());
    assert_eq!(fetch(&data), Err(signature::SIG_BAD.into()));
    files.lock().unwrap().insert(sig_path.clone(), sig_of(&key, &CATALOG.replace("[]", "[ ]")).into_bytes());
    assert_eq!(fetch(&data), Err(signature::SIG_BAD.into()));
    // a refused catalog is not kept: the copy on disk stays the last good one
    let kept = std::fs::read_to_string(data.join("catalog.json")).unwrap();
    assert_eq!(kept, CATALOG);

    // the right signature: taken
    files.lock().unwrap().insert(sig_path.clone(), sig_of(&key, CATALOG).into_bytes());
    assert_eq!(fetch(&data), Ok("9.1".into()));
    // a second key (a key change): either one is enough
    std::env::set_var(
        "NULL_JSFX_HUB_CATALOG_KEYS",
        format!("{};{}", b64(other.verifying_key().as_bytes()), b64(key.verifying_key().as_bytes())),
    );
    assert_eq!(fetch(&data), Ok("9.1".into()));
}

/// The window shows the refusals in Greek by their exact English text.
#[test]
fn refusals_have_their_greek() {
    let i18n = std::fs::read_to_string(Path::new(env!("CARGO_MANIFEST_DIR")).join("../ui/i18n.js")).unwrap();
    for m in [signature::SIG_MISSING, signature::SIG_UNREADABLE, signature::SIG_BAD] {
        assert!(i18n.contains(&format!("{m:?}:")), "hub/ui/i18n.js needs the Greek of {m:?}");
    }
}
