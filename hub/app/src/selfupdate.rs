//! Updating the Hub itself from the latest release, without the browser: downloads this
//! system's Hub file and puts it in place.
//! Windows: runs the setup in its passive mode (progress bar only), which starts the new Hub.
//! macOS: copies the app out of the disk image over this one and starts it.
//! Linux: replaces the AppImage; a Hub installed from the .deb downloads the .deb (when the
//! release lists one, 4.6.1 on, #316) and installs it through pkexec and apt-get, or opens it by hand.

use null_hub_core::{package, paths, Catalog, Progress};
use std::path::{Path, PathBuf};
use std::process::Command;

/// What happened: the new Hub is starting (this one should quit), or the download is only
/// ready to open by hand (the path).
pub enum Done {
    Restart,
    Open(PathBuf),
}

pub fn run(catalog: &Catalog, data: &Path, progress: &mut dyn FnMut(Progress)) -> Result<Done, String> {
    let file = catalog.hub.assets.get(&paths::hub_asset_key(&catalog.hub.assets)).ok_or("This release has no Hub for this system.")?;
    let dir = data.join("hub-update").join(&catalog.hub.version);
    let _ = std::fs::remove_dir_all(data.join("hub-update"));
    let dest = dir.join(file);
    let url = package::asset_url(&catalog.version, file);
    let sha = catalog.sha256_of(file);
    package::download(&url, &dest, sha.as_deref(), &mut |done, total| progress(Progress { stage: "download", text: file.clone(), done, total }))?;
    progress(Progress { stage: "hub", text: "Installing the new NULL JSFX Hub".into(), done: 0, total: 0 });
    install(&dest)
}

#[cfg(windows)]
fn install(setup: &Path) -> Result<Done, String> {
    use std::os::windows::process::CommandExt;
    // The setup does it all, the way Tauri's own updater runs it: /P passive (progress bar only,
    // no questions), closes this Hub if it is still running, installs, and /R starts the new Hub.
    // (Waiting for this Hub to quit in a hidden PowerShell did not work: the setup never ran.)
    match Command::new(setup).args(["/P", "/R"]).creation_flags(0x0000_0008).spawn() {
        Ok(_) => Ok(Done::Restart),
        // say, a Hub installed for all users, whose setup needs administrator rights
        Err(_) => Ok(Done::Open(setup.to_path_buf())),
    }
}

#[cfg(target_os = "macos")]
fn install(dmg: &Path) -> Result<Done, String> {
    let exe = std::env::current_exe().map_err(|e| e.to_string())?;
    let Some(app) = exe.ancestors().find(|p| p.extension().is_some_and(|e| e == "app")).map(Path::to_path_buf) else {
        return Ok(Done::Open(dmg.to_path_buf()));
    };
    let mount = dmg.with_extension("mount");
    let ok = |c: &mut Command| c.status().map(|s| s.success()).unwrap_or(false);
    if !ok(Command::new("hdiutil").arg("attach").arg(dmg).args(["-nobrowse", "-noautoopen", "-quiet", "-mountpoint"]).arg(&mount)) {
        return Ok(Done::Open(dmg.to_path_buf()));
    }
    let new_app = std::fs::read_dir(&mount)
        .ok()
        .and_then(|d| d.flatten().map(|e| e.path()).find(|p| p.extension().is_some_and(|e| e == "app")));
    let staged = app.with_extension("app-new");
    let old = app.with_extension("app-old");
    let _ = std::fs::remove_dir_all(&staged);
    let _ = std::fs::remove_dir_all(&old);
    let copied = new_app.is_some_and(|n| ok(Command::new("ditto").arg(&n).arg(&staged)));
    let _ = Command::new("hdiutil").arg("detach").arg(&mount).arg("-quiet").status();
    // swap the bundles: the running Hub keeps its open files until it quits
    if !copied || std::fs::rename(&app, &old).is_err() {
        let _ = std::fs::remove_dir_all(&staged);
        return Ok(Done::Open(dmg.to_path_buf()));
    }
    if std::fs::rename(&staged, &app).is_err() {
        let _ = std::fs::rename(&old, &app);
        return Ok(Done::Open(dmg.to_path_buf()));
    }
    let script = format!("sleep 2; rm -rf '{}'; open '{}'", sh(&old), sh(&app));
    Command::new("sh").args(["-c", &script]).spawn().map_err(|e| e.to_string())?;
    Ok(Done::Restart)
}

#[cfg(all(unix, not(target_os = "macos")))]
fn install(image: &Path) -> Result<Done, String> {
    use std::os::unix::fs::PermissionsExt;
    if image.extension().is_some_and(|e| e == "deb") {
        return install_deb(image);
    }
    // set by the AppImage runtime: the file this Hub runs from
    let Some(current) = std::env::var_os("APPIMAGE").map(PathBuf::from) else {
        return Ok(Done::Open(image.to_path_buf()));
    };
    let staged = current.with_extension("new");
    std::fs::copy(image, &staged).map_err(|e| format!("{}: {e}", staged.display()))?;
    std::fs::set_permissions(&staged, std::fs::Permissions::from_mode(0o755)).map_err(|e| e.to_string())?;
    // replacing the file is safe while it runs: the running Hub keeps the old one open
    std::fs::rename(&staged, &current).map_err(|e| format!("{}: {e}", current.display()))?;
    let script = format!("sleep 2; exec '{}'", sh(&current));
    Command::new("sh").args(["-c", &script]).spawn().map_err(|e| e.to_string())?;
    Ok(Done::Restart)
}

/// A Hub installed from the .deb: pkexec asks for the password in the desktop's own dialog, and
/// apt-get installs the new package over the old one. Without pkexec or a polkit agent, or when
/// the user cancels, the .deb is opened by hand (the software centre installs it).
#[cfg(all(unix, not(target_os = "macos")))]
fn install_deb(deb: &Path) -> Result<Done, String> {
    // read before the package replaces the file: then /proc/self/exe reads "... (deleted)"
    let Ok(exe) = std::env::current_exe() else {
        return Ok(Done::Open(deb.to_path_buf()));
    };
    // an absolute path, so apt-get takes it for a file and not a package name
    let deb = std::fs::canonicalize(deb).map_err(|e| format!("{}: {e}", deb.display()))?;
    let installed = Command::new("pkexec").args(["apt-get", "install", "-y"]).arg(&deb).status().is_ok_and(|s| s.success());
    if !installed {
        return Ok(Done::Open(deb));
    }
    let script = format!("sleep 2; exec '{}'", sh(&exe));
    Command::new("sh").args(["-c", &script]).spawn().map_err(|e| e.to_string())?;
    Ok(Done::Restart)
}

#[cfg(unix)]
fn sh(p: &Path) -> String {
    p.to_string_lossy().replace('\'', "'\\''")
}
