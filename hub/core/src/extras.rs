//! The extras: FX chains, factory presets (those of the VST3 and CLAP too, 4.7), the tablet
//! remote and the Noto Sans font, which come from the JSFX package, and the sounds of Drum Kit and Sample Keys, which come from the Sounds
//! package (4.3 on). They go where the installers put them (installer/). The Rack is a plugin
//! in the catalog (VST3/CLAP only), so the plugin code handles it.

use crate::catalog::{Catalog, Format};
use crate::paths::Targets;
use std::collections::BTreeSet;
use std::path::PathBuf;

pub const CHAINS: &str = "chains";
pub const PRESETS: &str = "presets";
pub const REMOTE: &str = "remote";
pub const FONTS: &str = "fonts";
pub const SOUNDS: &str = "sounds";
pub const ALL: [&str; 5] = [CHAINS, PRESETS, REMOTE, FONTS, SOUNDS];

/// The folders in REAPER's Data folder that Drum Kit (kits) and Sample Keys (instruments) read,
/// the JSFX and the VST3/CLAP alike (native/plugins/sampler/SamplerFiles.hpp). The Sounds
/// package holds them under Data/.
pub const SOUND_DIRS: [&str; 2] = ["null_jsfx_kits", "null_jsfx_keys"];

/// The user's own kits and instruments (user-01 to user-16 in the Kit and Instrument menus):
/// never written over or removed.
fn users_own(name: &str) -> bool {
    name.to_ascii_lowercase().starts_with("user-")
}

/// Where a file of the Sounds package goes, from its path under the package's Data folder
/// ("null_jsfx_kits/swirly.flac"): REAPER's Data folder. None for anything else.
pub fn sound_dest(t: &Targets, rel: &str) -> Option<PathBuf> {
    let (dir, name) = rel.split_once('/')?;
    (SOUND_DIRS.contains(&dir) && crate::catalog::is_file_name(name) && !users_own(name)).then(|| t.reaper.join("Data").join(dir).join(name))
}

/// The kit or instrument a file of the Sounds package belongs to, from its path under the
/// package's Data folder: "null_jsfx_kits/swirly.flac" (or .txt, .json) is "null_jsfx_kits/swirly".
/// None for the folder's CREDITS.md, which comes with any set of its folder.
pub fn sound_set_of(rel: &str) -> Option<String> {
    let (dir, name) = rel.split_once('/')?;
    let (stem, ext) = name.rsplit_once('.')?;
    let id = format!("{dir}/{stem}");
    (matches!(ext, "flac" | "txt" | "json") && crate::catalog::is_sound_set(&id) && !users_own(stem)).then_some(id)
}

/// True when this kit or instrument is here (its audio file is in place).
pub fn sound_set_here(t: &Targets, id: &str) -> bool {
    t.reaper.join("Data").join(format!("{id}.flac")).is_file()
}

/// True when sounds from a Sounds package are here (every set comes with its CREDITS.md), also
/// when an installer or the user put them there.
pub fn sounds_found(t: &Targets) -> bool {
    SOUND_DIRS.iter().any(|d| t.reaper.join("Data").join(d).join("CREDITS.md").is_file())
}

/// The files in the sound folders that are not the user's own: what turning the sounds off takes
/// away when the Hub has no record of them (an installer or the user put them there).
pub fn sound_files_here(t: &Targets) -> Vec<PathBuf> {
    let mut out = Vec::new();
    for d in SOUND_DIRS {
        let Ok(list) = std::fs::read_dir(t.reaper.join("Data").join(d)) else { continue };
        for e in list.flatten() {
            let name = e.file_name().to_string_lossy().into_owned();
            if e.path().is_file() && !users_own(&name) {
                out.push(e.path());
            }
        }
    }
    out.sort();
    out
}

/// A file an extra puts on the computer: (place, path in the JSFX package).
pub type File = (PathBuf, String);

/// The FX chains and the Style Kits' track templates that fit what will be installed: each comes in
/// a JSFX and a GFX version, and each is added when every plugin it uses is installed in that format.
pub fn chain_files(t: &Targets, catalog: &Catalog, installed: &BTreeSet<(String, Format)>) -> Vec<File> {
    let mut out = Vec::new();
    for (top, list) in [("FXChains", &catalog.chains), ("TrackTemplates", &catalog.track_templates)] {
        for c in list {
            for (key, folder) in &c.folders {
                let Some(f) = Format::from_key(key) else { continue };
                if c.plugins.iter().all(|p| installed.contains(&(p.clone(), f))) {
                    out.push((t.reaper.join(top).join(folder).join(&c.file), format!("{top}/{folder}/{}", c.file)));
                }
            }
        }
    }
    out
}

/// The released CLAP ids with a hyphen for the underscore of the plugin's id
/// (`tech.nulljsfx.warped-delay`); released ids never change (Bible R3), and every other plugin's
/// CLAP id is `tech.nulljsfx.<id>`. A test checks this against native/param_symbols.json.
pub const HYPHEN_CLAP_IDS: [&str; 5] = ["granular_delay", "shimmer_reverb", "spring_reverb", "vinyl_age", "warped_delay"];

/// REAPER's user preset file of a plugin's JSFX, GFX, VST3 or CLAP version (VST3 and CLAP since
/// 4.7, the names REAPER itself gives them: tools/build_presets.py native_ini_names): (place, path
/// in the JSFX package). An older package has no VST3 or CLAP ones; the merge then skips them.
pub fn preset_file(t: &Targets, id: &str, f: Format) -> Option<File> {
    let name = match f {
        Format::Jsfx => format!("js-null_jsfx_{id}_jsfx.ini"),
        Format::Gfx => format!("js-null_jsfx_gfx_{id}_gfx_jsfx.ini"),
        Format::Vst3 => format!("vst3-null_jsfx_{id}.ini"),
        Format::Clap if HYPHEN_CLAP_IDS.contains(&id) => format!("clap-tech_nulljsfx_{}.ini", id.replace('_', "-")),
        Format::Clap => format!("clap-tech_nulljsfx_{id}.ini"),
        _ => return None,
    };
    Some((t.reaper.join("presets").join(&name), format!("presets/{name}")))
}

pub fn remote_files(t: &Targets) -> Vec<File> {
    vec![
        (t.reaper.join("reaper_www_root/null_jsfx.html"), "Remote/reaper_www_root/null_jsfx.html".into()),
        (t.reaper.join("Scripts/null_jsfx_remote_bridge.lua"), "Remote/Scripts/null_jsfx_remote_bridge.lua".into()),
    ]
}

/// The lines that start the remote's bridge with REAPER (remote/startup.lua, the same block every
/// installer adds), from "-- BEGIN NULL JSFX Remote" to "-- END NULL JSFX Remote".
pub const STARTUP: &str = include_str!("../../../remote/startup.lua");
/// The lines that put the plugins' REAPER actions (Scripts/null_jsfx) in REAPER's action list at
/// every start (installer/actions_startup.lua, the same block every installer adds; Bible B41),
/// from "-- BEGIN NULL JSFX Actions" to "-- END NULL JSFX Actions". They are in __startup.lua
/// while REAPER's Scripts/null_jsfx holds one of the actions.
pub const ACTIONS_STARTUP: &str = include_str!("../../../installer/actions_startup.lua");

/// REAPER's Scripts/__startup.lua, which REAPER runs when it starts.
pub fn startup_file(t: &Targets) -> PathBuf {
    t.reaper.join("Scripts/__startup.lua")
}

/// The first and last lines of one of our blocks: "-- BEGIN NULL JSFX <name>" (the first line up to
/// its ':') and "-- END NULL JSFX <name>".
fn markers(block: &str) -> (&str, &str) {
    let first = block.lines().next().unwrap_or("");
    let begin = first.split(':').next().unwrap_or(first);
    let end = block.lines().rev().find(|l| !l.trim().is_empty()).unwrap_or("");
    (begin, end)
}

/// `theirs` (the user's __startup.lua) without `block`, every other byte as it was.
fn strip_startup(theirs: &str, block: &str) -> String {
    let (begin, end) = markers(block);
    let mut out = String::with_capacity(theirs.len());
    let mut skip = false;
    for line in theirs.split_inclusive('\n') {
        if line.starts_with(begin) {
            skip = true;
        }
        if !skip {
            out.push_str(line);
        }
        if line.starts_with(end) {
            skip = false;
        }
    }
    out
}

/// The user's __startup.lua with `block` (STARTUP or ACTIONS_STARTUP) at its end: their lines and
/// our other block stay first and untouched, and the block from before is replaced, so adding
/// twice changes nothing.
pub fn startup_add(theirs: &str, block: &str) -> String {
    let mut out = strip_startup(theirs, block);
    if !out.is_empty() && !out.ends_with('\n') {
        out.push_str(if out.contains("\r\n") { "\r\n" } else { "\n" });
    }
    out + block
}

/// Takes `block` back out of the user's __startup.lua. None when nothing else is in it, so the
/// file can go.
pub fn startup_remove(theirs: &str, block: &str) -> Option<String> {
    let out = strip_startup(theirs, block);
    (!out.trim().is_empty()).then_some(out)
}

pub fn font_files(t: &Targets) -> Vec<File> {
    ["NotoSans-Regular.ttf", "NotoSans-Bold.ttf"].iter().map(|f| (t.fonts.join(f), format!("fonts/{f}"))).collect()
}

/// Adds the factory presets in `ours` (a REAPER user preset file) to the user's own file
/// `theirs`: the user's presets stay first and untouched, ours follow, and names the user
/// already has are skipped. Same as the installers do.
pub fn merge_presets(theirs: &str, ours: &str) -> String {
    let parse = |text: &str| -> (u64, Vec<(String, String, String)>) {
        let mut n = 0;
        let mut presets = Vec::new();
        let mut cur: Option<(String, String, String)> = None;
        for line in text.lines().map(|l| l.trim_end_matches('\r')) {
            if line.starts_with("[Preset") {
                presets.extend(cur.take());
                cur = Some(Default::default());
            } else if line.starts_with('[') {
                presets.extend(cur.take());
            } else if let Some(v) = line.strip_prefix("NbPresets=") {
                n = v.trim().parse().unwrap_or(0);
            } else if let Some(c) = cur.as_mut() {
                if let Some(v) = line.strip_prefix("Data=") {
                    c.0 = v.to_string();
                } else if let Some(v) = line.strip_prefix("Len=") {
                    c.1 = v.to_string();
                } else if let Some(v) = line.strip_prefix("Name=") {
                    c.2 = v.to_string();
                }
            }
        }
        presets.extend(cur);
        (n, presets)
    };
    let (mut n, have) = parse(theirs);
    let mut names: BTreeSet<String> = have.into_iter().map(|p| p.2).collect();
    let (_, add) = parse(ours);
    let mut extra = String::new();
    for (data, len, name) in add {
        if name.is_empty() || !names.insert(name.clone()) {
            continue;
        }
        extra += &format!("[Preset{n}]\nData={data}\nLen={len}\nName={name}\n\n");
        n += 1;
    }
    if extra.is_empty() {
        return theirs.to_string();
    }
    let mut out = String::new();
    let mut set = false;
    for line in theirs.lines() {
        if line.trim_end_matches('\r').starts_with("NbPresets=") {
            out += &format!("NbPresets={n}\n");
            set = true;
        } else {
            out += line.trim_end_matches('\r');
            out.push('\n');
        }
    }
    if !set {
        out = format!("[General]\nNbPresets={n}\n\n{out}");
    }
    if !out.ends_with("\n\n") {
        out.push('\n');
    }
    out + &extra
}

/// Takes the factory presets in `ours` back out of the user's preset file `theirs`: a preset goes
/// only when its name and data are still exactly ours, so presets the user saved or changed stay.
/// None when no preset is left, so the file can go.
pub fn unmerge_presets(theirs: &str, ours: &str) -> Option<String> {
    // sections in order: (header, body lines); lines before the first header are kept as they are
    let sections = |text: &str| -> (Vec<String>, Vec<(String, Vec<String>)>) {
        let mut head = Vec::new();
        let mut out: Vec<(String, Vec<String>)> = Vec::new();
        for line in text.lines().map(|l| l.trim_end_matches('\r')) {
            if line.starts_with('[') {
                out.push((line.to_string(), Vec::new()));
            } else if let Some(last) = out.last_mut() {
                last.1.push(line.to_string());
            } else {
                head.push(line.to_string());
            }
        }
        (head, out)
    };
    let field = |body: &[String], key: &str| body.iter().find_map(|l| l.strip_prefix(key).map(str::to_string)).unwrap_or_default();
    let is_preset = |h: &str| h.starts_with("[Preset");
    let (_, ours) = sections(ours);
    let factory: BTreeSet<(String, String)> =
        ours.iter().filter(|(h, _)| is_preset(h)).map(|(_, b)| (field(b, "Name="), field(b, "Data="))).collect();
    let (head, have) = sections(theirs);
    let mut n = 0;
    let mut out: Vec<(String, Vec<String>)> = Vec::new();
    for (h, body) in have {
        if !is_preset(&h) {
            out.push((h, body));
        } else if !factory.contains(&(field(&body, "Name="), field(&body, "Data="))) {
            out.push((format!("[Preset{n}]"), body));
            n += 1;
        }
    }
    if n == 0 {
        return None;
    }
    let mut text = head.iter().map(|l| format!("{l}\n")).collect::<String>();
    for (h, body) in out {
        text += &h;
        text.push('\n');
        for l in body {
            let l = if l.starts_with("NbPresets=") { format!("NbPresets={n}") } else { l };
            text += &l;
            text.push('\n');
        }
    }
    Some(text)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The VST3 and CLAP preset files are named as REAPER names them, for every native plugin's
    /// CLAP id (native/param_symbols.json, which the built plugins write).
    #[test]
    fn native_preset_names_follow_the_clap_ids() {
        let symbols: serde_json::Value =
            serde_json::from_str(include_str!("../../../native/param_symbols.json")).expect("param_symbols.json");
        let t = Targets { reaper: PathBuf::from("R"), ..Targets::default() };
        let mut hyphens = Vec::new();
        for (id, p) in symbols["plugins"].as_object().unwrap() {
            let clap = p["clap"].as_str().unwrap();
            if clap != format!("tech.nulljsfx.{id}") {
                assert_eq!(clap, format!("tech.nulljsfx.{}", id.replace('_', "-")), "{id}");
                hyphens.push(id.as_str());
            }
            let (dest, src) = preset_file(&t, id, Format::Clap).unwrap();
            assert_eq!(src, format!("presets/clap-{}.ini", clap.replace('.', "_")));
            assert_eq!(dest, PathBuf::from("R").join("presets").join(format!("clap-{}.ini", clap.replace('.', "_"))));
            assert_eq!(preset_file(&t, id, Format::Vst3).unwrap().1, format!("presets/vst3-null_jsfx_{id}.ini"));
        }
        assert_eq!(hyphens, HYPHEN_CLAP_IDS);
        assert!(preset_file(&t, "tilt", Format::Lv2).is_none());
    }

    #[test]
    fn sound_sets_from_paths() {
        assert_eq!(sound_set_of("null_jsfx_kits/swirly.flac").as_deref(), Some("null_jsfx_kits/swirly"));
        assert_eq!(sound_set_of("null_jsfx_keys/french-horn.txt").as_deref(), Some("null_jsfx_keys/french-horn"));
        assert_eq!(sound_set_of("null_jsfx_kits/CREDITS.md"), None);
        assert_eq!(sound_set_of("null_jsfx_kits/user-01.flac"), None, "the user's own");
        assert_eq!(sound_set_of("other/swirly.flac"), None);
        assert_eq!(sound_set_of("null_jsfx_kits/Swirly.flac"), None);
    }

    #[test]
    fn startup_keeps_the_users_lines() {
        assert_eq!(markers(STARTUP), ("-- BEGIN NULL JSFX Remote", "-- END NULL JSFX Remote"));
        assert_eq!(markers(ACTIONS_STARTUP), ("-- BEGIN NULL JSFX Actions", "-- END NULL JSFX Actions"));
        assert!(STARTUP.contains("null_jsfx_remote_bridge.lua"));
        assert!(ACTIONS_STARTUP.contains("AddRemoveReaScript"));
        for block in [STARTUP, ACTIONS_STARTUP] {
            assert!(block.ends_with('\n'));
            assert_eq!(startup_add("", block), block);
            assert_eq!(startup_remove(block, block), None);
            let mine = "-- \u{3b3}\u{3b5}\u{3b9}\u{3ac}\r\nreaper.ShowConsoleMsg(\"hi\")";
            let added = startup_add(mine, block);
            assert_eq!(added, format!("{mine}\r\n{block}"));
            assert_eq!(startup_add(&added, block), added, "adding twice changes nothing");
            assert_eq!(startup_remove(&added, block).as_deref(), Some(format!("{mine}\r\n").as_str()));
            // lines the user put after ours stay too
            let later = format!("{added}print(1)\n");
            assert_eq!(startup_remove(&later, block), Some(format!("{mine}\r\nprint(1)\n")));
        }
        // the two blocks side by side: each comes and goes on its own
        let both = startup_add(&startup_add("", STARTUP), ACTIONS_STARTUP);
        assert_eq!(both, format!("{STARTUP}{ACTIONS_STARTUP}"));
        assert_eq!(startup_add(&both, STARTUP), format!("{ACTIONS_STARTUP}{STARTUP}"));
        assert_eq!(startup_remove(&both, STARTUP).as_deref(), Some(ACTIONS_STARTUP));
        assert_eq!(startup_remove(&both, ACTIONS_STARTUP).as_deref(), Some(STARTUP));
    }

    #[test]
    fn presets_keep_the_users_first() {
        let mine = "[General]\r\nNbPresets=1\r\n\r\n[Preset0]\r\nData=31202D2074657374E5\r\nLen=8\r\nName=Mine\r\n";
        let ours = "[General]\nNbPresets=2\n\n[Preset0]\nData=AA\nLen=1\nName=Default\n\n[Preset1]\nData=BB\nLen=1\nName=Mine\n\n";
        let out = merge_presets(mine, ours);
        assert!(out.contains("NbPresets=2\n"), "{out}");
        let names: Vec<&str> = out.lines().filter_map(|l| l.strip_prefix("Name=")).collect();
        assert_eq!(names, ["Mine", "Default"]);
        assert!(out.contains("[Preset1]\nData=AA\nLen=1\nName=Default"));
        assert_eq!(merge_presets(&out, ours), out, "merging twice changes nothing");
    }

    #[test]
    fn unmerge_takes_out_only_unchanged_factory_presets() {
        let mine = "[General]\r\nNbPresets=1\r\n\r\n[Preset0]\r\nData=31202D2074657374E5\r\nLen=8\r\nName=Mine\r\n";
        let ours = "[General]\nNbPresets=3\n\n[Preset0]\nData=AA\nLen=1\nName=Default\n\n[Preset1]\nData=BB\nLen=1\nName=Mine\n\n[Preset2]\nData=CC\nLen=1\nName=Wide\n\n";
        let merged = merge_presets(mine, ours);
        // the user changed "Wide" after it came in: it stays
        let merged = merged.replace("Data=CC", "Data=CD");
        let out = unmerge_presets(&merged, ours).unwrap();
        let names: Vec<&str> = out.lines().filter_map(|l| l.strip_prefix("Name=")).collect();
        assert_eq!(names, ["Mine", "Wide"], "{out}");
        assert!(out.contains("NbPresets=2\n") && out.contains("[Preset1]\nData=CD"), "{out}");
        assert_eq!(unmerge_presets(&merge_presets(mine, ours), ours).map(|o| o.matches("[Preset").count()), Some(1));
        // only ours: nothing left, the file can go
        assert_eq!(unmerge_presets(ours, ours), None);
    }
}
