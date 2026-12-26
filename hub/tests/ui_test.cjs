// Tests the Hub's page (hub/ui) in a real browser, with a stand-in for the Rust side: the real
// catalog from tools/build_catalog.py, a fake computer with Tilt's JSFX from an older release,
// and every command the page sends recorded. Screenshots come from the repo's assets.
// Usage: node tests/ui_test.cjs [screenshot dir]
'use strict';
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');
const { chromium } = require('playwright');

const hub = path.resolve(__dirname, '..');
const root = path.resolve(hub, '..');
const shots = process.argv[2];

const catalogFile = path.join(fs.mkdtempSync(path.join(require('os').tmpdir(), 'hub-')), 'catalog.json');
execFileSync('python3', [path.join(root, 'tools/build_catalog.py'), '--version', '2.2', '--out', catalogFile]);
const catalog = JSON.parse(fs.readFileSync(catalogFile, 'utf8'));
catalog.previous = ['2.1'];
// the Sounds package of 4.3 on (Drum Kit, Sample Keys), as tools/build_catalog.py writes it
catalog.sounds = JSON.parse(execFileSync('python3', ['-c', 'import json, sys; sys.dont_write_bytecode = True; sys.path.insert(0, sys.argv[1]); from build_catalog import sounds; print(json.dumps(sounds("4.3")))', path.join(root, 'tools')]).toString());
catalog.notes = '## New\n- **NULL JSFX Hub**: install and update from one place\n- Faster `Delay`\n\nThanks for using NULL JSFX.';

// a catalog link or media address that is not https is never used
const odd = catalog.plugins.find((p) => p.id === 'chorus');
Object.assign(odd, { guide: 'javascript:alert(1)', shot: 'http://example.invalid/x.png', video: 'file:///C:/x.mp4', demo: { url: 'data:audio/mp3,', preset: 'x' } });

// the 3D render thumbnails on the cards: one that loads, one that cannot (offline) and falls
// back to the screenshot, one that cannot and has no screenshot either
const thumbs = catalog.plugins.filter((p) => p.shot && p.group !== 'extras').slice(0, 2);
thumbs[0].thumb = thumbs[0].shot;
thumbs[1].thumb = 'https://nulljsfx.tech/assets/hardware/none_thumb.webp';
const bare = catalog.plugins.find((p) => p.group !== 'extras' && !thumbs.includes(p) && p !== odd);
Object.assign(bare, { thumb: 'https://nulljsfx.tech/assets/hardware/none_thumb.webp', shot: null });

const { mock } = require('./mock.cjs');

// --- checks ----------------------------------------------------------------------------------

let failed = 0;
function check(cond, what) {
  console.log(`${cond ? 'ok  ' : 'FAIL'} ${what}`);
  if (!cond) failed++;
}

(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 1280, height: 820 } });
  const errors = [];
  page.on('pageerror', (e) => errors.push(String(e)));
  await page.route('https://nulljsfx.tech/**', (route) => {
    const file = path.join(root, new URL(route.request().url()).pathname);
    if (fs.existsSync(file)) route.fulfill({ path: file });
    else route.abort();
  });
  await page.addInitScript(mock, catalog);
  await page.goto('file://' + path.join(hub, 'ui/index.html'));
  await page.waitForSelector('.card');
  const calls = () => page.evaluate(() => window.__calls);

  const effects = catalog.plugins.filter((p) => p.group !== 'extras').length;
  check((await page.locator('.card').count()) === effects, `${effects} plugin cards (the Rack is under Extras)`);
  check((await page.textContent('#release')).includes('2 to update'), 'header shows Tilt and the FX chains to update');
  check(await page.isVisible('#update-all'), 'Update all button shows');
  check((await page.textContent('#n-updates')) === '1', 'Updates count in the menu (plugins)');
  check((await calls()).some(([c]) => c === 'hub_refresh'), 'checks for a new release on start');

  check(await page.isVisible('#nav-new'), 'New in this release shows in the menu');
  check((await page.locator('.card[data-id="tape"] .chip.new').count()) === 1, 'a new plugin carries a NEW mark');
  check((await page.textContent('#hub-update')).includes('A new NULL JSFX Hub (2.2)'), 'a newer Hub is announced');

  const cards = await page.locator('.card').count();
  await page.fill('#search', 'reverb');
  const n = await page.locator('.card').count();
  check(n > 0 && n < cards / 4, `search "reverb" narrows to ${n} of ${cards}`);
  await page.fill('#search', '');
  await page.waitForTimeout(100);
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-plugins.png') });

  await page.waitForTimeout(300);
  check((await page.getAttribute(`.card[data-id="${thumbs[0].id}"] .shot img`, 'class')) === 'thumb', 'a card shows the 3D render thumbnail');
  check((await page.getAttribute(`.card[data-id="${thumbs[1].id}"] .shot img`, 'src')) === thumbs[1].shot, 'a thumbnail that cannot load falls back to the screenshot');
  check((await page.textContent(`.card[data-id="${bare.id}"] .shot`)).trim() === 'NULL', 'with neither, the card shows the placeholder');

  // Install from a card: the formats from Settings (all four)
  await page.click('.card[data-id="delay"] .card-foot button');
  await page.waitForFunction(() => window.__calls.some(([c]) => c === 'hub_apply'));
  await page.waitForSelector('#progress', { state: 'hidden' });
  const apply = (await calls()).find(([c]) => c === 'hub_apply')[1].request;
  check(JSON.stringify(apply.install) === JSON.stringify([['delay', 'jsfx'], ['delay', 'gfx'], ['delay', 'vst3'], ['delay', 'clap']]), 'Install on a card asks for all four formats');
  check((await page.textContent('.card[data-id="delay"] .card-foot button:last-child')) === 'Installed', 'card then says Installed');
  check((await page.locator('.card[data-id="delay"] button[data-act="remove"]').count()) === 1, 'an installed card has a remove button');
  check((await page.locator('.card[data-id="delay"] .chip.on').count()) === 4, 'four format chips lit');

  // the plugin page: update JSFX, add VST3
  await page.click('.card[data-id="tilt"]');
  await page.waitForSelector('#detail:not([hidden])');
  check((await page.textContent('#d-name')) === 'Tilt', 'plugin page opens');
  check((await page.getAttribute('#d-shot video', 'src')) === 'https://nulljsfx.tech/assets/video/tilt.mp4', 'plugin page shows the presentation video');
  check((await page.locator('#d-sliders dt').count()) >= 1, 'plugin page lists the controls');
  check((await page.textContent('#d-formats')).includes('update: 2.1 → 2.2'), 'shows the JSFX update from 2.1 to 2.2');
  await page.check('#d-formats input[data-f="vst3"]');
  check((await page.textContent('#d-apply')) === 'Install 1, update 1', 'Apply button says what will happen');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-plugin-page.png') });
  await page.click('#d-apply');
  await page.waitForFunction(() => window.__calls.filter(([c]) => c === 'hub_apply').length === 2);
  await page.waitForSelector('#progress', { state: 'hidden' });
  const second = (await calls()).filter(([c]) => c === 'hub_apply')[1][1].request;
  check(JSON.stringify(second) === JSON.stringify({ install: [['tilt', 'jsfx'], ['tilt', 'vst3']], remove: [] }), 'plugin page request: update JSFX, install VST3');
  check((await page.textContent('#update-all')) === 'Update all (1)', 'the FX chains are left to update');

  // the demo: the plugin and the dry music, switched while playing
  check(await page.isVisible('#d-demo'), 'the plugin page has a demo');
  check((await page.textContent('#d-wet')) === 'Tilt' && (await page.textContent('#d-demo-note')).includes('Preset "'), 'the demo names the plugin and its preset');
  await page.click('#d-play');
  await page.waitForFunction(() => document.getElementById('d-play').textContent === 'Stop', null, { timeout: 10000 }).catch(() => {});
  check((await page.textContent('#d-play')) === 'Stop', 'the demo plays');
  await page.click('#d-dry');
  check(await page.evaluate(() => document.getElementById('d-dry').classList.contains('on')), 'Dry switches to the music without the plugin');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-demo.png') });

  // removing from the plugin page
  await page.uncheck('#d-formats input[data-f="vst3"]');
  check((await page.textContent('#d-apply')) === 'Remove 1', 'unticking an installed format removes it');
  await page.keyboard.press('Escape');
  check((await page.textContent('#d-play')) === 'Play', 'closing the plugin page stops the demo');

  // links and media from the catalog are https only
  await page.click('.card[data-id="chorus"]');
  await page.waitForSelector('#detail:not([hidden])');
  check((await page.getAttribute('#d-guide', 'href')) === 'https://nulljsfx.tech', 'a guide link that is not https falls back to the site');
  check((await page.locator('#d-shot video, #d-shot img').count()) === 0, 'a picture or video that is not https is left out');
  check(await page.isHidden('#d-demo'), 'a demo that is not https is left out');
  await page.click('#d-guide');
  check((await calls()).filter(([c]) => c === 'open').pop()?.[1] === 'https://nulljsfx.tech/', 'the guide opens the site');
  await page.keyboard.press('Escape');

  // Settings: drop CLAP
  await page.click('#nav button[data-view="settings"]');
  await page.uncheck('#set-formats input[value="clap"]');
  await page.check('#set-autostart');
  await page.click('#set-save');
  await page.waitForFunction(() => window.__calls.some(([c, a]) => c === 'hub_save_settings' && a.settings.autostart));
  const saved = (await calls()).filter(([c]) => c === 'hub_save_settings').at(-1)[1].settings;
  check(JSON.stringify(saved.formats) === '["jsfx","gfx","vst3"]', 'Settings saves the default formats');
  check(saved.autostart === true && saved.notify === true && saved.check_updates === true, 'Settings saves start with the computer and notifications');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-settings.png') });

  // a group page and Install all shown
  await page.click('#nav button[data-view="group:one-slider"]');
  const os = catalog.plugins.filter((p) => p.group === 'one-slider').length;
  check((await page.locator('.card').count()) === os, `One Slider shows its ${os} plugins`);
  check((await page.locator('#pick .chip-btn.on').count()) === 3, 'the format toggles above the list follow Settings');
  check((await page.locator('#pick button[data-pick="lv2"]').count()) === 1, 'LV2 is offered on Linux');
  check((await page.textContent('.card[data-id="tilt"] button[data-act="install"]')) === '+ GFX', 'Tilt (JSFX and VST3 installed) offers the missing GFX');
  check((await page.textContent('#bulk')) === `Install ${os} plugins (${(os - 1) * 3 + 1} files)`, 'bulk install counts plugins that miss a picked format, installed ones too');
  await page.click('#bulk');
  await page.waitForFunction(() => window.__calls.filter(([c]) => c === 'hub_apply').length === 3);
  const bulk = (await calls()).filter(([c]) => c === 'hub_apply')[2][1].request;
  check(bulk.install.length === (os - 1) * 3 + 1 && bulk.install.every(([, f]) => f !== 'clap'), 'group install uses the saved formats (no CLAP)');
  check(bulk.install.some(([id, f]) => id === 'tilt' && f === 'gfx') && !bulk.install.some(([id, f]) => id === 'tilt' && f === 'jsfx'), 'bulk install adds only the missing formats of an installed plugin');
  await page.waitForSelector('#progress', { state: 'hidden' });

  // Extras: the Rack card and the extras
  await page.click('#nav button[data-view="extras"]');
  check((await page.locator('.card').count()) === 1 && (await page.textContent('.card .card-name')) === 'Rack', 'Extras lists the Rack');
  check((await page.locator('.extra').count()) === catalog.extras.length + 1, `Extras lists the ${catalog.extras.length} extras and the sounds`);
  check((await page.textContent('.extra[data-id="sounds"] .extra-name')) === 'Sounds for Drum Kit and Sample Keys', 'the sounds are an extra');
  check((await page.textContent('.extra[data-id="chains"] .st')).startsWith('update'), 'FX chains from the installer show an update');
  await page.click('.extra[data-id="remote"] button[data-do="add"]');
  await page.waitForFunction(() => window.__calls.filter(([c]) => c === 'hub_apply').length === 4);
  const ex = (await calls()).filter(([c]) => c === 'hub_apply')[3][1].request;
  check(JSON.stringify(ex.extras) === '["remote"]', 'Turn on asks for the tablet remote');
  await page.waitForSelector('#progress', { state: 'hidden' });
  check((await page.textContent('.extra[data-id="remote"] .st')).startsWith('on'), 'the remote shows as on');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-extras.png') });
  await page.click('button[data-steps]');
  check((await calls()).some(([c, p]) => c === 'reveal' && p.endsWith('/Remote-INSTALL.txt')), 'the remote setup steps open');
  await page.click('#update-all');
  await page.waitForFunction(() => window.__calls.filter(([c]) => c === 'hub_apply').length === 5);
  const ua = (await calls()).filter(([c]) => c === 'hub_apply')[4][1].request;
  check(JSON.stringify(ua.extras) === '["chains"]', 'Update all includes the extras');
  await page.waitForSelector('#progress', { state: 'hidden' });

  const applies = async () => (await calls()).filter(([c]) => c === 'hub_apply').map(([, a]) => a.request);
  const nextApply = async (n) => { await page.waitForFunction((n) => window.__calls.filter(([c]) => c === 'hub_apply').length === n, n); await page.waitForSelector('#progress', { state: 'hidden' }); return (await applies())[n - 1]; };

  // the format toggles: CLAP back on, then a whole group in another format
  await page.click('#nav button[data-view="group:one-slider"]');
  await page.click('#pick button[data-pick="clap"]');
  await page.waitForFunction(() => document.querySelectorAll('#pick .chip-btn.on').length === 4);
  check((await page.locator('#pick .chip-btn.on').count()) === 4, 'CLAP toggled on above the list');
  check((await page.textContent('#bulk')) === `Install ${os} plugins (${os} files)`, 'the whole group can now get its CLAP version at once');
  await page.click('#bulk');
  const clap = await nextApply(6);
  check(clap.install.length === os && clap.install.every(([, f]) => f === 'clap'), 'bulk install of one more format: only CLAP');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-group.png') });

  // removing one plugin from its card, with a question first
  await page.click('#nav button[data-view="all"]');
  await page.click('.card[data-id="delay"] button[data-act="remove"]');
  check(await page.isVisible('#confirm'), 'Remove asks first');
  check((await page.textContent('#c-title')) === 'Remove Delay?', 'the question names the plugin');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-remove.png') });
  await page.click('#c-ok');
  const rmDelay = await nextApply(7);
  check(JSON.stringify(rmDelay) === JSON.stringify({ install: [], remove: [['delay', 'jsfx'], ['delay', 'gfx'], ['delay', 'vst3'], ['delay', 'clap']] }), 'card Remove takes out every format of Delay');
  check((await page.textContent('.card[data-id="delay"] .card-foot button')) === 'Install', 'Delay can be installed again');

  // removing from the plugin page
  await page.click('.card[data-id="tilt"]');
  check(await page.isVisible('#d-remove'), 'the plugin page has Remove all formats');
  await page.click('#d-remove');
  await page.click('#c-ok');
  const rmTilt = await nextApply(8);
  check(rmTilt.remove.length === 4 && rmTilt.remove.every(([id]) => id === 'tilt'), 'plugin page removes every installed format of Tilt');
  await page.keyboard.press('Escape');

  // Installed: remove all shown, cancelled
  await page.click('#nav button[data-view="installed"]');
  const shownInstalled = await page.locator('.card').count();
  check((await page.textContent('#bulk-remove')) === `Remove ${shownInstalled} plugins`, 'Installed offers to remove all shown');
  await page.click('#bulk-remove');
  await page.click('#c-cancel');
  check(!(await page.isVisible('#confirm')) && (await applies()).length === 8, 'Cancel removes nothing');

  // Settings: remove everything
  await page.click('#nav button[data-view="settings"]');
  check((await page.textContent('#remove-all-n')).includes(`${shownInstalled} plugins installed`), 'Settings says how many plugins are installed');
  await page.click('#remove-all');
  check((await page.textContent('#c-title')) === 'Remove everything?', 'Remove everything asks first');
  await page.click('#c-ok');
  const all = await nextApply(9);
  check(all.install.length === 0 && new Set(all.remove.map(([id]) => id)).size === shownInstalled, 'Remove everything takes out every installed plugin');
  check(JSON.stringify(all.extras_remove.sort()) === '["chains","remote"]', 'and the extras that are on');
  check((await page.textContent('#n-installed')) === '' && (await page.isDisabled('#remove-all')), 'nothing is left installed');

  // a running DAW: asked to close it before VST3/CLAP files change; Cancel does nothing
  await page.evaluate(() => (window.__hosts = ['REAPER']));
  await page.click('#nav button[data-view="all"]');
  await page.click('.card[data-id="delay"] .card-foot button');
  await page.waitForSelector('#confirm:not([hidden])');
  check((await page.textContent('#c-title')) === 'Close REAPER first?', 'a running DAW is named before installing VST3/CLAP');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-daw.png') });
  await page.click('#c-cancel');
  check((await applies()).length === 9, 'Cancel installs nothing');
  await page.click('.card[data-id="delay"] .card-foot button');
  await page.waitForSelector('#confirm:not([hidden])');
  await page.click('#c-ok');
  const daw = await nextApply(10);
  check(daw.install.length === 4 && daw.install.every(([id]) => id === 'delay'), 'Continue installs anyway');
  await page.evaluate(() => (window.__hosts = []));

  // check and repair: all fine, then one damaged plugin file
  await page.click('#nav button[data-view="settings"]');
  await page.click('#verify');
  await page.waitForFunction(() => document.getElementById('toast').textContent.includes('match'));
  check((await page.textContent('#toast')).startsWith('All 4 plugin files match release 2.2'), 'check says everything matches');
  await page.evaluate(() => (window.__broken = [['delay', 'vst3']]));
  await page.click('#verify');
  await page.waitForSelector('#confirm:not([hidden])');
  check((await page.textContent('#c-title')) === 'Repair 1 plugin file?' && (await page.textContent('#c-text')).includes('Delay VST3'), 'check lists what to repair');
  await page.click('#c-ok');
  const fix = await nextApply(11);
  check(JSON.stringify(fix) === JSON.stringify({ install: [['delay', 'vst3']], remove: [] }), 'Repair installs the damaged file again');

  // the Hub updates itself; when it can't put the file in place it shows where it is
  await page.click('#hub-self');
  await page.waitForFunction(() => window.__calls.some(([c, p]) => c === 'reveal' && String(p).endsWith('.AppImage')));
  check((await calls()).some(([c]) => c === 'hub_self_update'), 'Update the Hub downloads it in the Hub, and shows the file when it has to be opened by hand');

  // roll Delay back to the release before, then update it again
  await page.click('#nav button[data-view="all"]');
  await page.click('.card[data-id="delay"]');
  check((await page.textContent('#d-rollback')) === 'Roll back to 2.1', 'the plugin page offers the release before');
  await page.click('#d-rollback');
  check((await page.textContent('#c-title')) === 'Roll Delay back to 2.1?', 'roll back asks first');
  await page.click('#c-ok');
  const back = await nextApply(12);
  check(back.from === '2.1' && back.install.length === 4 && back.install.every(([id]) => id === 'delay'), 'roll back installs every format of Delay from 2.1');
  check((await page.textContent('#d-formats')).includes('kept at 2.1'), 'the plugin page says it is kept at 2.1');
  check((await page.textContent('#d-rollback')) === 'Update to 2.2', 'and offers to update it again');
  await page.click('#d-rollback');
  const fwd = await nextApply(13);
  check(!fwd.from && fwd.install.length === 4, 'Update installs the latest again');
  await page.keyboard.press('Escape');

  // the list for another computer: save it, then install from one
  await page.click('#nav button[data-view="settings"]');
  await page.click('#export');
  await page.waitForFunction(() => window.__calls.some(([c, p]) => c === 'reveal' && String(p).endsWith('Selection.json')));
  check((await calls()).some(([c]) => c === 'hub_export'), 'Save the list writes the file and shows it');
  await page.setInputFiles('#import-file', { name: 'bad.json', mimeType: 'application/json', buffer: Buffer.from('{"x":1}') });
  await page.waitForFunction(() => document.getElementById('toast').textContent.includes('not a NULL JSFX list'));
  check(true, 'a file that is not a list is refused');
  const list = { kind: 'null-jsfx-selection', release: '2.2', plugins: { tilt: ['jsfx', 'clap'], delay: ['jsfx'], nope: ['jsfx'] }, extras: ['fonts'] };
  await page.setInputFiles('#import-file', { name: 'NULL-JSFX-Selection.json', mimeType: 'application/json', buffer: Buffer.from(JSON.stringify(list)) });
  await page.waitForSelector('#confirm:not([hidden])');
  check((await page.textContent('#c-title')) === 'Install 1 plugin from the list?', 'the list asks for what is missing here');
  await page.click('#c-ok');
  const imp = await nextApply(14);
  check(JSON.stringify(imp.install) === '[["tilt","jsfx"],["tilt","clap"]]' && JSON.stringify(imp.extras) === '["fonts"]', 'installs the missing plugin files and extras from the list');

  // Starter profiles: a ready-made pick of plugins and extras, installed with one button
  check(catalog.profiles.length === 7 && (await page.locator('#nav-profiles button').count()) === 7, 'the seven starter profiles are in the menu');
  const mix = catalog.profiles.find((x) => x.id === 'mixing');
  await page.click('#nav button[data-view="profile:mixing"]');
  check((await page.locator('.card').count()) === mix.plugins.length && (await page.locator('.card[data-id="rack"]').count()) === 1, 'a profile lists its plugins, the Rack too');
  check((await page.textContent('#bulk')).startsWith('Install the Mixing profile ('), 'the profile has one install button');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-profile.png') });
  await page.click('#bulk');
  const prof = await nextApply(15);
  check(prof.install.some(([id, f]) => id === 'rack' && (f === 'vst3' || f === 'clap')) && prof.install.some(([id]) => id === 'parametric_eq') && prof.install.every(([id]) => mix.plugins.includes(id)), 'installs the missing plugins of the profile, the Rack as VST3 or CLAP');
  check(prof.extras.includes('presets') && prof.extras.every((x) => mix.extras.includes(x)) && !prof.extras.includes('fonts'), 'and turns on the extras of the profile that are off (fonts are on from the list)');
  await page.click('#nav button[data-view="profile:mixing"]');
  check(await page.isHidden('#bulk'), 'a profile that is all installed has nothing left to install');

  // Drum Kit and Sample Keys: installing one while the sounds are off asks whether to bring them
  await page.click('#nav button[data-view="all"]');
  await page.click('.card[data-id="drum_kit"] button[data-act="install"]');
  await page.waitForSelector('#confirm:not([hidden])');
  check((await page.textContent('#c-cancel')) === 'Without sounds' && (await page.textContent('#c-ok')) === 'Install with sounds', 'Drum Kit asks: with or without its sounds');
  await page.click('#c-cancel');
  const dk = await nextApply(16);
  check(dk.install.some(([id]) => id === 'drum_kit') && !dk.extras.includes('sounds'), 'without sounds: only the plugin');
  await page.click('.card[data-id="sample_keys"] button[data-act="install"]');
  await page.waitForSelector('#confirm:not([hidden])');
  await page.click('#c-ok');
  const sk = await nextApply(17);
  check(sk.install.some(([id]) => id === 'sample_keys') && JSON.stringify(sk.extras) === '["sounds"]', 'with sounds: the plugin and the sounds extra');

  // the kits and instruments: picked under Extras, only those ticked are asked for
  await page.click('#nav button[data-view="extras"]');
  await page.click('.extra[data-id="sounds"] button[data-sounds]');
  await page.waitForSelector('#sound-pick:not([hidden])');
  const sets = catalog.sounds.sets.filter((x) => x.id !== 'null_jsfx_kits/kit-16');
  check((await page.locator('#sp-list input').count()) === sets.length && (await page.locator('#sp-list input:checked').count()) === sets.length, `the ${sets.length} kits and instruments, all ticked while all are here`);
  check((await page.locator('#sp-list legend').allTextContents()).join() === 'Drum Kit,Sample Keys', 'grouped by plugin');
  check((await page.textContent('#sp-total')) === `${sets.length} of ${sets.length}, ${(sets.length * 4).toFixed(1)} MB`, 'the count and size of the pick');
  await page.click('#sp-none');
  check(await page.isDisabled('#sp-ok'), 'nothing ticked: nothing to apply');
  await page.check('#sp-list input[value="null_jsfx_kits/swirly"]');
  await page.check('#sp-list input[value="null_jsfx_keys/strings"]');
  check((await page.textContent('#sp-total')) === `2 of ${sets.length}, 8.0 MB`, 'the total follows the ticks');
  await page.keyboard.press('Escape');
  check(await page.isHidden('#sound-pick') && (await applies()).length === 17, 'Escape closes the picker and changes nothing');
  await page.click('.extra[data-id="sounds"] button[data-sounds]');
  await page.waitForSelector('#sound-pick:not([hidden])');
  await page.click('#sp-none');
  await page.check('#sp-list input[value="null_jsfx_kits/swirly"]');
  await page.check('#sp-list input[value="null_jsfx_keys/strings"]');
  await page.click('#sp-ok');
  const pickReq = await nextApply(18);
  check(JSON.stringify(pickReq.extras) === '["sounds"]' && JSON.stringify(pickReq.sound_sets) === '["null_jsfx_kits/swirly","null_jsfx_keys/strings"]', 'Apply asks for the sounds with only the two ticked');
  await page.waitForFunction(() => document.querySelector('.extra[data-id="sounds"] .st').textContent.includes('2 kits and instruments'));
  check(true, 'the sounds say how many are picked');
  await page.click('.extra[data-id="sounds"] button[data-sounds]');
  await page.waitForSelector('#sound-pick:not([hidden])');
  check((await page.locator('#sp-list input:checked').count()) === 2, 'the picker opens with the earlier pick');
  await page.click('#sp-cancel');
  await page.click('#nav button[data-view="all"]');
  await page.click('.card[data-id="delay"] button[data-act="remove"]');
  check((await page.textContent('#c-cancel')) === 'Cancel', 'other questions keep their Cancel');
  await page.click('#c-cancel');
  check((await applies()).length === 18, 'Cancel still does nothing');

  // Greek: every part of the page, with nothing left untranslated
  check((await calls()).some(([c, a]) => c === 'hub_save_settings' && a.settings.language === 'en'), 'the first start saves the computer\'s language (English here)');
  await page.click('#nav button[data-view="settings"]');
  await page.selectOption('#set-lang', 'el');
  await page.waitForFunction(() => document.querySelector('#nav button[data-view="settings"]').textContent === 'Ρυθμίσεις');
  check((await calls()).some(([c, a]) => c === 'hub_save_settings' && a.settings.language === 'el'), 'the language is saved');
  check((await page.textContent('#view-settings h2')) === 'Ρυθμίσεις' && (await page.textContent('#verify')) === 'Έλεγχος εγκατεστημένων αρχείων', 'Settings in Greek');
  check((await page.getAttribute('#search', 'placeholder')).startsWith('Αναζήτηση'), 'the search box in Greek');
  for (const v of ['all', 'installed', 'extras', 'group:one-slider', 'profile:podcast', 'profile:mixing', 'profile:sound-design', 'news', 'settings']) await page.click(`#nav button[data-view="${v}"]`);
  await page.click('#nav button[data-view="all"]');
  check((await page.textContent('.card[data-id="amp_simulator"] .card-foot button')) === 'Εγκατάσταση', 'card buttons in Greek');
  await page.click('.card[data-id="tilt"]');
  check((await page.textContent('#d-play')) === 'Αναπαραγωγή', 'the plugin page in Greek');
  if (shots) await page.screenshot({ path: path.join(shots, 'hub-greek.png') });
  await page.click('#d-rollback');
  await page.click('#c-cancel');
  await page.keyboard.press('Escape');
  await page.click('.card[data-id="delay"] button[data-act="remove"]');
  await page.click('#c-cancel');
  const missingEl = await page.evaluate(() => [...TR_MISSING]);
  check(missingEl.length === 0, `every text shown has its Greek ${missingEl.join(' | ')}`);
  // and every text the code can show, read from the sources
  const vm = require('vm');
  const ctx = {};
  vm.runInNewContext(fs.readFileSync(path.join(hub, 'ui/i18n.js'), 'utf8') + ';this.EL = EL;', ctx);
  const js = fs.readFileSync(path.join(hub, 'ui/hub.js'), 'utf8');
  const html = fs.readFileSync(path.join(hub, 'ui/index.html'), 'utf8');
  const keys = new Set();
  for (const m of js.matchAll(/\btr\(\s*(?:[^()"'`]*\?\s*)?(["'])((?:(?!\1)[^\\]|\\.)*)\1(?:\s*:\s*(?:[^()"'`]*\?\s*)?(["'])((?:(?!\3)[^\\]|\\.)*)\3)*/g)) {
    keys.add(m[2]);
    if (m[4]) keys.add(m[4]);
  }
  for (const m of js.matchAll(/plural\([^,]+,\s*"([^"]+)",\s*"([^"]+)"\)/g)) { keys.add(m[1]); keys.add(m[2]); }
  for (const m of html.matchAll(/<(\w+)[^>]*\sdata-t(?=[\s>])[^>]*>([^<]*)</g)) keys.add(m[2].replace(/\s+/g, ' ').trim().replace(/&gt;/g, '>').replace(/&amp;/g, '&'));
  keys.delete('');
  const noGreek = [...keys].filter((k) => !(k in ctx.EL));
  check(keys.size > 100 && noGreek.length === 0, `all ${keys.size} texts in the sources have their Greek ${noGreek.join(' | ')}`);
  await page.click('#nav button[data-view="settings"]');
  await page.selectOption('#set-lang', 'en');

  // What's new
  await page.click('#nav button[data-view="news"]');
  check((await page.textContent('#news-title')).startsWith('Release 2.2'), "What's new shows the release");
  check((await page.locator('#news li').count()) === 2, 'release notes render as a list');

  // the Hub download link and the others open in the browser
  await page.click('#hub-update a[data-ext]');
  check((await calls()).some(([c, u]) => c === 'open' && u.endsWith('NULL-JSFX-Hub-Linux.AppImage')), 'the new Hub link opens the download');
  await page.click('.side-foot a[href*="/support/"]');
  check((await calls()).some(([c, u]) => c === 'open' && u === 'https://nulljsfx.tech/support/'), 'the support link opens outside the Hub');

  // a computer whose window cannot play media (Linux without GStreamer's audio output, #215):
  // the plugin page opens with the screenshot and without the demo, and creates no media element
  const quiet = await browser.newPage({ viewport: { width: 1280, height: 820 } });
  quiet.on('pageerror', (e) => errors.push(String(e)));
  await quiet.route('https://nulljsfx.tech/**', (route) => {
    const file = path.join(root, new URL(route.request().url()).pathname);
    if (fs.existsSync(file)) route.fulfill({ path: file });
    else route.abort();
  });
  await quiet.addInitScript(() => { window.__noMedia = true; });
  await quiet.addInitScript(mock, catalog);
  await quiet.goto('file://' + path.join(hub, 'ui/index.html'));
  await quiet.click('.card[data-id="tilt"]');
  await quiet.waitForSelector('#detail:not([hidden])');
  const tilt = catalog.plugins.find((p) => p.id === 'tilt');
  check((await quiet.locator('#d-shot video').count()) === 0 && (await quiet.getAttribute('#d-shot img', 'src')) === tilt.shot, 'without media the plugin page shows the screenshot, no video');
  check(await quiet.isHidden('#d-demo'), 'without media the plugin page has no demo');
  check(await quiet.evaluate(() => [...document.querySelectorAll('audio, video')].length === 0), 'without media the page holds no audio or video element');
  await quiet.close();

  // a video this computer cannot decode gives way to the screenshot
  await page.click('#nav button[data-view="all"]');
  await page.click('.card[data-id="tilt"]');
  await page.waitForSelector('#detail:not([hidden]) #d-shot video');
  await page.evaluate(() => document.querySelector('#d-shot video').dispatchEvent(new Event('error')));
  check((await page.locator('#d-shot video').count()) === 0 && (await page.locator('#d-shot img').count()) === 1, 'a video that cannot play gives way to the screenshot');
  await page.keyboard.press('Escape');

  // the Hub's CSP allows no inline handlers: they would silently do nothing there
  const src = fs.readFileSync(path.join(hub, 'ui/index.html'), 'utf8') + fs.readFileSync(path.join(hub, 'ui/hub.js'), 'utf8');
  check(!/\son[a-z]+\s*=\s*["']/.test(src), 'no inline event handlers (blocked by the CSP)');
  check(errors.length === 0, `no page errors ${errors.join('; ')}`);
  await browser.close();
  if (failed) {
    console.log(`${failed} checks failed`);
    process.exit(1);
  }
  console.log('all checks passed');
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
