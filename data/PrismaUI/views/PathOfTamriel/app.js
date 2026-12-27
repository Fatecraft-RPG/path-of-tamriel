// Opens and closes the screens, and listens for keys.
'use strict';
const TABS = ['crafting', 'skills', 'stash', 'filter', 'settings'];

function shell() {
	const magic = S.screen === 'skills', station = S.screen === 'crafting' && S.station;
	$('#shell').replaceChildren(h('header.top', {}, h('nav', {}, TABS.map(id => h('button', { type: 'button', class: id === S.screen ? 'on' : '', 'aria-current': id === S.screen ? 'page' : null, onclick: () => show(id) }, icon(SCREENS[id].icon), h('span', {}, t('nav.' + id)), setting(SCREENS[id].key) ? h('kbd', {}, keyName(setting(SCREENS[id].key))) : null))),
		h('div.top-end', {}, magic || station ? button(t(magic ? 'vanilla.magic' : 'vanilla.station'), () => { post({ op: 'ui.vanilla', menu: magic ? 'magic' : 'station' }); hide(); }, 'quiet') : null, button([icon('cross'), h('span', {}, t('close')), h('kbd', {}, 'Esc')], close, 'quiet', { id: 'close' }))), h('main', { id: 'screen' }));
}
async function show(id) {
	if (!SCREENS[id]) return;
	if (S.screen === 'filter' && id !== 'filter' && filterDirty() && !await confirmBox(t('filter.leaveTitle'), t('filter.leaveText'), t('filter.leaveYes'))) return;
	if (S.screen === 'filter' && id !== 'filter' && filterDirty()) Loot.content = JSON.parse(Loot.saved);
	S.screen = id;
	shell();
	$('#shell').hidden = false;
	SCREENS[id].open();
}
function hide() { S.screen = ''; $('#shell').hidden = true; $('#shell').replaceChildren(); hudLoot(); hudSkills(); }
async function close() {
	if (S.screen === 'filter' && filterDirty() && !await confirmBox(t('filter.leaveTitle'), t('filter.leaveText'), t('filter.leaveYes'))) return;
	if (filterDirty()) Loot.content = JSON.parse(Loot.saved);
	hide();
	post({ op: 'ui.close' });
}
RECEIVE.open = async m => {
	S.station = m.station;
	await refreshState();
	show(m.screen);
};
/// Everything the screens need before they can draw. Runs again when the mod's files are reloaded.
async function start() {
	const [settings] = await Promise.all([ask('settings.get'), refreshContent(), refreshState()]);
	if (settings.ok) { S.presets = settings.presets; useSettings(settings.groups); }
	hudLoot();
	hudSkills();
}
document.addEventListener('contextmenu', e => e.preventDefault());
document.addEventListener('keydown', e => {
	if (Options.capture || !S.screen) return;
	if (e.key === 'Escape') { e.preventDefault(); return closeDialog ? closeDialog() : close(); }
	if (closeDialog || /^(INPUT|TEXTAREA)$/.test(document.activeElement.tagName) && document.activeElement.type !== 'range') return;
	const code = keyCode(e.code), screen = code && TABS.find(id => setting(SCREENS[id].key) === code);
	if (screen) { e.preventDefault(); screen === S.screen ? close() : show(screen); }
});
hudStart();
// The game adds potSend a moment after the page loads, so wait for it.
const knock = setInterval(() => {
	if (typeof window.potSend !== 'function') return;
	clearInterval(knock);
	post({ op: 'ui.ready' });
	start();
}, 50);
