"""The Greek version of the site (Bible B28): the words of the generated pages in English and Greek,
and the Greek home page el/index.html. Used by tools/build_site.py; nothing here is run on its own.

The Greek page of a plugin is el/plugins/<key>/index.html. Its texts (tagline, slider explanations,
uses, properties) come from tools/site_content_el.json, keyed like tools/site_content.json; a field
that has no Greek text yet falls back to the English one, and build_site.py names the plugins that
miss one. Plugin names, slider names, option labels, preset and chain names stay in English: they
are what REAPER and every DAW show.
"""
import html

# the words of a plugin page, per language; "en" holds the English texts exactly as before B28
STRINGS = {
    "en": {
        "lang": "en", "home": "/", "pages": "plugins/",
        "kind": {"Instruments": "instrument", "MIDI": "MIDI tool"}, "kind_default": "audio plugin",
        "titles": ("{name}: free {kind} for REAPER, VST3, CLAP | NULL JSFX",
                   "{name}: free {kind_short} for REAPER, VST3, CLAP | NULL JSFX",
                   "{name}: free {kind} for REAPER and VST3 | NULL JSFX",
                   "{name}: free {kind} for REAPER | NULL JSFX",
                   "{name}: free {kind} | NULL JSFX", "{name} | NULL JSFX"),
        "descs": ("{name}: {tag}. Free, open source {kind} for REAPER (JSFX) and any DAW (VST3, CLAP, LV2) on Windows, macOS and Linux.",
                  "{name}: {tag}. Free {kind} for REAPER and any DAW: JSFX, VST3, CLAP, LV2.",
                  "{name}: {tag}. Free: JSFX, VST3, CLAP, LV2.",
                  "{name}: {tag}."),
        "sub_category": "Audio {kind}",
        "tab": {"Effects": "Effects", "Instruments": "Instruments", "MIDI": "MIDI"},
        "video_label": "{name} presentation video", "shot_alt": "{name} interface",
        "orbit_label": "{name}: 3D render of the plugin as a hardware unit, turning",
        "hero_alt": "{name}: 3D render of the plugin as a hardware unit",
        "hw_caption": "3D render · software plugin",
        "to": " to ", "wav": "WAV file in REAPER/Data/",
        "demo_note": "The same music with the <b>{preset}</b> preset and without the plugin. Switch while it plays.",
        # the other kinds of demo (tools/render_demos.py): on a loop, an instrument, a MIDI effect into an instrument
        "demo_notes": {
            "loop": "A NULL JSFX {loop} loop with the <b>{preset}</b> preset and without the plugin. Switch while it plays.",
            "instrument": "A short phrase played with the <b>{preset}</b> preset.",
            "midi": "The same phrase on {via} through the plugin with the <b>{preset}</b> preset and without it. Switch while it plays.",
            "midi_own": "{via} playing the notes the plugin makes with the <b>{preset}</b> preset.",
            "midi_source": "The plugin's notes (<b>{preset}</b> preset) played by {via}, and the source it listens to. Switch while it plays.",
        },
        "demo_loops": {"drums": "drum", "band": "band"},
        "demo_listen": "Listen",
        "loop": "Loop", "preset": "Preset",
        "live_note": "Live: the plugin itself runs in your browser on a loop of NULL JSFX instruments. Change the preset or bypass it while it plays.",
        "loops": {"band": "Band", "drums": "Drums", "keys": "Keys and bass"},
        "listen": "Listen", "presets": "Factory presets",
        "beta_note": ("Beta: its rules have been tested on test signals so far and may still be tuned from your feedback, "
                      "so a project saved now can sound a little different after an update."),
        "chains": "In the FX chains and Rack presets", "all_chains": "See every FX chain",
        "try": "Try it", "try_b": "Try it on orOS Studio",
        "try_small": "Add it to a track in your browser, with its own interface. Nothing to install.",
        "download": "Download free",
        "part_of": "Part of NULL JSFX {version}: {n} plugins, free and open source (MIT). Easiest with <a href=\"/#hub\">NULL JSFX Hub</a>.",
        "controls": "Controls", "uses": "Best uses", "properties": "Properties", "formats": "Formats",
        "format_names": {"JSFX": "JSFX for REAPER, with REAPER's own sliders", "GFX": "JSFX GFX for REAPER, with its own interface",
                         "VST3": "VST3 for any DAW", "CLAP": "CLAP for any DAW",
                         "LV2": "LV2 for Linux DAWs such as Ardour, Carla and Qtractor"},
        "related": "Goes well with", "all_plugins": "All {n} NULL JSFX plugins",
        "other_lang": "Ελληνικά", "other_lang_label": "Αυτή η σελίδα στα ελληνικά",
        "crumbs": "Breadcrumb",
        "demo_play": ("Listen: with and without the plugin", "Listen", "Switch between the plugin and the dry sound"),
        "live_play": ("Play live: the loop through the plugin", "Play live", "Switch between the plugin and the dry loop"),
        "footer": """            Designed with &#9825; by <a href="https://koulaxizis.gr" target="_blank" rel="noopener">Christos Koulaxizis</a>.
            <div class="footer-links">
                <a href="/support/">Support NULL JSFX</a>
                <span class="sep">&bull;</span>
                <a href="/tutorials/">Tutorials</a>
                <span class="sep">&bull;</span>
                <a href="https://koulaxizis.gr/work-with-me/?lang=en#null-jsfx" target="_blank" rel="noopener">Work with me</a>
                <span class="sep">&bull;</span>
                <a href="https://github.com/koulaxizis/null-jsfx" target="_blank" rel="noopener">GitHub</a>
                <span class="sep">&bull;</span>
                <a href="mailto:koulaxizis@glarolykoi.net">Contact</a>
                <span class="sep">&bull;</span>
                <a href="/privacy/">Privacy</a>
                <span class="sep">&bull;</span>
                <a href="/accessibility/">Accessibility</a>
                <span class="sep">&bull;</span>
                <a href="https://koulaxizis.gr/privacy/#controller" target="_blank" rel="noopener">Legal</a>
                <span class="sep">&bull;</span>
                <a href="/">nulljsfx.tech</a>
            </div>
            <div class="footer-links footer-projects">
                More free projects:
                <a href="https://useoros.online/" target="_blank" rel="noopener" title="orOS: a static operating system in your browser">orOS</a>
                <span class="sep">&bull;</span>
                <a href="https://noxpress.tech/" target="_blank" rel="noopener" title="Noxpress: WordPress and WooCommerce plugins">Noxpress</a>
                <span class="sep">&bull;</span>
                <a href="https://waymarked.site/" target="_blank" rel="noopener" title="Waymark: tools for sound engineering, AV and conferences (in testing)">Waymark</a>
                <span class="sep">&bull;</span>
                <a href="https://soffitta.site/" target="_blank" rel="noopener" title="Soffitta: small free tools for Windows, Linux and macOS">Soffitta</a>
            </div>
            <div class="footer-links footer-licence">Code: MIT. The music in the videos and audio demos: <a href="https://github.com/koulaxizis/null-jsfx/blob/main/LICENSE-MUSIC.md" target="_blank" rel="noopener">CC BY-NC-SA 4.0</a>, made in orOS Studio with NULL JSFX.</div>""",
        "theme": ("Toggle color theme", "Switch between light/dark theme"),
    },
    "el": {
        "lang": "el", "home": "/el/", "pages": "el/plugins/",
        "kind": {"Instruments": "όργανο", "MIDI": "εργαλείο MIDI"}, "kind_default": "plugin ήχου",
        "titles": ("{name}: δωρεάν {kind} για REAPER, VST3, CLAP | NULL JSFX",
                   "{name}: δωρεάν {kind_short} για REAPER, VST3, CLAP | NULL JSFX",
                   "{name}: δωρεάν {kind} για REAPER και VST3 | NULL JSFX",
                   "{name}: δωρεάν {kind} για REAPER | NULL JSFX",
                   "{name}: δωρεάν {kind} | NULL JSFX", "{name} | NULL JSFX"),
        "descs": ("{name}: {tag}. Δωρεάν {kind} ανοιχτού κώδικα για το REAPER (JSFX) και κάθε DAW (VST3, CLAP, LV2) σε Windows, macOS και Linux.",
                  "{name}: {tag}. Δωρεάν {kind} για το REAPER και κάθε DAW: JSFX, VST3, CLAP, LV2.",
                  "{name}: {tag}. Δωρεάν: JSFX, VST3, CLAP, LV2.",
                  "{name}: {tag}."),
        "sub_category": "Audio {kind}",
        "tab": {"Effects": "Εφέ", "Instruments": "Όργανα", "MIDI": "MIDI"},
        "video_label": "{name}: βίντεο παρουσίασης", "shot_alt": "{name}: το περιβάλλον του",
        "orbit_label": "{name}: τρισδιάστατη απεικόνιση του plugin ως συσκευής, σε περιστροφή",
        "hero_alt": "{name}: τρισδιάστατη απεικόνιση του plugin ως συσκευής",
        "hw_caption": "Τρισδιάστατη απεικόνιση · plugin λογισμικού",
        "to": " έως ", "wav": "Αρχείο WAV στο REAPER/Data/",
        "demo_note": "Η ίδια μουσική με το preset <b>{preset}</b> και χωρίς το plugin. Άλλαξε όσο παίζει.",
        "demo_notes": {
            "loop": "Μια λούπα {loop} του NULL JSFX με το preset <b>{preset}</b> και χωρίς το plugin. Άλλαξε όσο παίζει.",
            "instrument": "Μια σύντομη φράση με το preset <b>{preset}</b>.",
            "midi": "Η ίδια φράση στο {via} μέσα από το plugin με το preset <b>{preset}</b> και χωρίς αυτό. Άλλαξε όσο παίζει.",
            "midi_own": "Το {via} παίζει τις νότες που φτιάχνει το plugin με το preset <b>{preset}</b>.",
            "midi_source": "Οι νότες του plugin (preset <b>{preset}</b>) στο {via}, και η πηγή που ακούει. Άλλαξε όσο παίζει.",
        },
        "demo_loops": {"drums": "ντραμς", "band": "μπάντας"},
        "demo_listen": "Άκουσε",
        "loop": "Λούπα", "preset": "Preset",
        "live_note": "Ζωντανά: το ίδιο το plugin τρέχει στον browser σου, πάνω σε μια λούπα από όργανα του NULL JSFX. Άλλαξε preset ή παράκαμψέ το όσο παίζει.",
        "loops": {"band": "Μπάντα", "drums": "Ντραμς", "keys": "Πλήκτρα και μπάσο"},
        "listen": "Άκουσέ το", "presets": "Εργοστασιακά presets",
        "beta_note": ("Beta: οι κανόνες του έχουν δοκιμαστεί μέχρι τώρα σε σήματα δοκιμής και μπορεί να ρυθμιστούν ακόμη από τα σχόλιά σου, "
                      "οπότε ένα project που αποθηκεύεις τώρα μπορεί να ακούγεται λίγο διαφορετικά μετά από μια ενημέρωση."),
        "chains": "Στις αλυσίδες εφέ και στα presets του Rack", "all_chains": "Όλες οι αλυσίδες εφέ",
        "try": "Δοκίμασέ το", "try_b": "Δοκίμασέ το στο orOS Studio",
        "try_small": "Πρόσθεσέ το σε ένα κανάλι μέσα στον browser σου, με το δικό του περιβάλλον. Τίποτα για εγκατάσταση.",
        "download": "Δωρεάν λήψη",
        "part_of": "Μέρος του NULL JSFX {version}: {n} plugins, δωρεάν και ανοιχτού κώδικα (MIT). Πιο εύκολα με το <a href=\"/hub/\">NULL JSFX Hub</a>.",
        "controls": "Ρυθμίσεις", "uses": "Πού ταιριάζει", "properties": "Χαρακτηριστικά", "formats": "Μορφές",
        "format_names": {"JSFX": "JSFX για το REAPER, με τα sliders του ίδιου του REAPER", "GFX": "JSFX GFX για το REAPER, με δικό του περιβάλλον",
                         "VST3": "VST3 για κάθε DAW", "CLAP": "CLAP για κάθε DAW",
                         "LV2": "LV2 για DAW σε Linux, όπως Ardour, Carla και Qtractor"},
        "related": "Ταιριάζει με", "all_plugins": "Όλα τα {n} plugins του NULL JSFX",
        "other_lang": "English", "other_lang_label": "This page in English",
        "crumbs": "Διαδρομή",
        "demo_play": ("Άκουσε: με και χωρίς το plugin", "Άκουσε", "Εναλλαγή ανάμεσα στο plugin και στον καθαρό ήχο"),
        "live_play": ("Παίξε ζωντανά: η λούπα μέσα από το plugin", "Παίξε ζωντανά", "Εναλλαγή ανάμεσα στο plugin και στην καθαρή λούπα"),
        "footer": """            Σχεδιασμένο με &#9825; από τον <a href="https://koulaxizis.gr" target="_blank" rel="noopener">Χρήστο Κουλαξίζη</a>.
            <div class="footer-links">
                <a href="/support/">Στήριξε το NULL JSFX</a>
                <span class="sep">&bull;</span>
                <a href="/tutorials/" hreflang="en">Tutorials (English)</a>
                <span class="sep">&bull;</span>
                <a href="https://koulaxizis.gr/work-with-me/?lang=el#null-jsfx" target="_blank" rel="noopener">Συνεργασία</a>
                <span class="sep">&bull;</span>
                <a href="https://github.com/koulaxizis/null-jsfx" target="_blank" rel="noopener">GitHub</a>
                <span class="sep">&bull;</span>
                <a href="mailto:koulaxizis@glarolykoi.net">Επικοινωνία</a>
                <span class="sep">&bull;</span>
                <a href="/privacy/">Απόρρητο</a>
                <span class="sep">&bull;</span>
                <a href="/accessibility/" hreflang="en">Προσβασιμότητα (English)</a>
                <span class="sep">&bull;</span>
                <a href="https://koulaxizis.gr/privacy/#controller" target="_blank" rel="noopener">Νομικά</a>
                <span class="sep">&bull;</span>
                <a href="/el/">nulljsfx.tech</a>
            </div>
            <div class="footer-links footer-projects">
                Περισσότερα δωρεάν projects:
                <a href="https://useoros.online/" target="_blank" rel="noopener" title="orOS: ένα στατικό λειτουργικό σύστημα μέσα στον browser σου">orOS</a>
                <span class="sep">&bull;</span>
                <a href="https://noxpress.tech/" target="_blank" rel="noopener" title="Noxpress: plugins για WordPress και WooCommerce">Noxpress</a>
                <span class="sep">&bull;</span>
                <a href="https://waymarked.site/" target="_blank" rel="noopener" title="Waymark: εργαλεία για ηχοληψία, οπτικοακουστικά και συνέδρια (σε δοκιμή)">Waymark</a>
                <span class="sep">&bull;</span>
                <a href="https://soffitta.site/" target="_blank" rel="noopener" title="Soffitta: μικρά δωρεάν εργαλεία για Windows, Linux και macOS">Soffitta</a>
            </div>
            <div class="footer-links footer-licence">Κώδικας: MIT. Η μουσική στα βίντεο και στα δείγματα ήχου: <a href="https://github.com/koulaxizis/null-jsfx/blob/main/LICENSE-MUSIC.md" target="_blank" rel="noopener">CC BY-NC-SA 4.0</a>, φτιαγμένη στο orOS Studio με το NULL JSFX.</div>""",
        "theme": ("Αλλαγή θέματος χρωμάτων", "Εναλλαγή ανάμεσα σε φωτεινό και σκούρο θέμα"),
    },
}

# the categories on the Greek home page: (title as in the .jsfx header, anchor, text)
CATEGORIES_EL = {
    "One Slider": "Ένας έλεγχος, άμεσο αποτέλεσμα. Ανέβασέ τον μέχρι να ακούγεται σωστά.",
    "Essentials": "Η καθημερινή εργαλειοθήκη για μίξη και mastering.",
    "Advanced": "Βαθύτερος σχεδιασμός ήχου, δημιουργικά εφέ και ειδική επεξεργασία.",
    "Assisted": "Εφέ που ρυθμίζονται μόνα τους: πάτα Learn, παίξε το κανάλι, διάλεξε στόχο.",
    "Instruments": "Synths, πλήκτρα, μπάσο και ντραμς. Παίζονται από MIDI, χωρίς δείγματα.",
    "MIDI": "Εργαλεία που αλλάζουν τις νότες πριν φτάσουν σε ένα όργανο.",
}

FIELDS = ("card_desc", "uses", "slider_desc", "properties")


def merge(content, content_el):
    """{stem: {field: Greek text}} with the English text where a field has no Greek one yet, and
    [(stem, [missing fields])] for the plugins that miss some."""
    out, missing = {}, []
    for stem, c in content.items():
        g = content_el.get(stem, {})
        fields, gaps = {}, []
        for f in FIELDS:
            v = g.get(f)
            # slider_desc must still have one text per slider: a slider added since falls back to English
            ok = bool(v) and (f != "slider_desc" or len(v) == len(c[f]))
            fields[f] = v if ok else c[f]
            if not ok:
                gaps.append(f)
        out[stem] = fields
        if gaps:
            missing.append((stem, gaps))
    return out, missing


def home(plugins, categories, version, n_chains):
    """The Greek home page el/index.html: what NULL JSFX is, the ways to get it, every plugin by category."""
    e = html.escape
    sections = []
    for title, slug, _ in categories:
        group = [p for p in plugins if p["category"] == title]
        if not group:
            continue
        cards = "".join(f'<a class="related-card" href="/el/plugins/{p["key"]}/"><b>{e(p["name"])}{" · BETA" if p["beta"] else ""}</b>'
                        f'<small>{e(p["el"]["card_desc"])}</small></a>' for p in group)
        sections.append(f"""
        <section class="page-related el-category" id="{slug}">
            <h2 class="section-title">{e(title)} <span class="category-count">{len(group)}</span></h2>
            <p class="category-desc">{e(CATEGORIES_EL[title])}</p>
            <div class="related-grid">{cards}</div>
        </section>""")
    n = len(plugins)
    desc = (f"{n} δωρεάν plugins ήχου: εφέ, όργανα και εργαλεία MIDI για το REAPER (JSFX) και κάθε DAW "
            f"(VST3, CLAP, LV2) σε Windows, macOS και Linux. Ανοιχτός κώδικας.")
    ld = ('{"@context": "https://schema.org", "@type": "WebPage", "name": "NULL JSFX", "inLanguage": "el", '
          '"url": "https://nulljsfx.tech/el/", "isPartOf": {"@type": "WebSite", "name": "NULL JSFX", "url": "https://nulljsfx.tech/"}}')
    return f"""<!DOCTYPE html>
<html lang="el">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>NULL JSFX: {n} δωρεάν plugins για REAPER, VST3, CLAP και LV2</title>
    <meta name="description" content="{e(desc)}">
    <link rel="canonical" href="https://nulljsfx.tech/el/">
    <link rel="alternate" hreflang="en" href="https://nulljsfx.tech/">
    <link rel="alternate" hreflang="el" href="https://nulljsfx.tech/el/">
    <link rel="alternate" hreflang="x-default" href="https://nulljsfx.tech/">
    <link rel="alternate" type="application/rss+xml" title="NULL JSFX: Τι νέο υπάρχει" href="https://nulljsfx.tech/whatsnew/el.xml" hreflang="el">
    <meta property="og:type" content="website">
    <meta property="og:locale" content="el_GR">
    <meta property="og:title" content="NULL JSFX — Audio Without Noise">
    <meta property="og:description" content="{e(desc)}">
    <meta property="og:url" content="https://nulljsfx.tech/el/">
    <meta property="og:image" content="https://nulljsfx.tech/assets/img/social-preview.jpg">
    <meta name="twitter:card" content="summary_large_image">
    <meta name="twitter:title" content="NULL JSFX — Audio Without Noise">
    <meta name="twitter:description" content="{e(desc)}">
    <meta name="twitter:image" content="https://nulljsfx.tech/assets/img/social-preview.jpg">
    <link rel="icon" type="image/svg+xml" href="/assets/img/favicon.svg">
    <link rel="stylesheet" href="/assets/css/style.css">
    <script type="application/ld+json">{ld}</script>
</head>
<body class="plugin-page el-home">
    <main>
        <nav class="page-crumbs" aria-label="Διαδρομή">
            <a href="/el/" class="page-home"><img src="/assets/img/favicon.svg" alt="NULL JSFX" width="28" height="28"></a>
            <span>NULL JSFX</span>
            <a class="page-lang" href="/" hreflang="en" lang="en" title="This page in English">English</a>
        </nav>
        <header class="site-header">
            <img src="/assets/img/logo.svg" alt="NULL JSFX" class="site-logo">
        </header>
        <article class="page-plugin">
            <header class="guide-header page-header">
                <span class="guide-category">AUDIO WITHOUT NOISE</span>
                <h1>NULL JSFX</h1>
                <p>{n} δωρεάν plugins ήχου ανοιχτού κώδικα: εφέ, όργανα και εργαλεία MIDI. Φτιαγμένα για το REAPER ως JSFX, και επίσης ως VST3 και CLAP για κάθε DAW, LV2 σε Linux και ως web plugins στο <a href="https://useoros.online/studio/" target="_blank" rel="noopener">orOS Studio</a>. Κάθε plugin ακούγεται ίδιο σε κάθε μορφή.</p>
            </header>
            <div class="page-actions">
                <a class="featured-btn" href="/#download"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg><span>Δωρεάν λήψη</span></a>
                <small>NULL JSFX {version}: {n} plugins και {n_chains} έτοιμες αλυσίδες εφέ, δωρεάν για πάντα (MIT), χωρίς κλειδιά, διαφημίσεις ή λογαριασμούς. Πιο εύκολα με το <a href="/hub/">NULL JSFX Hub</a>, που εγκαθιστά, ενημερώνει και αφαιρεί τη σουίτα. Δες ακόμη το <a href="/rack/">Rack</a> και τα <a href="/remotes/">remotes</a>.</small>
            </div>
            <div class="guide-body">
                <section class="guide-section">
                    <h2>Τι θα βρεις</h2>
                    <ul class="use-cases">
                        <li>Κάθε plugin έχει τη δική του σελίδα στα ελληνικά, με τις ρυθμίσεις του, πού ταιριάζει και τα presets του</li>
                        <li>Οι σελίδες των plugins λένε τα ονόματα των ρυθμίσεων όπως τα δείχνει το DAW σου, στα αγγλικά</li>
                        <li>Η λήψη, το Hub, το Rack και οι αλυσίδες εφέ έχουν για την ώρα σελίδες στα αγγλικά</li>
                        <li>Τα νέα κάθε έκδοσης έρχονται με RSS, χωρίς εγγραφή: <a href="/whatsnew/el.xml" hreflang="el">στα ελληνικά</a> ή <a href="/whatsnew/en.xml" hreflang="en" lang="en">in English</a></li>
                    </ul>
                </section>
            </div>
        </article>{"".join(sections)}
    </main>
    <footer class="site-footer">
        <div class="footer-content">
{STRINGS["el"]["footer"]}
        </div>
    </footer>
    <button id="theme-toggle" class="theme-toggle-floating" aria-label="{STRINGS["el"]["theme"][0]}" title="{STRINGS["el"]["theme"][1]}">
        <svg class="sun-icon" width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="5"/><path d="M12 1v2 M12 21v2 M4.22 4.22l1.42 1.42 M18.36 18.36l1.42 1.42 M1 12h2 M21 12h2 M4.22 19.78l1.42-1.42 M18.36 5.64l1.42-1.42"/></svg>
        <svg class="moon-icon" width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" style="display:none;"><path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"/></svg>
    </button>
    <script src="/assets/js/theme.js"></script>
</body>
</html>
"""
