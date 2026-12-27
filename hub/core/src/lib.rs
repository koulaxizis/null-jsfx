//! NULL JSFX Hub without its window: reads the catalog of the latest release, finds what is
//! installed on this computer and installs, updates or removes plugins per format, from the
//! release packages on GitHub only. The window (hub/app) and the tests drive it through `Hub`.

pub mod catalog;
pub mod extras;
pub mod fileops;
pub mod hosts;
pub mod media;
pub mod package;
pub mod paths;
pub mod signature;

pub use catalog::{compare_versions, Catalog, Format};
pub use paths::Targets;

use fileops::Op;
use package::{Package, RemoteZip, Source};
use serde::{Deserialize, Serialize};
use std::cmp::Ordering;
use std::collections::{BTreeMap, BTreeSet};
use std::fs;
use std::path::{Path, PathBuf};

/// What the Hub installed, with the release each item came from (hub-installed.json).
#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct Manifest {
    pub items: BTreeMap<String, Record>,
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct Record {
    pub version: String,
    pub paths: Vec<PathBuf>,
    /// what was installed, where the release number doesn't say it: the sounds' id (catalog
    /// `sounds.id`), so a release with the same sounds needs no update
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub content: Option<String>,
    /// the sounds only: the kits and instruments the user picked (None: every one, also those a
    /// later release adds)
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub sets: Option<Vec<String>>,
}

fn key(id: &str, f: Format) -> String {
    format!("{id}/{}", f.key())
}

#[derive(Clone, Debug, Serialize, Deserialize)]
#[serde(default)]
pub struct Settings {
    pub targets: Targets,
    /// the formats "Install" adds when the user doesn't pick
    pub formats: Vec<Format>,
    /// look for a new release once a day
    pub check_updates: bool,
    /// show a system notification when one is out
    pub notify: bool,
    /// start with the computer and stay in the tray when the window is closed
    pub autostart: bool,
    /// the plugins that are new in the latest release (shown with a NEW mark)
    pub new_ids: Vec<String>,
    /// the release a notification was already shown for
    pub notified: Option<String>,
    /// when the catalog was last fetched (seconds since 1970)
    pub last_check: u64,
    /// plugin/format kept at an earlier release on purpose (rolled back): not offered as updates
    pub held: BTreeSet<String>,
    /// "en" or "el" (the page sets it from the computer's language on the first start)
    pub language: String,
}

impl Default for Settings {
    fn default() -> Self {
        Settings {
            targets: Targets::default(),
            formats: Format::here(),
            check_updates: true,
            notify: true,
            autostart: false,
            new_ids: Vec::new(),
            notified: None,
            last_check: 0,
            held: BTreeSet::new(),
            language: String::new(),
        }
    }
}

#[derive(Clone, Debug, Default, Serialize, Deserialize, PartialEq)]
pub struct ItemState {
    pub installed: bool,
    /// the release it came from, when known
    pub version: Option<String>,
    /// installed, but older than the catalog (or of unknown age)
    pub outdated: bool,
    /// rolled back to an earlier release on purpose: kept there, not counted as an update
    #[serde(default)]
    pub held: bool,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct State {
    /// plugin id -> format -> state
    pub plugins: BTreeMap<String, BTreeMap<Format, ItemState>>,
    /// extra id (chains, presets, remote, fonts) -> state
    pub extras: BTreeMap<String, ItemState>,
    pub installed: usize,
    pub outdated: usize,
    /// the kits and instruments picked for the sounds extra (None: all of them, or not known)
    #[serde(default)]
    pub sound_sets: Option<Vec<String>>,
}

/// One kit or instrument of the release's Sounds package, as the page lists them to pick from.
#[derive(Clone, Debug, Default, Serialize, Deserialize, PartialEq)]
pub struct SoundSet {
    pub id: String,
    pub name: String,
    pub plugin: String,
    /// bytes it takes on the disk
    pub size: u64,
    pub installed: bool,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct Request {
    /// (plugin id, format) to install or bring up to date
    #[serde(default)]
    pub install: Vec<(String, Format)>,
    #[serde(default)]
    pub remove: Vec<(String, Format)>,
    /// extras to add or bring up to date
    #[serde(default)]
    pub extras: Vec<String>,
    #[serde(default)]
    pub extras_remove: Vec<String>,
    /// with the extra "sounds": only these kits and instruments (catalog `sounds.sets` ids); the
    /// others go. None keeps the earlier pick (every set when there is none).
    #[serde(default)]
    pub sound_sets: Option<Vec<String>>,
    /// install from this earlier release instead (one of the catalog's `previous`): roll back
    #[serde(default)]
    pub from: Option<String>,
}

#[derive(Clone, Debug, Serialize)]
pub struct Progress {
    pub stage: &'static str,
    pub text: String,
    pub done: u64,
    pub total: u64,
}

pub struct Hub {
    pub data: PathBuf,
    pub settings: Settings,
    pub manifest: Manifest,
}

fn read_json<T: for<'a> Deserialize<'a> + Default>(path: &Path) -> T {
    fs::read(path).ok().and_then(|b| serde_json::from_slice(&b).ok()).unwrap_or_default()
}

fn write_json<T: Serialize>(path: &Path, value: &T) -> Result<(), String> {
    if let Some(dir) = path.parent() {
        fs::create_dir_all(dir).map_err(|e| format!("{}: {e}", dir.display()))?;
    }
    let tmp = path.with_extension("tmp");
    fs::write(&tmp, serde_json::to_vec_pretty(value).unwrap()).map_err(|e| format!("{}: {e}", tmp.display()))?;
    fs::rename(&tmp, path).map_err(|e| format!("{}: {e}", path.display()))
}

impl Hub {
    pub fn open(data: PathBuf) -> Hub {
        let settings = read_json(&data.join("hub-settings.json"));
        let manifest = read_json(&data.join("hub-installed.json"));
        let hub = Hub { data, settings, manifest };
        hub.finish_pending();
        hub
    }

    /// Steps left for later because their files were in use (`apply`): the folder that keeps
    /// them, with `ops.json` and the files still to copy.
    fn pending_dir(&self) -> PathBuf {
        self.data.join("pending")
    }

    fn pending(&self) -> Vec<Op> {
        read_json(&self.pending_dir().join("ops.json"))
    }

    /// The files waiting to be removed: they count as gone already.
    fn pending_removals(&self) -> BTreeSet<PathBuf> {
        let mut out = BTreeSet::new();
        for op in self.pending() {
            match op {
                Op::Remove { path, .. } => {
                    out.insert(path);
                }
                Op::Copy { to, .. } => {
                    out.remove(&to);
                }
            }
        }
        out
    }

    /// Keeps the steps that failed because a program held their files, to do once it lets go.
    /// The files to copy move out of the staging folder, which is emptied after each change.
    fn park(&self, ops: Vec<Op>) {
        let dir = self.pending_dir();
        let mut list = self.pending();
        for op in ops {
            let op = match op {
                Op::Copy { from, to } => {
                    let keep = dir.join(format!("{}-{}", now(), list.len())).join(from.file_name().unwrap_or_default());
                    let moved = keep.parent().is_some_and(|d| fs::create_dir_all(d).is_ok()) && fs::rename(&from, &keep).is_ok();
                    if !moved {
                        continue;
                    }
                    Op::Copy { from: keep, to }
                }
                op => op,
            };
            list.push(op);
        }
        let _ = fs::create_dir_all(&dir);
        let _ = write_json(&dir.join("ops.json"), &list);
    }

    /// Tries the steps left for later again (on every start and before every change) and returns
    /// how many are still waiting.
    pub fn finish_pending(&self) -> usize {
        let list = self.pending();
        if list.is_empty() {
            return 0;
        }
        let fonts: Vec<PathBuf> = extras::font_files(&self.settings.targets).into_iter().map(|(d, _)| d).collect();
        let touches_fonts = list.iter().any(|op| match op {
            Op::Copy { to, .. } => fonts.contains(to),
            Op::Remove { path, .. } => fonts.contains(path),
        });
        if touches_fonts {
            fonts_release(&self.settings.targets);
        }
        let failed = fileops::apply(&list);
        if touches_fonts {
            fonts_changed(&self.settings.targets, !fonts.iter().all(|f| f.is_file()));
        }
        let left: Vec<Op> = list.into_iter().filter(|op| failed.iter().any(|f| &f.op == op)).collect();
        let dir = self.pending_dir();
        if left.is_empty() {
            let _ = fs::remove_dir_all(&dir);
        } else {
            let _ = write_json(&dir.join("ops.json"), &left);
        }
        left.len()
    }

    pub fn save_settings(&self) -> Result<(), String> {
        write_json(&self.data.join("hub-settings.json"), &self.settings)
    }

    fn save_manifest(&self) -> Result<(), String> {
        write_json(&self.data.join("hub-installed.json"), &self.manifest)
    }

    /// The catalog fetched last time, for starting offline.
    pub fn cached_catalog(&self) -> Option<Catalog> {
        Catalog::parse(&fs::read_to_string(self.data.join("catalog.json")).ok()?).ok()
    }

    /// Fetches the latest release's catalog and keeps a copy.
    pub fn fetch_catalog(&mut self) -> Result<Catalog, String> {
        let text = package::fetch_text(&package::catalog_url())?;
        let catalog = Catalog::parse(&text)?;
        // signed by the release once hub/catalog-keys.txt holds a key (Bible B20); the signature
        // comes from the release the catalog names, so a new "latest" in between cannot mix them
        let keys = signature::keys()?;
        if !keys.is_empty() {
            let sig = package::fetch_text(&package::asset_url(&catalog.version, signature::SIG_FILE)).ok();
            signature::check(text.as_bytes(), sig.as_deref(), &keys)?;
        }
        // what the new release adds, against the one known so far
        if let Some(old) = self.cached_catalog() {
            if old.version != catalog.version {
                self.settings.new_ids =
                    catalog.plugins.iter().filter(|p| old.plugin(&p.id).is_none()).map(|p| p.id.clone()).collect();
            }
        }
        fs::create_dir_all(&self.data).map_err(|e| e.to_string())?;
        fs::write(self.data.join("catalog.json"), &text).map_err(|e| e.to_string())?;
        self.settings.last_check = now();
        let _ = self.save_settings();
        Ok(catalog)
    }

    /// The text of the system notification for this release, once per release and only when
    /// there is something for the user (updates, new plugins or a new Hub). Marks it as shown.
    pub fn notice(&mut self, catalog: &Catalog, state: &State) -> Option<String> {
        if !self.settings.notify || self.settings.notified.as_deref() == Some(catalog.version.as_str()) {
            return None;
        }
        let el = self.settings.language == "el";
        let mut parts = Vec::new();
        let plugins = state.plugins.iter().filter(|(_, m)| m.values().any(|s| s.outdated)).count();
        if plugins > 0 {
            parts.push(match (el, plugins) {
                (true, 1) => "1 εγκατεστημένο plugin για ενημέρωση".to_string(),
                (true, n) => format!("{n} εγκατεστημένα plugins για ενημέρωση"),
                (false, n) => format!("{n} installed plugin{} to update", if n == 1 { "" } else { "s" }),
            });
        }
        let names: Vec<&str> =
            self.settings.new_ids.iter().filter_map(|id| catalog.plugin(id)).map(|p| p.name.as_str()).collect();
        match names.len() {
            0 => {}
            1..=3 => parts.push(format!("{}: {}", if el { "νέα" } else { "new" }, names.join(", "))),
            n => parts.push(if el { format!("{n} νέα plugins") } else { format!("{n} new plugins") }),
        }
        if hub_update(catalog).is_some() {
            parts.push(if el { "νέο NULL JSFX Hub" } else { "a new NULL JSFX Hub" }.into());
        }
        self.settings.notified = Some(catalog.version.clone());
        let _ = self.save_settings();
        if parts.is_empty() {
            return None;
        }
        Some(if el {
            format!("Βγήκε το NULL JSFX {}: {}.", catalog.version, parts.join(", "))
        } else {
            format!("NULL JSFX {} is out: {}.", catalog.version, parts.join(", "))
        })
    }

    /// What is installed, per plugin and format, from our records and the folders themselves
    /// (so plugins put there by the installers or by hand count too).
    pub fn scan(&self, catalog: &Catalog) -> State {
        let t = &self.settings.targets;
        let mut installer = None;
        let mut state = State::default();
        let parked = self.pending_removals();
        let exists = |p: &Path| p.exists() && !parked.contains(p);
        for p in &catalog.plugins {
            let mut formats = BTreeMap::new();
            for &f in &p.formats {
                let (dest, _) = paths::plugin_paths(t, &p.id, f);
                let mut s = ItemState::default();
                if exists(&dest) {
                    s.installed = true;
                    s.version = match self.manifest.items.get(&key(&p.id, f)) {
                        Some(r) => Some(r.version.clone()),
                        None if f.is_native() => installer.get_or_insert_with(|| installer_version(&self.data)).clone(),
                        None => jsfx_version(&dest),
                    };
                    s.outdated = s.version.as_deref().is_none_or(|v| compare_versions(v, &catalog.version) == Ordering::Less);
                    if s.outdated && self.settings.held.contains(&key(&p.id, f)) {
                        s.outdated = false;
                        s.held = true;
                    }
                    state.installed += 1;
                    state.outdated += s.outdated as usize;
                }
                formats.insert(f, s);
            }
            state.plugins.insert(p.id.clone(), formats);
        }
        for id in extras::ALL {
            let mut s = ItemState::default();
            let record = self.manifest.items.get(&format!("extra/{id}"));
            if let Some(r) = record {
                s.installed = true;
                s.version = Some(r.version.clone());
            } else {
                // put there by an installer
                s.installed = match id {
                    extras::CHAINS => t.reaper.join("FXChains/NULL JSFX").is_dir() || t.reaper.join("FXChains/NULL JSFX GFX").is_dir(),
                    extras::REMOTE => extras::remote_files(t).iter().all(|(d, _)| exists(d)),
                    extras::FONTS => extras::font_files(t).iter().all(|(d, _)| exists(d)),
                    extras::SOUNDS => extras::sounds_found(t),
                    _ => false,
                };
            }
            if s.installed {
                s.outdated = if id == extras::SOUNDS {
                    // the sounds change only now and then: outdated when the release has other
                    // ones than those installed (or when it is not known which ones are here)
                    catalog.sounds.as_ref().is_some_and(|c| record.and_then(|r| r.content.as_deref()) != Some(c.id.as_str()))
                } else {
                    s.version.as_deref().is_none_or(|v| compare_versions(v, &catalog.version) == Ordering::Less)
                };
                state.outdated += s.outdated as usize;
            }
            state.extras.insert(id.to_string(), s);
        }
        state.sound_sets = self.manifest.items.get(&format!("extra/{}", extras::SOUNDS)).and_then(|r| r.sets.clone());
        state
    }

    /// Installs, updates and removes what `req` asks for.
    pub fn apply(&mut self, catalog: &Catalog, req: &Request, progress: &mut dyn FnMut(Progress)) -> Result<State, String> {
        let t = self.settings.targets.clone();
        self.finish_pending();
        for (id, f) in req.install.iter().chain(&req.remove) {
            let p = catalog.plugin(id).ok_or_else(|| format!("{id} is not in this release"))?;
            if !p.formats.contains(f) {
                return Err(format!("{} has no {} version", p.name, f.key().to_uppercase()));
            }
        }

        for id in req.extras.iter().chain(&req.extras_remove) {
            if !extras::ALL.contains(&id.as_str()) {
                return Err(format!("unknown extra {id}"));
            }
        }
        let sounds_add = req.extras.iter().any(|e| e == extras::SOUNDS);
        let sounds_off = !sounds_add && req.extras_remove.iter().any(|e| e == extras::SOUNDS);
        if sounds_add && catalog.sounds.is_none() {
            return Err(format!("Release {} has no sounds for Drum Kit and Sample Keys", catalog.version));
        }
        if let Some(list) = &req.sound_sets {
            if !sounds_add {
                return Err("Kits and instruments come with the sounds extra".into());
            }
            if list.is_empty() {
                return Err("Pick at least one kit or instrument".into());
            }
            if let Some(bad) = list.iter().find(|id| !catalog::is_sound_set(id)) {
                return Err(format!("unknown kit or instrument {bad}"));
            }
        }
        // rolling back: plugins only, from one of the earlier releases with the same packages
        let release = match &req.from {
            Some(v) if !catalog.previous.contains(v) => return Err(format!("Release {v} can't be installed from the Hub")),
            Some(_) if !req.remove.is_empty() || !req.extras.is_empty() || !req.extras_remove.is_empty() => {
                return Err("Rolling back takes plugins only".into())
            }
            Some(v) => v.clone(),
            None => catalog.version.clone(),
        };
        let mut plan = if req.from.is_some() { ExtrasPlan::default() } else { self.plan_extras(catalog, req) };
        // the REAPER actions of the plugins coming in a form REAPER loads (not when rolling back:
        // an earlier release may lack them)
        let mut scripts: Vec<(PathBuf, String)> = Vec::new();
        for (id, f) in &req.install {
            if f.in_reaper() {
                for s in paths::plugin_scripts(&t, id) {
                    if !scripts.contains(&s) {
                        scripts.push(s);
                    }
                }
            }
        }
        // the factory presets that were added, kept to take them back out without the package
        let kept = self.data.join("factory-presets");
        let kept_copy = |dest: &Path| kept.join(dest.file_name().unwrap_or_default());

        // the packages, downloaded once per release
        let cache = self.data.join("cache").join(sanitize(&release));
        let mut jsfx = None;
        let mut native = None;
        let srcs = |native: bool| -> Vec<String> {
            let mut v: Vec<String> =
                req.install.iter().filter(|(_, f)| f.is_native() == native).map(|(id, f)| paths::plugin_paths(&t, id, *f).1).collect();
            if !native && req.install.iter().any(|(_, f)| *f == Format::Gfx) {
                v.push(paths::gfx_include(&t).1);
            }
            if !native && req.from.is_none() {
                v.extend(scripts.iter().map(|(_, src)| src.clone()));
            }
            if !native {
                v.extend(plan.copies.iter().chain(&plan.merges).map(|(_, src)| src.clone()));
                v.extend(plan.unmerges.iter().filter(|(d, _)| !kept_copy(d).is_file()).map(|(_, src)| src.clone()));
            }
            v
        };
        let (want, want_native) = (srcs(false), srcs(true));
        if !want.is_empty() {
            // only presets to take out (plugins installed before their copies were kept): fetch
            // them if we can, but a removal goes ahead without them, leaving the presets file
            let only_unmerges = req.install.iter().all(|(_, f)| f.is_native()) && plan.copies.is_empty() && plan.merges.is_empty();
            match self.package(catalog, &release, &catalog.packages.jsfx, &want, &cache, progress) {
                Ok(p) => jsfx = Some(p),
                Err(_) if only_unmerges => plan.unmerges.retain(|(d, _)| kept_copy(d).is_file()),
                Err(e) => return Err(e),
            }
        }
        let want = want_native;
        if !want.is_empty() {
            // an earlier release (rolling back) may predate the ARM64 packages: it gets the x64 one
            let os = if release == catalog.version { paths::native_key(&catalog.packages.native) } else { paths::os_name().to_string() };
            let name = catalog.packages.native.get(&os).ok_or_else(|| format!("This release has no VST3/CLAP package for {os}"))?;
            native = Some(self.package(catalog, &release, name, &want, &cache, progress)?);
        }
        // the sounds: only the zip's directory first (over range requests where the server
        // allows them), then just the files that are missing or changed here
        let mut sounds = None;
        if sounds_add {
            let file = &catalog.sounds.as_ref().unwrap().file;
            sounds = Some(self.package(catalog, &release, file, &[], &cache, progress)?);
        }
        self.prune_cache(&cache);

        // unpack what is needed into a staging folder, then copy it into place
        let staging = self.data.join("staging");
        let _ = fs::remove_dir_all(&staging);
        let mut ops = Vec::new();
        let stage = |ops: &mut Vec<Op>, pkg: &mut Source, src: &str, dest: PathBuf, n: usize| -> Result<(), String> {
            let tmp = staging.join(n.to_string()).join(dest.file_name().unwrap_or_default());
            if !pkg.extract(src, &tmp)? {
                return Err(match &req.from {
                    Some(v) => format!("{src} was not in release {v} yet"),
                    None => format!("{src} is missing from the release package"),
                });
            }
            ops.push(Op::Copy { from: tmp, to: dest });
            Ok(())
        };
        let total = req.install.len() as u64;
        for (n, (id, f)) in req.install.iter().enumerate() {
            let name = &catalog.plugin(id).unwrap().name;
            let verb = if matches!(if f.is_native() { &native } else { &jsfx }, Some(Source::Remote(_))) { "Downloading" } else { "Unpacking" };
            progress(Progress { stage: "unpack", text: format!("{verb} {name} {}", f.key().to_uppercase()), done: n as u64, total });
            let (dest, src) = paths::plugin_paths(&t, id, *f);
            let pkg = if f.is_native() { native.as_mut() } else { jsfx.as_mut() }.unwrap();
            stage(&mut ops, pkg, &src, dest, n)?;
        }
        if req.install.iter().any(|(_, f)| *f == Format::Gfx) {
            let (dest, src) = paths::gfx_include(&t);
            stage(&mut ops, jsfx.as_mut().unwrap(), &src, dest, req.install.len())?;
        }
        let mut n = req.install.len() + 1;
        if req.from.is_none() {
            for (dest, src) in &scripts {
                n += 1;
                let tmp = staging.join(n.to_string()).join(dest.file_name().unwrap_or_default());
                // a release from before the action: the plugin comes without it
                if jsfx.as_mut().unwrap().extract(src, &tmp)? {
                    ops.push(Op::Copy { from: tmp, to: dest.clone() });
                }
            }
        }
        for (dest, src) in &plan.copies {
            n += 1;
            stage(&mut ops, jsfx.as_mut().unwrap(), src, dest.clone(), n)?;
        }
        for (dest, src) in &plan.merges {
            n += 1;
            let tmp = staging.join(n.to_string()).join(dest.file_name().unwrap_or_default());
            if !jsfx.as_mut().unwrap().extract(src, &tmp)? {
                continue; // a plugin without factory presets
            }
            let ours = fs::read_to_string(&tmp).map_err(|e| e.to_string())?;
            let _ = fs::create_dir_all(&kept).and_then(|_| fs::write(kept_copy(dest), &ours));
            let merged = match fs::read_to_string(dest) {
                Ok(theirs) if !theirs.trim().is_empty() => extras::merge_presets(&theirs, &ours),
                _ => ours,
            };
            fs::write(&tmp, merged).map_err(|e| e.to_string())?;
            ops.push(Op::Copy { from: tmp, to: dest.clone() });
        }
        for (dest, src) in &plan.unmerges {
            n += 1;
            let tmp = staging.join(n.to_string()).join(dest.file_name().unwrap_or_default());
            let Ok(theirs) = fs::read_to_string(dest) else { continue };
            let ours = match fs::read_to_string(kept_copy(dest)) {
                Ok(ours) => ours,
                Err(_) => {
                    if !jsfx.as_mut().unwrap().extract(src, &tmp)? {
                        continue;
                    }
                    fs::read_to_string(&tmp).map_err(|e| e.to_string())?
                }
            };
            let _ = fs::remove_file(kept_copy(dest));
            match extras::unmerge_presets(&theirs, &ours) {
                Some(left) if left == theirs => {}
                Some(left) => {
                    if let Some(d) = tmp.parent() {
                        fs::create_dir_all(d).map_err(|e| e.to_string())?;
                    }
                    fs::write(&tmp, left).map_err(|e| e.to_string())?;
                    ops.push(Op::Copy { from: tmp, to: dest.clone() });
                }
                None => ops.push(Op::Remove { path: dest.clone(), keep: dest.parent().map(Path::to_path_buf) }),
            }
        }
        if let Some(add) = plan.startup {
            // our block in REAPER's Scripts/__startup.lua; the user's own lines stay as they are,
            // and a file that is not UTF-8 text is left alone
            n += 1;
            let dest = extras::startup_file(&t);
            let theirs = match fs::read(&dest) {
                Ok(b) => String::from_utf8(b).ok(),
                Err(_) => Some(String::new()),
            };
            if let Some(theirs) = theirs {
                let tmp = staging.join(n.to_string()).join("__startup.lua");
                let new = if add { Some(extras::startup_add(&theirs, extras::STARTUP)) } else { extras::startup_remove(&theirs, extras::STARTUP) };
                match new {
                    Some(text) if text == theirs => {}
                    Some(text) => {
                        if let Some(d) = tmp.parent() {
                            fs::create_dir_all(d).map_err(|e| e.to_string())?;
                        }
                        fs::write(&tmp, text).map_err(|e| e.to_string())?;
                        ops.push(Op::Copy { from: tmp, to: dest });
                    }
                    None if dest.is_file() => ops.push(Op::Remove { path: dest.clone(), keep: dest.parent().map(Path::to_path_buf) }),
                    None => {}
                }
            }
        }
        // Some(Some((files, id, picked))): the sounds now in place; Some(None): turned off
        let mut sounds_record: Option<Option<(Vec<PathBuf>, String, Option<Vec<String>>)>> = None;
        let sounds_had = self.manifest.items.get(&format!("extra/{}", extras::SOUNDS));
        let had_sounds = sounds_had.map(|r| r.paths.clone());
        let data_dir = t.reaper.join("Data");
        if let Some(pkg) = sounds.as_mut() {
            let s = catalog.sounds.as_ref().unwrap();
            // the kits and instruments to have: those asked for, else the earlier pick, else all
            let picked: Option<BTreeSet<String>> = match &req.sound_sets {
                Some(list) => Some(list.iter().cloned().collect()),
                None => sounds_had.and_then(|r| r.sets.clone()).map(|v| v.into_iter().collect()),
            };
            let mut all = Vec::new();
            let mut todo = Vec::new();
            let mut in_package = BTreeSet::new();
            for (rel, crc, size) in pkg.files("Data") {
                let Some(dest) = extras::sound_dest(&t, &rel) else { continue };
                let set = extras::sound_set_of(&rel);
                if let Some(id) = &set {
                    in_package.insert(id.clone());
                }
                if let Some(p) = &picked {
                    let wanted = match &set {
                        Some(id) => p.contains(id),
                        // a folder's CREDITS.md comes with any set picked from that folder
                        None => rel.split_once('/').is_some_and(|(dir, _)| p.iter().any(|id| id.starts_with(&format!("{dir}/")))),
                    };
                    if !wanted {
                        continue;
                    }
                }
                if !package::file_matches(&dest, crc, size) {
                    todo.push((rel, dest.clone()));
                }
                all.push(dest);
            }
            if in_package.is_empty() {
                return Err(format!("{} holds no sounds", s.file));
            }
            if all.is_empty() {
                return Err("None of the kits and instruments picked is in this release".into());
            }
            let verb = if matches!(pkg, Source::Remote(_)) { "Downloading" } else { "Unpacking" };
            for (i, (rel, dest)) in todo.iter().enumerate() {
                let name = dest.file_name().unwrap_or_default().to_string_lossy();
                progress(Progress { stage: "unpack", text: format!("{verb} sounds: {name}"), done: i as u64, total: todo.len() as u64 });
                n += 1;
                stage(&mut ops, pkg, &format!("Data/{rel}"), dest.clone(), n)?;
            }
            // files of the sounds before that this release no longer has, or that were not picked
            // (an installer's or the user's copy has no record: every file of ours that is here)
            for p in had_sounds.unwrap_or_else(|| extras::sound_files_here(&t)) {
                if !all.contains(&p) {
                    ops.push(Op::Remove { path: p, keep: Some(data_dir.clone()) });
                }
            }
            // a pick of every set the release has is "all": a later release's new sets come too
            let keep = picked.filter(|p| !in_package.iter().all(|id| p.contains(id))).map(|p| p.into_iter().filter(|id| in_package.contains(id)).collect());
            sounds_record = Some(Some((all, s.id.clone(), keep)));
        } else if sounds_off {
            // only our files: the user's own kits and instruments (user-01..16) stay
            for p in had_sounds.unwrap_or_else(|| extras::sound_files_here(&t)) {
                ops.push(Op::Remove { path: p, keep: Some(data_dir.clone()) });
            }
            sounds_record = Some(None);
        }
        for path in &plan.removes {
            // an emptied NULL JSFX chain or track template folder goes too; REAPER's own folders stay
            let top = ["FXChains", "TrackTemplates"].into_iter().map(|d| t.reaper.join(d)).find(|d| path.starts_with(d));
            let keep = top.unwrap_or_else(|| path.parent().map(Path::to_path_buf).unwrap_or_default());
            ops.push(Op::Remove { path: path.clone(), keep: Some(keep) });
        }
        for (id, f) in &req.remove {
            let (dest, _) = paths::plugin_paths(&t, id, *f);
            let keep = match f {
                Format::Jsfx | Format::Gfx => t.reaper.join("Effects"),
                Format::Vst3 => t.vst3.clone(),
                Format::Clap => t.clap.clone(),
                Format::Lv2 => t.lv2.clone(),
                Format::Au => t.au.clone(),
            };
            ops.push(Op::Remove { path: dest, keep: Some(keep) });
        }

        progress(Progress { stage: "copy", text: "Copying into place".into(), done: 0, total: ops.len() as u64 });
        if plan.fonts_changed {
            // Windows holds a registered font's files: let go of them first
            fonts_release(&t);
        }
        let failed = fileops::apply(&ops);
        let (busy, failed): (Vec<_>, Vec<_>) = failed.into_iter().partition(|f| f.busy);
        let parked = !busy.is_empty();
        if parked {
            self.park(busy.into_iter().map(|f| f.op).collect());
        }
        let (denied, mut other): (Vec<_>, Vec<_>) = failed.into_iter().partition(|f| f.denied);
        let mut refused = None;
        if !denied.is_empty() {
            progress(Progress { stage: "elevate", text: "Asking for permission".into(), done: 0, total: 0 });
            let again: Vec<Op> = denied.iter().map(|f| f.op.clone()).collect();
            if let Err(e) = fileops::run_elevated(&again, &staging) {
                refused = Some(e);
                other.extend(denied);
            }
        }
        let _ = fs::remove_dir_all(&staging);
        let failed_paths: Vec<PathBuf> = other
            .iter()
            .map(|f| match &f.op {
                Op::Copy { to, .. } => to.clone(),
                Op::Remove { path, .. } => path.clone(),
            })
            .collect();
        self.record(&release, req, &failed_paths);
        for (id, paths) in &plan.records {
            match paths {
                Some(p) => {
                    self.manifest.items.insert(format!("extra/{id}"), Record { version: catalog.version.clone(), paths: p.clone(), content: None, sets: None });
                }
                None => {
                    self.manifest.items.remove(&format!("extra/{id}"));
                }
            }
        }
        match sounds_record {
            Some(Some((paths, id, sets))) => {
                // a file that could not be copied leaves them outdated, so it comes next time
                let complete = !paths.iter().any(|p| failed_paths.contains(p));
                let content = complete.then_some(id);
                self.manifest.items.insert(format!("extra/{}", extras::SOUNDS), Record { version: catalog.version.clone(), paths, content, sets });
            }
            Some(None) => {
                self.manifest.items.remove(&format!("extra/{}", extras::SOUNDS));
            }
            None => {}
        }
        let _ = self.save_manifest();
        if plan.fonts_changed {
            fonts_changed(&t, req.extras_remove.iter().any(|e| e == extras::FONTS));
        }

        // the GFX include goes with the last GFX version
        let state = self.scan(catalog);
        let any_gfx = state.plugins.values().any(|m| m.get(&Format::Gfx).is_some_and(|s| s.installed));
        let (inc, _) = paths::gfx_include(&t);
        if !any_gfx && inc.exists() {
            let _ = fileops::apply(&[Op::Remove { path: inc, keep: Some(t.reaper.join("Effects")) }]);
        }
        // a plugin's REAPER actions go with the last form of it that REAPER loads
        for (id, _) in paths::PLUGIN_SCRIPTS {
            let in_reaper = state.plugins.get(*id).is_some_and(|m| m.iter().any(|(f, s)| f.in_reaper() && s.installed));
            if !in_reaper {
                for (dest, _) in paths::plugin_scripts(&t, id) {
                    if dest.exists() {
                        let _ = fileops::apply(&[Op::Remove { path: dest, keep: Some(t.reaper.join("Scripts")) }]);
                    }
                }
            }
        }
        // and they are in REAPER's action list (Bible B41): our block in Scripts/__startup.lua
        // while one of them is in place; the user's own lines stay as they are, and a file that
        // is not UTF-8 text is left alone
        let any_action = paths::PLUGIN_SCRIPTS.iter().any(|(id, _)| paths::plugin_scripts(&t, id).iter().any(|(d, _)| d.is_file()));
        let su = extras::startup_file(&t);
        let theirs = match fs::read(&su) {
            Ok(b) => String::from_utf8(b).ok(),
            Err(_) if any_action => Some(String::new()),
            Err(_) => None,
        };
        if let Some(theirs) = theirs {
            let new = if any_action {
                Some(extras::startup_add(&theirs, extras::ACTIONS_STARTUP))
            } else {
                extras::startup_remove(&theirs, extras::ACTIONS_STARTUP)
            };
            match new {
                Some(text) if text == theirs => {}
                Some(text) => {
                    let _ = fs::create_dir_all(t.reaper.join("Scripts")).and_then(|_| fs::write(&su, text));
                }
                None => {
                    let _ = fileops::apply(&[Op::Remove { path: su, keep: Some(t.reaper.join("Scripts")) }]);
                }
            }
        }
        if let Some(e) = refused {
            return Err(e);
        }
        if !other.is_empty() {
            let text: Vec<String> = other.iter().map(|f| f.error.clone()).collect();
            let running = hosts::running();
            let hint = if running.is_empty() { String::new() } else { format!(" Close {} and try again.", running.join(", ")) };
            return Err(format!("Some steps failed: {}.{hint}", text.join("; ")));
        }
        if parked {
            // the page shows this one in the user's language, so it stays word for word
            return Err(IN_USE.into());
        }
        progress(Progress { stage: "done", text: "Done".into(), done: 1, total: 1 });
        Ok(state)
    }

    /// The installed plugins whose files differ from the release: damaged, changed or missing.
    /// Only those already at the catalog's release are checked (older ones show as updates, and
    /// rolled back ones are at their own release);
    /// installing them again repairs them. Reads the package lists from the cache or, when
    /// there is none, just the zip directories over range requests.
    pub fn verify(&self, catalog: &Catalog, progress: &mut dyn FnMut(Progress)) -> Result<Vec<(String, Format)>, String> {
        let t = &self.settings.targets;
        let items: Vec<(String, Format)> = self
            .scan(catalog)
            .plugins
            .into_iter()
            .flat_map(|(id, m)| m.into_iter().filter(|(_, s)| s.installed && !s.outdated && !s.held).map(move |(f, _)| (id.clone(), f)))
            .collect();
        let cache = self.data.join("cache").join(sanitize(&catalog.version));
        let (mut jsfx, mut native) = (None, None);
        let mut broken = Vec::new();
        for (n, (id, f)) in items.iter().enumerate() {
            let name = &catalog.plugin(id).unwrap().name;
            progress(Progress { stage: "verify", text: format!("{name} {}", f.key().to_uppercase()), done: n as u64, total: items.len() as u64 });
            let slot = if f.is_native() { &mut native } else { &mut jsfx };
            if slot.is_none() {
                let file = if f.is_native() {
                    let os = paths::native_key(&catalog.packages.native);
                    catalog.packages.native.get(&os).ok_or_else(|| format!("This release has no VST3/CLAP package for {os}"))?
                } else {
                    &catalog.packages.jsfx
                };
                *slot = Some(self.package(catalog, &catalog.version, file, &[], &cache, progress)?);
            }
            let (dest, src) = paths::plugin_paths(t, id, *f);
            let files = slot.as_mut().unwrap().files(&src);
            let ok = files.iter().all(|(rel, crc, size)| {
                let path = if rel.is_empty() { dest.clone() } else { dest.join(rel) };
                package::file_matches(&path, *crc, *size)
            });
            if !files.is_empty() && !ok {
                broken.push((id.clone(), *f));
            }
        }
        progress(Progress { stage: "done", text: "Done".into(), done: 1, total: 1 });
        Ok(broken)
    }

    /// What the extras need for this request: FX chains follow the plugins (a chain comes when
    /// all its plugins are in, and goes when one of them goes), factory presets come with each
    /// JSFX/GFX that is installed while they are on.
    fn plan_extras(&self, catalog: &Catalog, req: &Request) -> ExtrasPlan {
        let t = &self.settings.targets;
        let state = self.scan(catalog);
        let mut after: BTreeSet<(String, Format)> = state
            .plugins
            .iter()
            .flat_map(|(id, m)| m.iter().filter(|(_, s)| s.installed).map(move |(f, _)| (id.clone(), *f)))
            .collect();
        after.extend(req.install.iter().cloned());
        for r in &req.remove {
            after.remove(r);
        }
        let on = |id: &str| {
            !req.extras_remove.iter().any(|e| e == id)
                && (req.extras.iter().any(|e| e == id) || state.extras.get(id).is_some_and(|s| s.installed))
        };
        let asked = |id: &str| req.extras.iter().any(|e| e == id);
        let recorded = |id: &str| self.manifest.items.get(&format!("extra/{id}")).map(|r| r.paths.clone()).unwrap_or_default();
        let mut plan = ExtrasPlan::default();

        // FX chains
        let had = recorded(extras::CHAINS);
        if on(extras::CHAINS) {
            let want = extras::chain_files(t, catalog, &after);
            for (dest, src) in &want {
                if asked(extras::CHAINS) || !dest.exists() {
                    plan.copies.push((dest.clone(), src.clone()));
                }
            }
            let keep: BTreeSet<&PathBuf> = want.iter().map(|(d, _)| d).collect();
            plan.removes.extend(had.iter().filter(|p| !keep.contains(p)).cloned());
            if asked(extras::CHAINS) || !had.is_empty() || state.extras[extras::CHAINS].installed {
                plan.records.push((extras::CHAINS.into(), Some(want.into_iter().map(|(d, _)| d).collect())));
            }
        } else if req.extras_remove.iter().any(|e| e == extras::CHAINS) {
            plan.removes.extend(had);
            plan.records.push((extras::CHAINS.into(), None));
        }

        // factory presets: added after the user's own presets; taken back out (only those the
        // user left unchanged) when they are turned off or their plugin goes
        if on(extras::PRESETS) {
            let targets: Vec<(String, Format)> =
                if asked(extras::PRESETS) { after.iter().cloned().collect() } else { req.install.clone() };
            for (id, f) in targets {
                plan.merges.extend(extras::preset_file(t, &id, f));
            }
            if asked(extras::PRESETS) {
                plan.records.push((extras::PRESETS.into(), Some(Vec::new())));
            }
        } else if req.extras_remove.iter().any(|e| e == extras::PRESETS) {
            for p in &catalog.plugins {
                for f in [Format::Jsfx, Format::Gfx, Format::Vst3, Format::Clap] {
                    plan.unmerges.extend(extras::preset_file(t, &p.id, f).filter(|(d, _)| d.is_file()));
                }
            }
            plan.records.push((extras::PRESETS.into(), None));
        }
        if !req.extras_remove.iter().any(|e| e == extras::PRESETS) {
            for (id, f) in &req.remove {
                plan.unmerges.extend(extras::preset_file(t, id, *f).filter(|(d, _)| d.is_file()));
            }
        }

        // the tablet remote and the font: their files, in or out
        for (id, files) in [(extras::REMOTE, extras::remote_files(t)), (extras::FONTS, extras::font_files(t))] {
            if asked(id) {
                plan.copies.extend(files.iter().cloned());
                plan.records.push((id.into(), Some(files.into_iter().map(|(d, _)| d).collect())));
                plan.fonts_changed |= id == extras::FONTS;
                if id == extras::REMOTE {
                    // the steps left to do in REAPER, and the bridge starts with REAPER
                    plan.copies.push((self.data.join("Remote-INSTALL.txt"), "Remote/INSTALL.txt".into()));
                    plan.startup = Some(true);
                }
            } else if req.extras_remove.iter().any(|e| e == id) {
                plan.removes.extend(files.into_iter().map(|(d, _)| d));
                plan.records.push((id.into(), None));
                if id == extras::REMOTE {
                    plan.startup = Some(false);
                }
                plan.fonts_changed |= id == extras::FONTS;
            }
        }
        plan
    }

    /// Notes in hub-installed.json what is now in place (skipping the paths that failed).
    /// Also keeps rolled back plugins held at their release, and lets go of the others.
    fn record(&mut self, release: &str, req: &Request, failed: &[PathBuf]) {
        let t = self.settings.targets.clone();
        let held_before = self.settings.held.clone();
        for (id, f) in &req.install {
            let (dest, _) = paths::plugin_paths(&t, id, *f);
            if dest.exists() && !failed.contains(&dest) {
                self.manifest.items.insert(key(id, *f), Record { version: release.to_string(), paths: vec![dest], content: None, sets: None });
                if req.from.is_some() {
                    self.settings.held.insert(key(id, *f));
                } else {
                    self.settings.held.remove(&key(id, *f));
                }
            }
        }
        let parked = self.pending_removals();
        for (id, f) in &req.remove {
            let (dest, _) = paths::plugin_paths(&t, id, *f);
            if !dest.exists() || parked.contains(&dest) {
                self.manifest.items.remove(&key(id, *f));
                self.settings.held.remove(&key(id, *f));
            }
        }
        let _ = self.save_manifest();
        if self.settings.held != held_before {
            let _ = self.save_settings();
        }
    }

    /// A release package: the copy in the cache, or when the request needs only a small part of
    /// it, just those parts over range requests; otherwise the whole zip, kept for next time.
    /// The kits and instruments of the release's Sounds package with their size and whether each
    /// is here, to pick from. Reads only the zip's directory where the server allows range
    /// requests (GitHub does); else the package is downloaded once and kept for the install.
    pub fn sound_sets(&self, catalog: &Catalog, progress: &mut dyn FnMut(Progress)) -> Result<Vec<SoundSet>, String> {
        let s = catalog.sounds.as_ref().ok_or_else(|| format!("Release {} has no sounds for Drum Kit and Sample Keys", catalog.version))?;
        let cache = self.data.join("cache").join(sanitize(&catalog.version));
        let mut pkg = self.package(catalog, &catalog.version, &s.file, &[], &cache, progress)?;
        let mut sizes: BTreeMap<String, u64> = BTreeMap::new();
        for (rel, _, size) in pkg.files("Data") {
            if let Some(id) = extras::sound_set_of(&rel) {
                *sizes.entry(id).or_default() += size;
            }
        }
        let t = &self.settings.targets;
        let set = |id: &str, name: &str, plugin: &str| SoundSet {
            id: id.to_string(),
            name: name.to_string(),
            plugin: plugin.to_string(),
            size: sizes.get(id).copied().unwrap_or(0),
            installed: extras::sound_set_here(t, id),
        };
        // in the order of the plugins' menus; a set the catalog does not name comes last
        let mut out: Vec<SoundSet> = s.sets.iter().filter(|x| sizes.contains_key(&x.id)).map(|x| set(&x.id, &x.name, &x.plugin)).collect();
        for id in sizes.keys() {
            if !out.iter().any(|x| &x.id == id) {
                let (dir, stem) = id.split_once('/').unwrap_or_default();
                let plugin = if dir == extras::SOUND_DIRS[0] { "Drum Kit" } else { "Sample Keys" };
                out.push(set(id, stem, plugin));
            }
        }
        Ok(out)
    }

    fn package(&self, catalog: &Catalog, release: &str, name: &str, want: &[String], cache: &Path, progress: &mut dyn FnMut(Progress)) -> Result<Source, String> {
        let dest = cache.join(name);
        let url = package::asset_url(release, name);
        // the catalog's checksums are those of its own release, not of the earlier ones
        let sha = if release == catalog.version { catalog.sha256_of(name) } else { None };
        if !dest.is_file() {
            progress(Progress { stage: "download", text: name.to_string(), done: 0, total: 0 });
            if let Some(remote) = RemoteZip::open(&url)? {
                let need: u64 = want.iter().map(|w| remote.bytes_for(w)).sum();
                if need * 2 < remote.size {
                    return Ok(Source::Remote(remote));
                }
            }
        }
        let mut report = |done, total| progress(Progress { stage: "download", text: name.to_string(), done, total });
        package::download(&url, &dest, sha.as_deref(), &mut report)?;
        match Package::open(&dest) {
            Ok(p) => Ok(Source::Local(p)),
            Err(_) => {
                // a damaged copy: fetch it once more
                let _ = fs::remove_file(&dest);
                package::download(&url, &dest, sha.as_deref(), &mut report)?;
                Package::open(&dest).map(Source::Local)
            }
        }
    }

    /// Keeps only the current release's packages.
    fn prune_cache(&self, keep: &Path) {
        if let Ok(dirs) = fs::read_dir(self.data.join("cache")) {
            for d in dirs.flatten() {
                if d.path() != keep {
                    let _ = fs::remove_dir_all(d.path());
                }
            }
        }
    }
}

/// What is installed, to set up another computer the same way (Settings > Export): the plugins
/// with their formats and the extras. No folders, nothing about the computer.
#[derive(Clone, Debug, Default, Serialize, Deserialize, PartialEq)]
pub struct Selection {
    /// "null-jsfx-selection", so the Hub knows the file
    pub kind: String,
    pub release: String,
    pub plugins: BTreeMap<String, Vec<Format>>,
    pub extras: Vec<String>,
}

pub const SELECTION_KIND: &str = "null-jsfx-selection";

impl Hub {
    pub fn selection(&self, catalog: &Catalog) -> Selection {
        let state = self.scan(catalog);
        Selection {
            kind: SELECTION_KIND.into(),
            release: catalog.version.clone(),
            plugins: state
                .plugins
                .into_iter()
                .map(|(id, m)| (id, m.into_iter().filter(|(_, s)| s.installed).map(|(f, _)| f).collect::<Vec<_>>()))
                .filter(|(_, f)| !f.is_empty())
                .collect(),
            extras: state.extras.into_iter().filter(|(_, s)| s.installed).map(|(id, _)| id).collect(),
        }
    }

    /// Writes the selection to `dir`/NULL-JSFX-Selection.json and returns the file.
    pub fn export_selection(&self, catalog: &Catalog, dir: &Path) -> Result<PathBuf, String> {
        let path = dir.join("NULL-JSFX-Selection.json");
        write_json(&path, &self.selection(catalog))?;
        Ok(path)
    }
}

/// The newer Hub in the catalog, if this one is older.
pub fn hub_update(catalog: &Catalog) -> Option<String> {
    (compare_versions(&catalog.hub.version, env!("CARGO_PKG_VERSION")) == Ordering::Greater).then(|| catalog.hub.version.clone())
}

#[derive(Default)]
struct ExtrasPlan {
    /// (place, path in the JSFX package)
    copies: Vec<(PathBuf, String)>,
    /// REAPER preset files to merge ours into: (place, path in the JSFX package)
    merges: Vec<(PathBuf, String)>,
    /// REAPER preset files to take our unchanged presets out of: (place, path in the JSFX package)
    unmerges: Vec<(PathBuf, String)>,
    removes: Vec<PathBuf>,
    /// the remote's bridge in REAPER's Scripts/__startup.lua: Some(true) adds our block, Some(false)
    /// takes it out
    startup: Option<bool>,
    /// extra id -> Some(the files it now has) or None (no longer installed)
    records: Vec<(String, Option<Vec<PathBuf>>)>,
    fonts_changed: bool,
}

/// What `apply` returns when some files were in use and their steps wait for the next start.
pub const IN_USE: &str = "Some files are in use by another program, so they could not change yet. \
The Hub finishes this by itself the next time it starts. Close REAPER (for the Noto Sans font, \
sign out of Windows and back in), then open the Hub again.";

#[cfg(windows)]
const FONT_FACES: [(&str, &str); 2] = [("NotoSans-Regular.ttf", "Noto Sans (TrueType)"), ("NotoSans-Bold.ttf", "Noto Sans Bold (TrueType)")];

#[cfg(windows)]
mod winfont {
    #[link(name = "gdi32")]
    extern "system" {
        pub fn AddFontResourceW(file: *const u16) -> i32;
        pub fn RemoveFontResourceW(file: *const u16) -> i32;
    }
    #[link(name = "user32")]
    extern "system" {
        pub fn SendMessageTimeoutW(hwnd: isize, msg: u32, wparam: usize, lparam: isize, flags: u32, timeout: u32, result: *mut usize) -> isize;
    }

    pub fn wide(p: &std::path::Path) -> Vec<u16> {
        use std::os::windows::ffi::OsStrExt;
        p.as_os_str().encode_wide().chain(Some(0)).collect()
    }

    /// WM_FONTCHANGE to every window, so programs see the font list changed.
    pub fn broadcast() {
        let mut r = 0;
        unsafe { SendMessageTimeoutW(0xffff, 0x001D, 0, 0, 0x0002, 1000, &mut r) };
    }
}

/// Windows keeps the files of a registered font open from sign-in on, so before they are
/// replaced or removed the Hub takes the font out of the session and the user's font list.
/// `fonts_changed` puts it back when the files stay.
fn fonts_release(t: &Targets) {
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        let key = r"HKCU\Software\Microsoft\Windows NT\CurrentVersion\Fonts";
        for (file, face) in FONT_FACES {
            let w = winfont::wide(&t.fonts.join(file));
            // once per time it was added
            for _ in 0..8 {
                if unsafe { winfont::RemoveFontResourceW(w.as_ptr()) } == 0 {
                    break;
                }
            }
            let _ = std::process::Command::new("reg").args(["delete", key, "/v", face, "/f"]).creation_flags(0x0800_0000).status();
        }
        winfont::broadcast();
    }
    #[cfg(not(windows))]
    let _ = t;
}

/// Tells the system about the Noto Sans files that came or went: the user font list on Windows,
/// the font cache on Linux. macOS picks them up by itself.
fn fonts_changed(t: &Targets, removed: bool) {
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        let key = r"HKCU\Software\Microsoft\Windows NT\CurrentVersion\Fonts";
        for (file, face) in FONT_FACES {
            let path = t.fonts.join(file);
            if removed || !path.is_file() {
                let _ = std::process::Command::new("reg").args(["delete", key, "/v", face, "/f"]).creation_flags(0x0800_0000).status();
            } else {
                let _ = std::process::Command::new("reg")
                    .args(["add", key, "/v", face, "/t", "REG_SZ", "/d", &path.to_string_lossy(), "/f"])
                    .creation_flags(0x0800_0000)
                    .status();
                unsafe { winfont::AddFontResourceW(winfont::wide(&path).as_ptr()) };
            }
        }
        winfont::broadcast();
    }
    #[cfg(target_os = "linux")]
    {
        let _ = removed;
        let _ = std::process::Command::new("fc-cache").arg("-f").arg(&t.fonts).status();
    }
    #[cfg(target_os = "macos")]
    let _ = (t, removed);
}

fn sanitize(v: &str) -> String {
    v.chars().map(|c| if c.is_ascii_alphanumeric() || c == '.' || c == '-' { c } else { '_' }).collect()
}

pub fn now() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

/// The release in a JSFX's footer line ("//NULL JSFX v4.8 • https://nulljsfx.tech • MIT License").
pub fn jsfx_version(path: &Path) -> Option<String> {
    let text = fs::read_to_string(path).ok()?;
    let rest = &text[text.find("NULL JSFX v")? + "NULL JSFX v".len()..];
    let v: String = rest.chars().take_while(|c| c.is_ascii_digit() || *c == '.').collect();
    (!v.is_empty()).then_some(v)
}

/// The release the installer put on this computer, for the VST3/CLAP versions it installed.
fn installer_version(data: &Path) -> Option<String> {
    if let Ok(v) = fs::read_to_string(data.join("version.txt")) {
        let v = v.trim();
        if !v.is_empty() {
            return Some(v.to_string());
        }
    }
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        let out = std::process::Command::new("reg")
            .args([
                "query",
                r"HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{287A1049-D196-490D-AD87-B04B0757988D}_is1",
                "/v",
                "DisplayVersion",
            ])
            .creation_flags(0x0800_0000)
            .output()
            .ok()?;
        let text = String::from_utf8_lossy(&out.stdout);
        let line = text.lines().find(|l| l.contains("DisplayVersion"))?;
        return line.split_whitespace().last().map(str::to_string);
    }
    #[allow(unreachable_code)]
    None
}
