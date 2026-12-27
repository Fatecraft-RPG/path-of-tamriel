// Loot filter: choose, edit and save filters, with example loot that updates as you edit.
'use strict';
const Loot = { list: [], active: '', id: '', content: null, saved: '', rule: 0, preview: null, seed: 7, level: 0, own: false, file: '' };
const PALETTE = ['#f4efe4', '#d8d4cb', '#a19c90', '#7ea6e0', '#4fb0c6', '#79b3a0', '#8fbf5a', '#e8c84f', '#ffdf6b', '#d98a3d', '#cf5a3f', '#d66b8f', '#b9a0dc', '#8a6fd0', '#c49a6c', '#ffffff'];
const OTHER_KINDS = ['weapon', 'armour', 'ammo', 'book', 'ingredient', 'key', 'scroll', 'food', 'potion', 'misc'];
/// The choices for each condition that takes a list. Everything else takes a number.
const conditionOptions = {
	category: () => S.options.categories.map(id => [id, t('kind.' + id)]), rarity: () => S.options.rarities.map(id => [id, t('rarity.' + id)]), group: () => S.options.groups.map(id => [id, t('group.' + id)]),
	class: () => S.options.classes.map(c => [c.id, c.name]), modifier: () => S.content.modifiers.map(m => [m.id, m.name]),
	id: () => [...S.content.currencies, ...S.content.augments].map(e => [e.id, e.name]).concat(OTHER_KINDS.map(id => [id, t('kind.' + id)])),
};
const conditionStart = { tierOrBetter: 5, tierOrWorse: 5, tiersBelowYours: 2, modifiersAtLeast: 4, modifierTierOrBetter: 2, socketsAtLeast: 1, countAtLeast: 5, levelAtLeast: 50 };
const filterDirty = () => Loot.content && JSON.stringify(Loot.content) !== Loot.saved;

async function filterLoad(id) {
	const [list, got] = await Promise.all([ask('filter.list'), ask('filter.get', id ? { filter: id } : {})]);
	Object.assign(Loot, { list: list.filters, active: list.active });
	if (!got.ok) { toast(got.message, 'bad'); return draw(); }
	const { own, ...content } = got.filter;
	Object.assign(Loot, { id: got.file, content, own, saved: JSON.stringify(content), rule: Math.min(Loot.rule, content.rules.length - 1) });
	if (!Loot.level) Loot.level = S.state.character.level;
	filterPreview();
}
async function filterPreview() {
	const a = await ask('filter.preview', { content: Loot.content, seed: Loot.seed, level: Loot.level });
	if (a.ok) Loot.preview = a;
	draw();
}
function filterEdit(change) { change(Loot.content); Loot.file = ''; filterPreview(); }
async function filterChoose(id) {
	if (filterDirty() && !await confirmBox(t('filter.leaveTitle'), t('filter.leaveText'), t('filter.leaveYes'))) return;
	if (await tryAsk('filter.select', { filter: id })) { Loot.rule = 0; Loot.file = ''; filterLoad(id); }
}
async function filterSave() {
	// The mod's own filters stay as they are; changing one saves a copy under a new name.
	const shipped = Loot.list.find(f => !f.own && f.name === Loot.content.name);
	if (shipped) Loot.content.name = t('filter.copyName', shipped.name);
	const answer = await tryAsk('filter.save', { content: Loot.content });
	if (!answer) return;
	Loot.file = `Data/SKSE/Plugins/PathOfTamriel/user/filters/${answer.active}.json`;
	filterLoad(answer.active);
}
async function filterDelete() {
	if (!await confirmBox(t('filter.deleteTitle'), t('filter.deleteText', Loot.content.name), t('filter.delete'))) return;
	const answer = await tryAsk('filter.delete', { filter: Loot.id });
	if (answer) filterLoad(answer.active);
}
const chips = (chosen, options, onpick) => h('div.chips', {}, options.map(([id, label]) => button(label, () => onpick(chosen.includes(id) ? chosen.filter(c => c !== id) : [...chosen, id]), chosen.includes(id) ? 'on' : '', { 'aria-pressed': chosen.includes(id) ? 'true' : 'false' })));

SCREENS.filter = {
	icon: 'filter', key: 'keys.filter',
	open() { if (Loot.content) draw(); filterLoad(filterDirty() ? Loot.id : ''); },
	render() {
		if (!Loot.content) return h('p.empty', {}, '');
		return [this.rules(), this.editor(), this.preview()];
	},
	rules() {
		const { rules } = Loot.content;
		const counts = Loot.preview ? Loot.preview.lines.reduce((all, l) => { all[l.rule] = (all[l.rule] || 0) + 1; return all; }, {}) : {};
		const move = (i, by) => { filterEdit(c => { const [r] = c.rules.splice(i, 1); c.rules.splice(i + by, 0, r); }); Loot.rule = i + by; };
		const row = (rule, i, name, hide, color, off) => h('div.rule', { class: (Loot.rule === i ? 'on' : '') + (off ? ' off' : '') }, h('button.name', { type: 'button', onclick: () => { Loot.rule = i; draw(); } }, h('i.swatch', { style: { '--c': hide ? 'transparent' : color || '#d8d4cb' }, class: hide ? 'hide' : '' }), h('span', {}, h('b', {}, name), h('small', {}, hide ? t('filter.hide') : t('filter.show'), ' · ', t('filter.matches', counts[i] || 0)))),
			i >= 0 ? [button(icon('up'), () => move(i, -1), 'quiet', { disabled: i === 0, 'aria-label': t('filter.up') }), button(icon('down'), () => move(i, 1), 'quiet', { disabled: i === rules.length - 1, 'aria-label': t('filter.down') })] : null);
		return h('section.panel.filter-rules', {}, h('h2', {}, t('filter.filters')), h('div.pills', {}, Loot.list.map(f => button([f.name, f.own ? h('small', {}, t('filter.own')) : null], () => filterChoose(f.id), f.id === Loot.id ? 'on' : '', { title: f.help }))),
			h('h2', {}, t('filter.rules')), h('p.note', {}, t('filter.rulesHelp')), h('div.list', { 'data-keep': 'filter-rules' }, rules.map((r, i) => row(r, i, r.name || t('filter.newRule'), r.action === 'hide', r.style && r.style.color, r.enabled === false)), row(null, -1, t('filter.default'), Loot.content.default && Loot.content.default.action === 'hide', Loot.content.default && Loot.content.default.style && Loot.content.default.style.color)),
			h('div.row', {}, button(t('filter.addRule'), () => { Loot.rule = 0; filterEdit(c => c.rules.unshift({ name: t('filter.newRule'), when: { category: ['gear'] }, style: { color: '#79b3a0', size: 'normal', particle: 'none', sound: 'none' } })); })));
	},
	editor() {
		const isDefault = Loot.rule < 0, rule = isDefault ? Loot.content.default || (Loot.content.default = {}) : Loot.content.rules[Loot.rule];
		if (!rule) return panel(null, 'filter-editor', h('p', {}, t('filter.chooseRule')));
		const edit = change => filterEdit(() => change(rule)), style = rule.style || {}, hide = rule.action === 'hide', when = rule.when || {};
		const setStyle = (key, value) => edit(r => { r.style = { ...r.style, [key]: value }; });
		const pick = (key, options, prefix) => h('div.field', {}, h('span', {}, t('filter.' + key)), h('div.tabs', {}, options.map(o => button(t(prefix + '.' + o), () => setStyle(key, o), (style[key] || options.find(x => x === 'normal' || x === 'none')) === o ? 'on' : ''))));
		return h('section.panel.filter-editor', { 'data-keep': 'filter-editor' }, isDefault ? [h('h2', {}, t('filter.default')), h('p.note', {}, t('filter.defaultHelp'))] : h('div.row', {}, h('input.title', { type: 'text', id: 'rule-name', value: rule.name || '', 'aria-label': t('filter.ruleName'), onchange: e => edit(r => { r.name = e.target.value; }) }), h('label.inline', {}, h('span', {}, t('filter.enabled')), toggle('rule-on', rule.enabled !== false, on => edit(r => { if (on) delete r.enabled; else r.enabled = false; }), t('filter.enabled')))),
			h('div.tabs', {}, button(t('filter.show'), () => edit(r => { delete r.action; }), hide ? '' : 'on'), button(t('filter.hide'), () => edit(r => { r.action = 'hide'; }), hide ? 'on' : '')),
			isDefault ? null : [h('h4', {}, t('filter.when')), Object.keys(when).length ? null : h('p.note', {}, t('filter.always')), Object.keys(when).map(key => this.condition(key, when[key], value => edit(r => { r.when = { ...r.when }; if (value === null) delete r.when[key]; else r.when[key] = value; }))),
				choice('rule-condition', undefined, S.options.conditions.filter(c => !(c in when)).map(c => [c, tOr('cond.' + c, c)]), key => edit(r => { r.when = { ...r.when, [key]: conditionOptions[key] ? [] : conditionStart[key] ?? 1 }; }), t('filter.addCondition'))],
			hide ? null : [h('h4', {}, t('filter.style')), h('div.field', {}, h('span', {}, t('filter.color')), h('div.swatches', {}, PALETTE.map(c => h('button', { type: 'button', 'aria-label': c, class: (style.color || '').toLowerCase() === c ? 'on' : '', style: { '--c': c }, onclick: () => setStyle('color', c) })), h('input', { type: 'text', id: 'rule-color', maxlength: 7, value: style.color || '', 'aria-label': t('filter.color'), onchange: e => { if (/^#[0-9a-f]{6}$/i.test(e.target.value)) setStyle('color', e.target.value); else e.target.value = style.color || ''; } }))),
				pick('size', S.options.sizes, 'size'), pick('particle', S.options.particles, 'particle'), pick('sound', S.options.sounds, 'sound')],
			isDefault ? null : h('div.row', {}, button(t('filter.duplicate'), () => { filterEdit(c => c.rules.splice(Loot.rule + 1, 0, JSON.parse(JSON.stringify(rule)))); ++Loot.rule; }), button(t('filter.delete'), () => { filterEdit(c => c.rules.splice(Loot.rule, 1)); Loot.rule = Math.min(Loot.rule, Loot.content.rules.length - 1); }, 'danger')));
	},
	condition(key, value, set) {
		const options = conditionOptions[key];
		const known = options ? options() : null, list = Array.isArray(value) ? value : value === undefined ? [] : [value];
		const own = known ? list.filter(v => !known.some(o => o[0] === v)).map(v => [v, v]) : [];
		const tiered = /tier/i.test(key) && key !== 'tiersBelowYours';
		return h('div.condition', {}, h('div.row', {}, h('b', {}, tOr('cond.' + key, key)), known ? null : tiered ? choice('cond-' + key, value, Array.from({ length: 10 }, (_, i) => [i, tierLabel(i)]), set) : number('cond-' + key, value, 0, 999, 1, set, tOr('cond.' + key, key)), button(icon('cross'), () => set(null), 'quiet', { 'aria-label': t('filter.delete') })),
			known ? [chips(list, known.concat(own), set), list.length ? null : h('p.refusal', {}, t('filter.any'))] : null);
	},
	preview() {
		const p = Loot.preview, shown = p ? p.lines.filter(l => l.show) : [], hidden = p ? p.lines.filter(l => !l.show) : [], dirty = filterDirty();
		const line = l => h('button.loot-line', { type: 'button', class: 's-' + l.size, style: { color: l.show ? l.color : '' }, onclick: () => { Loot.rule = l.rule; draw(); } }, l.particle !== 'none' && ICONS[l.particle] ? icon(l.particle) : h('span.icon'), h('span', {}, l.name), l.count > 1 ? h('small', {}, '× ' + l.count) : null);
		return h('section.panel.filter-preview', {}, h('h2', {}, t('filter.preview')), h('div.row', {}, h('small.note', {}, t('filter.previewHelp', Loot.level)), h('input', { type: 'range', id: 'preview-level', min: 1, max: 100, value: Loot.level, 'aria-label': t('filter.level'), onchange: e => { Loot.level = Number(e.target.value); filterPreview(); } })),
			h('div.list.loot-lines', { 'data-keep': 'filter-preview' }, shown.map(line), hidden.length ? [h('h4', {}, `${t('filter.hidden')} (${hidden.length})`), h('div.hidden-lines', {}, hidden.map(line))] : null), p ? p.problems.map(x => h('p.refusal', {}, x)) : null,
			button(t('filter.reroll'), () => { ++Loot.seed; filterPreview(); }),
			h('div.go', {}, h('label.field', {}, h('span', {}, t('filter.name')), h('input', { type: 'text', id: 'filter-name', value: Loot.content.name || '', onchange: e => { Loot.content.name = e.target.value; draw(); } })), dirty ? h('p.note', {}, t('filter.unsaved')) : Loot.file ? h('p.note', {}, t('filter.saved', Loot.file)) : null,
				h('div.row', {}, button(t('filter.save'), filterSave, 'primary', { disabled: !dirty }), dirty ? button(t('filter.discard'), () => { Loot.content = JSON.parse(Loot.saved); Loot.rule = Math.min(Loot.rule, Loot.content.rules.length - 1); filterPreview(); }) : null, Loot.own ? button(t('filter.delete'), filterDelete, 'danger') : null)));
	},
};
