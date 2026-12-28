// Settings: every setting, presets, an editor for the game's content, problems found in the files, and test tools.
'use strict';
const Options = { page: 'controls', search: '', advanced: false, capture: '', name: '', table: '', entry: '', find: '', tables: [], entries: [], changed: {}, problems: [], item: { class: '', rarity: 'rare', tier: -1 }, source: 'enemy', kills: 1000, drops: null };

async function settingSet(id, value) {
	const answer = await tryAsk('settings.set', { setting: id, value });
	if (answer) useSettings(answer.groups);
	if (id === 'loadouts.count' || id === 'debug.tools') await refreshState();
	draw();
}
async function settingReset(what) {
	const answer = await tryAsk('settings.reset', what);
	if (answer) useSettings(answer.groups);
	draw();
}
RECEIVE.key = m => {
	const id = Options.capture;
	Options.capture = '';
	if (!id) return;
	if (m.code === 1) return draw();
	settingSet(id, m.code);
};
async function openTable(id) {
	Object.assign(Options, { table: id, entry: '', find: '' });
	const a = await tryAsk('edit.list', { table: id });
	if (a) { Object.assign(Options, { entries: a.entries, changed: a.changed, entry: (a.entries[0] || { id: '' }).id }); draw(); }
}
async function contentSet(op, data) {
	const a = await tryAsk('edit.' + op, { table: Options.table, entry: Options.entry, ...data });
	if (a) { Object.assign(Options, { entries: a.entries, changed: a.changed }); await refreshContent(); }
	draw();
}

SCREENS.settings = {
	icon: 'settings', key: 'keys.settings',
	open() { draw(); this.load(); },
	async load() {
		if (Options.page === 'content') { const a = await ask('edit.tables'); Options.tables = a.tables || []; }
		if (Options.page === 'problems') { const a = await ask('problems'); Options.problems = a.problems || []; }
		draw();
	},
	go(page) { Object.assign(Options, { page, search: '', table: '', capture: '' }); draw(); this.load(); },
	render() {
		const extra = [['presets', 'settings.presets'], ['content', 'settings.content'], ['problems', 'settings.problems'], ['tests', 'settings.tests']];
		const special = extra.some(e => e[0] === Options.page) && !Options.search;
		return [h('nav.panel.pages', { 'data-keep': 'settings-pages' }, searchBox('settings-search', Options.search, v => { Options.search = v; draw(); }), S.groups.map(g => button([g.label, g.settings.some(s => s.changed) ? h('i.dot', { title: t('settings.changed') }) : null], () => this.go(g.id), g.id === Options.page && !Options.search ? 'on' : '')), h('hr'), extra.map(([id, label]) => button(t(label), () => this.go(id), id === Options.page && !Options.search ? 'on' : ''))),
			h('section.panel.page', { 'data-keep': 'settings-' + (Options.search ? 'search' : Options.page + Options.table) }, special ? this[Options.page]() : this.group())];
	},
	group() {
		const query = Options.search, group = S.groups.find(g => g.id === Options.page) || S.groups[0];
		const list = query ? S.groups.flatMap(g => g.settings.filter(s => matches(g.label + ' ' + s.label + ' ' + s.help, query))) : group.settings.filter(s => Options.advanced || !s.advanced || s.changed);
		const hasAdvanced = !query && group.settings.some(s => s.advanced);
		return [query ? h('h2', {}, t('settings.found', list.length)) : [h('h2', {}, group.label), group.help ? h('p.note', {}, group.help) : null],
			hasAdvanced ? h('label.inline', {}, h('span', {}, t('settings.advanced')), toggle('advanced', Options.advanced, on => { Options.advanced = on; draw(); }, t('settings.advanced'))) : null, list.map(s => this.row(s)),
			!query && group.settings.some(s => s.changed) ? button(t('settings.resetGroup'), async () => { if (await confirmBox(t('settings.resetTitle'), t('settings.resetText'), t('settings.reset'))) settingReset({ group: group.id }); }) : null];
	},
	row(s) {
		const shown = v => s.type === 'toggle' ? t(v ? 'on' : 'off') : s.type === 'key' ? keyName(v) : String(v);
		return h('div.setting', { class: s.changed ? 'changed' : '' }, h('div', {}, h('b', {}, s.label), s.help ? h('p', {}, s.help) : null, s.restart ? h('p', {}, t('settings.restart')) : null), h('div.control', {}, this.control(s)), h('div.reset', {}, s.changed ? button(t('settings.reset'), () => settingReset({ setting: s.id }), 'quiet', { title: t('settings.default', shown(s.default)) }) : null));
	},
	control(s) {
		const id = 'set-' + s.id, set = v => settingSet(s.id, v);
		if (s.type === 'toggle') return toggle(id, s.value, set, s.label);
		if (s.type === 'choice') return choice(id, s.value, s.options.map(o => [o, o]), set);
		if (s.type === 'text') return h('input', { type: 'text', id, value: s.value, 'aria-label': s.label, onchange: e => set(e.target.value) });
		if (s.type === 'key') return [button(Options.capture === s.id ? t('settings.press') : keyName(s.value), () => { Options.capture = Options.capture === s.id ? '' : s.id; post({ op: 'ui.capture', on: !!Options.capture }); draw(); }, 'key' + (Options.capture === s.id ? ' on' : ''), { id }), s.value ? button(icon('cross'), () => { if (Options.capture) { Options.capture = ''; post({ op: 'ui.capture', on: false }); } set(0); }, 'quiet', { 'aria-label': t('settings.clearKey') }) : null];
		const step = s.step || (s.type === 'integer' ? 1 : (s.max - s.min) <= 10 ? 0.1 : 1);
		return [h('input', { type: 'range', id: id + '-slide', min: s.min, max: s.max, step, value: s.value, 'aria-label': s.label, oninput: e => { document.getElementById(id).value = e.target.value; }, onchange: e => set(Number(e.target.value)) }), number(id, s.value, s.min, s.max, s.type === 'integer' ? 1 : 'any', set, s.label)];
	},
	presets() {
		const use = async p => {
			if (!await confirmBox(t('settings.presetTitle', p.name), t('settings.presetText'), t('settings.usePreset'))) return;
			const a = await tryAsk('settings.preset', { preset: p.id });
			if (a) { useSettings(a.groups); (a.rejected || []).forEach(r => toast(r, 'bad')); await refreshState(); draw(); }
		};
		const save = async () => { if (await tryAsk('settings.save-preset', { name: Options.name })) { toast(t('settings.savedPreset')); const a = await ask('settings.get'); S.presets = a.presets; Options.name = ''; draw(); } };
		return [h('h2', {}, t('settings.presets')), h('p.note', {}, t('settings.presetsHelp')), S.presets.map(p => h('div.setting', {}, h('div', {}, h('b', {}, p.name), h('p', {}, p.help)), h('div.control', {}, button(t('settings.usePreset'), () => use(p), 'primary')), h('div.reset'))),
			h('div.setting', {}, h('div', {}, h('b', {}, t('settings.savePreset'))), h('div.control', {}, h('input', { type: 'text', id: 'preset-name', placeholder: t('settings.presetName'), 'aria-label': t('settings.presetName'), value: Options.name, oninput: e => { Options.name = e.target.value; } }), button(t('save'), save)), h('div.reset'))];
	},
	content() {
		const table = Options.tables.find(x => x.id === Options.table);
		if (!table) return [h('h2', {}, t('settings.content')), h('p.note', {}, t('settings.contentHelp')), h('div.cards', {}, Options.tables.map(x => h('button.card', { type: 'button', onclick: () => openTable(x.id) }, h('b', {}, x.label), h('small', {}, x.changed ? t('settings.contentChanged', x.changed) : ''))))];
		const label = e => e.name || e.id, list = Options.entries.filter(e => matches(label(e) + ' ' + e.id, Options.find)), entry = Options.entries.find(e => e.id === Options.entry);
		return [h('div.row', {}, button([icon('left'), t('settings.contentBack')], () => { Options.table = ''; this.load(); }, 'quiet'), h('h2', {}, table.label)), h('div.content-editor', {}, h('div', {}, searchBox('content-find', Options.find, v => { Options.find = v; draw(); }), h('div.list', { 'data-keep': 'content-list' }, list.map(e => h('button.entry', { type: 'button', class: e.id === Options.entry ? 'on' : '', onclick: () => { Options.entry = e.id; draw(); } }, h('span', {}, h('b', {}, label(e))), Options.changed[e.id] ? h('i.dot') : null)))),
			entry ? h('div', {}, h('h3', {}, label(entry)), table.fields.map(f => this.field(f, entry)), Options.changed[entry.id] ? button(t('settings.contentReset'), () => contentSet('reset')) : null) : null)];
	},
	field(f, entry) {
		const value = entry[f.id] === undefined ? f.default : entry[f.id], id = `edit-${f.id}`, set = v => contentSet('set', { change: { [f.id]: v } });
		const row = control => h('div.field', { class: f.type }, h('span', {}, f.label), control);
		const cells = (values, header, name, onset) => h('div.numbers-row', {}, values.map((v, i) => h('label', {}, h('small', {}, header(i)), number(`${id}-${name}-${i}`, v, undefined, undefined, 'any', n => { const next = values.slice(); next[i] = n; onset(next); }, header(i)))));
		if (f.type === 'text') return row(h('input', { type: 'text', id, value: value ?? '', onchange: e => set(e.target.value) }));
		if (f.type === 'toggle') return row(toggle(id, value !== false, set, f.label));
		if (f.type === 'number') return row(number(id, value, f.min, f.max, 'any', set, f.label));
		if (f.type === 'numbers') {
			// Named numbers. A support has one for each soul gem, or the same for all.
			const names = Object.keys(value || {}), word = k => (table('gauges', k) || {}).name || tOr('num.' + k, k.replace(/([A-Z])/g, ' $1').toLowerCase());
			return names.length ? row(h('div', {}, h('div.numbers-row', {}, names.filter(k => !Array.isArray(value[k])).map(k => h('label', {}, h('small', {}, word(k)), number(`${id}-${k}`, value[k], undefined, undefined, 'any', n => set({ [k]: n }), word(k))))),
				names.filter(k => Array.isArray(value[k])).map(k => h('div', {}, h('h4', {}, word(k)), cells(value[k], g => gemName(g + 1).split(' ')[0], k, next => set({ [k]: next })))))) : null;
		}
		if (f.type === 'weights') return row(h('div.numbers-row', {}, S.options.categories.filter(k => k !== 'other').map(k => h('label', {}, h('small', {}, t('kind.' + k)), number(`${id}-${k}`, (value || {})[k] || 0, 0, undefined, 'any', n => set({ [k]: n }), t('kind.' + k))))));
		if (f.type === 'grades') return row((value || []).map((e, i) => h('div', {}, h('h4', {}, tOr('num.' + e.stat, e.stat) + (e.op === 'more' ? ' (%)' : '')), cells(e.values, g => gemName(g + 1).split(' ')[0], i, next => set(value.map((x, n) => n === i ? { ...x, values: next } : x))))));
		if (f.type === 'effects') return row(Object.entries(value || {}).map(([group, e]) => h('div', {}, h('h4', {}, `${t('group.' + group)}: ${statText(e.stat, NaN).replace('NaN', '…')}`), cells(e.values, i => tierName(9 - i), group, next => set({ [group]: { values: next } })))));
		if (f.type === 'tiers') {
			// Either a list from tier 9 to 0, or an object by tier number for modifiers that skip some tiers.
			const isList = Array.isArray(value), pair = tier => isList ? value[9 - tier] : value && value[tier];
			return row(h('div.numbers-row.pairs', {}, Array.from({ length: 10 }, (_, i) => 9 - i).filter(pair).map(tier => h('label', {}, h('small', {}, tierName(tier)), [0, 1].map(end => number(`${id}-${tier}-${end}`, pair(tier)[end], undefined, undefined, 'any', n => { const next = pair(tier).slice(); next[end] = n; set(isList ? value.map((p, k) => k === 9 - tier ? next : p) : { [tier]: next }); }, `${tierName(tier)}, ${t(end ? 'settings.best' : 'settings.worst')}`))))));
		}
		return null;
	},
	problems() {
		return [h('h2', {}, t('settings.problems')), h('p.note', {}, t(Options.problems.length ? 'settings.problemsHelp' : 'settings.problemsNone')), Options.problems.map(p => h('div.setting', {}, h('div', {}, h('b', {}, p.where), h('p', {}, p.message)), h('div'), h('div'))),
			button(t('settings.reload'), async () => { await tryAsk('reload'); await start(); toast(t('settings.reloaded')); this.load(); })];
	},
	tests() {
		if (!setting('debug.tools')) return [h('h2', {}, t('settings.tests')), h('p.note', {}, t('settings.testsHelp')), button(t('settings.turnOn'), () => settingSet('debug.tools', true), 'primary')];
		const o = Options.item, d = Options.drops, sum = map => Object.values(map).reduce((a, b) => a + b, 0) || 1;
		const make = async () => { const a = await tryAsk('debug.item', { ...o, tier: o.tier }); if (a) { merge(a); toast(t('settings.made', a.items[0].name)); draw(); } };
		const measure = async () => { const a = await tryAsk('debug.loot', { source: Options.source, kills: Options.kills, level: Loot.level || S.state.character.level }); if (a) { Options.drops = a; draw(); } };
		const source = table('sources', Options.source) || S.content.sources[0];
		return [h('h2', {}, t('settings.tests')), h('p.note', {}, t('settings.testsHelp')), button(t('settings.giveAll'), async () => { const a = await tryAsk('debug.give-all', { count: 20 }); if (a) { S.state = a.state; toast(t('settings.given')); draw(); } }, 'primary'),
			h('h3', {}, t('settings.makeItem')), h('div.row', {}, choice('make-class', o.class, [['', t('settings.anyClass')], ...S.options.classes.map(c => [c.id, c.name])], v => { o.class = v; draw(); }), choice('make-rarity', o.rarity, [['', t('settings.anyRarity')], ...S.options.rarities.map(r => [r, t('rarity.' + r)])], v => { o.rarity = v; draw(); }), choice('make-tier', o.tier, [[-1, t('settings.anyTier')], ...Array.from({ length: 10 }, (_, i) => [i, tierLabel(i)])], v => { o.tier = v; draw(); }), button(t('settings.make'), make)),
			h('h3', {}, t('settings.measure')), h('p.note', {}, t('settings.measureHelp')), h('div.row', {}, choice('drop-source', source.id, S.content.sources.map(s => [s.id, s.name]), v => { Options.source = v; draw(); }), h('label.inline', {}, h('span', {}, t('filter.level')), number('drop-level', Loot.level || S.state.character.level, 1, 100, 1, v => { Loot.level = v; }, t('filter.level'))), h('label.inline', {}, h('span', {}, t('settings.kills')), number('drop-kills', Options.kills, 1, 20000, 1, v => { Options.kills = v; }, t('settings.kills'))), button(t('settings.run'), measure)),
			d ? h('div.drops', {}, h('div', {}, h('h4', {}, t('settings.per', source.name.toLowerCase())), Object.entries(d.kinds).sort((a, b) => b[1] - a[1]).map(([k, n]) => h('div.line', {}, h('span', {}, t('kind.' + k)), h('b', {}, fmt(n / d.kills))))), h('div', {}, h('h4', {}, t('settings.of')), Object.entries(d.rarities).map(([k, n]) => h('div.line', {}, h('span', { class: 'r-' + k }, t('rarity.' + k)), h('b', {}, percent(100 * n / sum(d.rarities))))), Object.entries(d.tiers).map(([k, n]) => h('div.line', {}, h('span', {}, tierLabel(Number(k))), h('b', {}, percent(100 * n / sum(d.tiers))))))) : null];
	},
};
