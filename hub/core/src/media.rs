//! Whether the window can play media. On Linux the window is WebKitGTK, which plays audio and
//! video through GStreamer; without GStreamer's `autoaudiosink` (plugin `autodetect`, in
//! gst-plugins-good) the web process crashes as soon as a page sets up a `<video>` or an
//! `Audio()` (issue #215, Arch Linux without gst-plugins-good). The Hub then shows the plugin page
//! without its video and demo instead. Windows (WebView2) and macOS (WKWebView) always can.

use std::path::{Path, PathBuf};

/// The file of GStreamer's `autodetect` plugin, which holds `autoaudiosink`.
const AUTODETECT: &str = "libgstautodetect.so";

/// Where GStreamer looks for plugins by default when `GST_PLUGIN_SYSTEM_PATH` is not set: the
/// usual system folders of the distributions (Debian/Ubuntu, Fedora/openSUSE, Arch, local builds).
const SYSTEM_DIRS: &[&str] = &[
    "/usr/lib/x86_64-linux-gnu/gstreamer-1.0",
    "/usr/lib/aarch64-linux-gnu/gstreamer-1.0",
    "/usr/lib64/gstreamer-1.0",
    "/usr/lib/gstreamer-1.0",
    "/usr/local/lib/gstreamer-1.0",
];

/// Can the window play audio and video on this computer?
pub fn can_play() -> bool {
    if cfg!(target_os = "linux") {
        audio_sink_found(&|k| std::env::var(k).ok(), &|p| p.is_file())
    } else {
        true
    }
}

/// The folders GStreamer searches, in the order of its documentation: `GST_PLUGIN_PATH_1_0` and
/// `GST_PLUGIN_PATH`, then `GST_PLUGIN_SYSTEM_PATH_1_0` or `GST_PLUGIN_SYSTEM_PATH`, which replace
/// the user's and the system's folders when set (the AppImage sets them to its own plugins).
pub fn plugin_dirs(env: &dyn Fn(&str) -> Option<String>) -> Vec<PathBuf> {
    let split = |v: String| v.split(':').filter(|s| !s.is_empty()).map(PathBuf::from).collect::<Vec<_>>();
    let mut dirs = Vec::new();
    for k in ["GST_PLUGIN_PATH_1_0", "GST_PLUGIN_PATH"] {
        dirs.extend(env(k).map(split).unwrap_or_default());
    }
    match env("GST_PLUGIN_SYSTEM_PATH_1_0").or_else(|| env("GST_PLUGIN_SYSTEM_PATH")) {
        Some(v) => dirs.extend(split(v)),
        None => {
            let data = env("XDG_DATA_HOME").filter(|s| !s.is_empty()).map(PathBuf::from)
                .or_else(|| env("HOME").map(|h| Path::new(&h).join(".local/share")));
            dirs.extend(data.map(|d| d.join("gstreamer-1.0/plugins")));
            dirs.extend(SYSTEM_DIRS.iter().map(PathBuf::from));
        }
    }
    dirs
}

/// Is GStreamer's `autoaudiosink` in one of the folders GStreamer searches?
pub fn audio_sink_found(env: &dyn Fn(&str) -> Option<String>, exists: &dyn Fn(&Path) -> bool) -> bool {
    plugin_dirs(env).iter().any(|d| exists(&d.join(AUTODETECT)))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::collections::HashMap;

    fn env(pairs: &[(&str, &str)]) -> impl Fn(&str) -> Option<String> {
        let m: HashMap<String, String> = pairs.iter().map(|(k, v)| (k.to_string(), v.to_string())).collect();
        move |k| m.get(k).cloned()
    }

    #[test]
    fn system_folders_by_default() {
        let e = env(&[("HOME", "/home/u")]);
        let found = |dir: &'static str| move |p: &Path| p == Path::new(dir).join(AUTODETECT);
        // Arch, Fedora, Debian/Ubuntu, the user's own folder
        assert!(audio_sink_found(&e, &found("/usr/lib/gstreamer-1.0")));
        assert!(audio_sink_found(&e, &found("/usr/lib64/gstreamer-1.0")));
        assert!(audio_sink_found(&e, &found("/usr/lib/x86_64-linux-gnu/gstreamer-1.0")));
        assert!(audio_sink_found(&e, &found("/home/u/.local/share/gstreamer-1.0/plugins")));
        // gst-plugins-good missing (#215)
        assert!(!audio_sink_found(&e, &|_| false));
    }

    #[test]
    fn system_path_replaces_the_defaults() {
        // the AppImage points GStreamer at its own plugins only
        let e = env(&[("GST_PLUGIN_SYSTEM_PATH_1_0", "/tmp/.mount_x/usr/lib/gstreamer-1.0"), ("HOME", "/home/u")]);
        assert!(audio_sink_found(&e, &|p| p == Path::new("/tmp/.mount_x/usr/lib/gstreamer-1.0").join(AUTODETECT)));
        assert!(!audio_sink_found(&e, &|p| p == Path::new("/usr/lib/gstreamer-1.0").join(AUTODETECT)));
        assert_eq!(plugin_dirs(&e), vec![PathBuf::from("/tmp/.mount_x/usr/lib/gstreamer-1.0")]);
    }

    #[test]
    fn plugin_path_adds_folders() {
        let e = env(&[("GST_PLUGIN_PATH", "/opt/a::/opt/b"), ("GST_PLUGIN_SYSTEM_PATH", "/opt/sys")]);
        assert_eq!(plugin_dirs(&e), vec![PathBuf::from("/opt/a"), PathBuf::from("/opt/b"), PathBuf::from("/opt/sys")]);
    }
}
