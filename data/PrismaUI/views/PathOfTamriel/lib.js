// The link to the game, the shared state, and the small pieces every screen is made of.
'use strict';
const $ = selector => document.querySelector(selector);
const S = { screen: '', station: true, content: null, options: null, state: null, values: {}, groups: [], presets: [] };
const SCREENS = {};

// ---- Building the page ---------------------------------------------------------------------------
/// h('button.primary', { onclick }, 'text', child…). Text is always text, never markup.
function h(tag, props, ...kids) {
	const [name, ...classes] = tag.split('.');
	const el = document.createElement(name || 'div');
	if (classes.length) el.className = classes.join(' ');
	for (const key in props) {
		const value = props[key];
		if (value == null || value === false) continue;
		if (key.startsWith('on')) el.addEventListener(key.slice(2), value);
		else if (key === 'class') el.className = (el.className + ' ' + value).trim();
		else if (key === 'style') for (const p in value) el.style.setProperty(p, value[p]);
		else if (key === 'value' || key === 'checked' || key === 'disabled') el[key] = value;
		else el.setAttribute(key, value === true ? '' : value);
	}
	add(el, kids);
	return el;
}
function add(el, kids) {
	for (const kid of kids.flat(9))
		if (kid != null && kid !== false && kid !== '') el.append(kid);
	return el;
}
function icon(name, cls) {
	const el = document.createElement('span');
	el.className = 'icon ' + (cls || '');
	el.innerHTML = '<svg viewBox="0 0 48 48" aria-hidden="true">' + (ICONS[name] || ICONS.currency) + '</svg>';
	return el;
}
const button = (label, onclick, cls, more) => h('button', { type: 'button', class: cls || '', onclick, ...more }, label);

/// A drop-down made from ordinary elements, because the game's browser can't open native ones.
function choice(id, value, options, onpick, hint) {
	const current = options.find(o => o[0] === value);
	const box = h('div.choice', { id });
	const close = e => { if (!e || !box.contains(e.target)) { box.classList.remove('open'); document.removeEventListener('mousedown', close); } };
	add(box, [h('button', { type: 'button', 'aria-haspopup': 'listbox', onclick: () => {
		if (box.classList.toggle('open')) document.addEventListener('mousedown', close); else close();
	} }, h('span', {}, current ? current[1] : value === undefined ? hint : String(value)), icon('down')),
	h('div.choice-list', { role: 'listbox' }, options.map(([v, label]) => h('button', { type: 'button', role: 'option', class: v === value ? 'on' : '', onclick: () => { close(); onpick(v); } }, label)))]);
	return box;
}
const toggle = (id, on, onflip, label) => h('button.toggle', { type: 'button', id, role: 'switch', 'aria-checked': on ? 'true' : 'false', 'aria-label': label, class: on ? 'on' : '', onclick: () => onflip(!on) }, h('i'), h('span', {}, t(on ? 'on' : 'off')));
function number(id, value, min, max, step, onset, label) {
	return h('input', { type: 'number', id, value: value ?? '', min, max, step: step || 'any', 'aria-label': label, onchange: e => {
		const n = parseFloat(e.target.value);
		if (Number.isFinite(n)) onset(n); else e.target.value = value ?? '';
	} });
}
const searchBox = (id, value, oninput) => h('input.search', { type: 'text', id, value, placeholder: t('search'), 'aria-label': t('search'), oninput: e => oninput(e.target.value) });
const matches = (text, query) => query.toLowerCase().split(/\s+/).every(word => text.toLowerCase().includes(word));
const fmt = n => String(Math.round(n * 100) / 100);
const percent = n => n >= 10 ? Math.round(n) + '%' : n >= 1 ? n.toFixed(1) + '%' : n > 0 ? Math.max(n, 0.01).toFixed(2) + '%' : '0%';

// ---- The link to the game ------------------------------------------------------------------------
let lastId = 0;
const waiting = new Map();
function post(message) {
	if (typeof window.potSend === 'function') window.potSend(JSON.stringify(message));
}
/// Asks the rules engine for something. The answer always arrives, and always has "ok".
function ask(op, data) {
	return new Promise(resolve => {
		const id = ++lastId;
		waiting.set(id, resolve);
		post({ ...data, op, id });
	});
}
/// The same, but shows a refusal and returns null.
async function tryAsk(op, data) {
	const answer = await ask(op, data);
	if (answer.ok) return answer;
	toast(answer.message || t('broken', answer.error), 'bad');
	return null;
}
const RECEIVE = { answer(m) { const done = waiting.get(m.id); waiting.delete(m.id); if (done) done(m); } };
window.potReceive = text => {
	const m = JSON.parse(text);
	if (RECEIVE[m.type]) RECEIVE[m.type](m);
};

// ---- State ---------------------------------------------------------------------------------------
const table = (name, id) => (S.content && S.content[name] || []).find(e => e.id === id);
const owned = key => { const e = S.state.wallet.find(w => w.key === key); return e ? e.count : 0; };
const itemBy = uid => S.state.items.find(i => i.uid === uid);
const setting = id => S.values[id];
function useSettings(groups) {
	S.groups = groups;
	for (const g of groups) for (const s of g.settings) S.values[s.id] = s.value;
	document.documentElement.style.setProperty('--scale', (S.values['ui.scale'] || 100) / 100);
	document.documentElement.classList.toggle('still', S.values['ui.animations'] === false);
}
/// Works a partial answer into what we know, so a craft doesn't have to send the whole stash again.
function merge(answer) {
	for (const item of answer.items || []) {
		const at = S.state.items.findIndex(i => i.uid === item.uid);
		if (at < 0) S.state.items.push(item); else S.state.items[at] = item;
	}
	if (answer.removed) S.state.items = S.state.items.filter(i => !answer.removed.includes(i.uid));
	for (const entry of answer.wallet || []) {
		const at = S.state.wallet.findIndex(w => w.key === entry.key);
		if (at < 0) S.state.wallet.push(entry); else S.state.wallet[at] = entry;
	}
	S.state.wallet = S.state.wallet.filter(w => w.count > 0);
	if (answer.loadouts) S.state.loadouts = answer.loadouts;
}
async function refreshState() { const a = await ask('state'); if (a.ok) S.state = a.state; }
async function refreshContent() { const a = await ask('content'); if (a.ok) { S.content = a.content; S.options = a.filterOptions; } }

// ---- Drawing -------------------------------------------------------------------------------------
/// Draws the open screen again, keeping scroll positions and the field being typed in.
function draw() {
	const root = $('#screen'), screen = SCREENS[S.screen];
	if (!root || !screen || !S.state || !S.content) return;
	const scroll = new Map([...root.querySelectorAll('[data-keep]')].map(e => [e.dataset.keep, e.scrollTop]));
	const active = document.activeElement, focus = active && root.contains(active) ? active.id : '';
	const caret = focus && active.type === 'text' ? [active.selectionStart, active.selectionEnd] : null;
	root.className = 'screen ' + S.screen;
	root.replaceChildren();
	add(root, [screen.render()]);
	for (const el of root.querySelectorAll('[data-keep]')) el.scrollTop = scroll.get(el.dataset.keep) || 0;
	const next = focus && document.getElementById(focus);
	if (next) { next.focus({ preventScroll: true }); if (caret) next.setSelectionRange(...caret); }
}
function toast(text, cls) {
	const el = h('div.toast', { class: cls, role: 'status' }, text);
	$('#toasts').append(el);
	setTimeout(() => el.remove(), cls === 'bad' ? 5000 : 3500);
	while ($('#toasts').children.length > 4) $('#toasts').firstChild.remove();
}
/// Asks before something that can't be undone. Resolves to true or false.
function confirmBox(title, text, yes) {
	return new Promise(resolve => {
		const box = $('#dialog');
		const done = answer => { box.hidden = true; box.replaceChildren(); closeDialog = null; resolve(answer); };
		closeDialog = () => done(false);
		box.replaceChildren(h('div.dialog', { role: 'alertdialog', 'aria-label': title }, h('h2', {}, title), h('p', {}, text), h('div.row.end', {}, button(t('cancel'), () => done(false)), button(yes, () => done(true), 'primary', { id: 'dialog-yes' }))));
		box.hidden = false;
		$('#dialog-yes').focus();
	});
}
let closeDialog = null;

// ---- Pieces several screens use ------------------------------------------------------------------
const tierName = tier => (table('tiers', String(tier)) || { name: t('item.tier', tier) }).name;
const tierLabel = tier => setting('ui.tierNumbers') === false ? tierName(tier) : `${tierName(tier)} (${tier})`;
const tierChip = tier => h('span.tier', { class: 't' + tier }, tierLabel(tier));
const rowLabel = item => [h('b', { class: 'r-' + item.rarity }, item.name), h('small', {}, item.className, ' · ', tierLabel(item.tier))];

function modLine(mod, cls) {
	return h('div.mod', { class: cls || '' }, h('span', {}, mod.text, mod.beyond ? h('em', {}, ' ' + t('item.beyond')) : null), h('small', { title: mod.name }, mod.name, ' ', h('span.tier', { class: 't' + mod.tier }, String(mod.tier))));
}
/// One item with everything on it. options: fresh (modifier ids to highlight), socket, onsocket.
function itemCard(item, options = {}) {
	const sides = side => {
		const list = item.mods.filter(m => m.side === side);
		const open = item.rarity === 'unique' ? 0 : Math.max(0, item.perSide - list.length);
		return h('div.side', {}, h('h4', {}, t(side === 'prefix' ? 'item.prefixes' : 'item.suffixes')), list.map(m => modLine(m, options.fresh && options.fresh.has(m.id) ? 'fresh' : '')), Array.from({ length: open }, () => h('div.mod.open', {}, t('item.open'))));
	};
	const stats = ['damage', 'speed', 'armour'].filter(k => item.stats[k]).map(k => h('span', {}, t('stat.' + k), ' ', h('b', {}, fmt(item.stats[k]))));
	if (item.temper) stats.push(h('span', {}, t('item.temper', item.temper, item.temperMax)));
	return h('article.item', { class: 'b-' + item.rarity },
		h('header', {}, icon(itemIcon(item.class, item.tags), 'r-' + item.rarity), h('div', {}, h('h3', { class: 'r-' + item.rarity }, item.name), h('p', {}, t('rarity.' + item.rarity), ' ', item.className.toLowerCase(), ' · ', tierChip(item.tier), ' · ', t('item.level', item.level)))),
		h('div.stats', {}, stats, item.requirement > 0 ? h('span', { class: item.usable ? '' : 'bad' }, t('item.requires', tOr('skill.' + item.useSkill, item.useSkill), fmt(item.requirement))) : null, item.inUse.map(i => h('span', {}, t('item.inUse', i + 1)))),
		item.locked ? h('div.fate', {}, icon('lock'), h('span', {}, item.fate ? [h('b', {}, item.fate.name), ' ', item.fate.description] : t('item.locked'))) : null,
		item.rarity === 'normal' && !item.mods.length ? h('p.plain', {}, t('item.plain')) : h('div.sides', {}, sides('prefix'), sides('suffix')),
		item.maxSockets || item.sockets.length ? h('div.sockets', {}, h('h4', {}, t('item.sockets')), h('div.row', {}, item.sockets.map((s, i) => socketDot(item, s, i, options)), item.sockets.length ? null : h('small', {}, t('item.noSockets'))),
			item.sockets.filter(s => s.augment).map(s => h('div.mod', {}, h('span', {}, s.text), h('small', {}, s.name, ' ', h('span.tier', { class: 't' + s.tier }, String(s.tier)))))) : null);
}
function socketDot(item, socket, index, options) {
	const name = socket.augment ? `${socket.name} (${socket.tier})` : t('item.socketEmpty');
	return h('button.socket', { type: 'button', title: name, 'aria-label': name, class: (socket.augment ? 'full t' + socket.tier : '') + (options.socket === index ? ' on' : ''), disabled: !options.onsocket, onclick: () => options.onsocket && options.onsocket(index) }, h('i'));
}
const groupTabs = (value, onpick) => h('div.tabs', {}, ['all', ...S.options.groups].map(g => button(t('group.' + g), () => onpick(g), g === value ? 'on' : '')));
const RARITIES = ['normal', 'magic', 'rare', 'unique'];
const byBest = (a, b) => RARITIES.indexOf(b.rarity) - RARITIES.indexOf(a.rarity) || a.tier - b.tier || a.name.localeCompare(b.name);
/// The ten tiers of one material as a row of cells. entries: map from tier to count.
function ladder(counts, selected, onpick, blocked) {
	return h('div.ladder', {}, Array.from({ length: 10 }, (_, i) => 9 - i).map(tier => h('button', { type: 'button', title: tierLabel(tier), 'aria-label': `${tierLabel(tier)}: ${counts[tier] || 0}`, class: `t${tier}` + (tier === selected ? ' on' : '') + (counts[tier] ? '' : ' empty') + (blocked && blocked(tier) ? ' blocked' : ''), onclick: () => onpick(tier) }, h('span', {}, tierName(tier)), h('b', {}, String(counts[tier] || 0)))));
}
const countsOf = (kind, id) => { const out = {}; for (const w of S.state.wallet) if (w.kind === kind && (w.id || '') === (id || '')) out[w.tier] = w.count; return out; };
const panel = (title, cls, ...kids) => h('section.panel', { class: cls || '' }, title ? h('h2', {}, title) : null, kids);
