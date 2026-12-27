// Stash: one slot per material that opens to show its ten tiers, combining, and breaking gear down.
'use strict';
const Stash = { tab: 'currency', chosen: '', tier: -1, plan: null, selected: new Set(), search: '', group: 'all', hover: 0 };
/// How many cells an item takes, like a packed bag: [across, down].
const SIZES = { sword: [1, 3], greatsword: [2, 4], dagger: [1, 2], axe: [1, 3], 'war-axe': [1, 3], battleaxe: [2, 4], mace: [1, 3], warhammer: [2, 4], bow: [2, 4], crossbow: [2, 3], staff: [1, 4], shield: [2, 3], body: [2, 3], robe: [2, 3], ring: [1, 1], amulet: [1, 1], circlet: [2, 1] };
const sizeOf = item => SIZES[itemIcon(item.class, item.tags)] || [2, 2];

async function stashPlan() {
	const { chosen, tier } = Stash;
	Stash.plan = null;
	if (tier > 0) {
		const answer = await ask('craft.plan', { action: { type: 'combine', key: keyOf(Stash.tab.replace(/s$/, ''), chosen, tier), count: 1 } });
		if (chosen !== Stash.chosen || tier !== Stash.tier) return;
		Stash.plan = answer.plan;
	}
	draw();
}
function stashChoose(id) {
	const kind = Stash.tab.replace(/s$/, ''), counts = countsOf(kind, id);
	Stash.chosen = id;
	// Start on the lowest tier that can be combined.
	const rate = S.state.wallet.find(w => w.kind === kind && w.id === id && w.rate);
	Stash.tier = Object.keys(counts).map(Number).sort((a, b) => b - a).find(n => n > 0 && rate && counts[n] >= rate.rate) ?? Math.max(-1, ...Object.keys(counts).map(Number));
	draw();
	stashPlan();
}
async function stashCombine(count) {
	const answer = await tryAsk('craft.do', { action: { type: 'combine', key: keyOf(Stash.tab.replace(/s$/, ''), Stash.chosen, Stash.tier), count } });
	if (answer) { merge(answer); draw(); stashPlan(); }
}
async function stashCombineAll(name) {
	if (!await confirmBox(t('stash.combineUp'), t('stash.combineUpText', name), t('stash.combine'))) return;
	const kind = Stash.tab.replace(/s$/, '');
	for (let tier = 9; tier > 0; --tier) {
		const entry = S.state.wallet.find(w => w.key === keyOf(kind, Stash.chosen, tier));
		const count = entry && entry.rate ? Math.floor(entry.count / entry.rate) : 0;
		if (!count) continue;
		const answer = await ask('craft.do', { action: { type: 'combine', key: entry.key, count } });
		if (!answer.ok) { toast(answer.message, 'bad'); break; }
		merge(answer);
	}
	stashChoose(Stash.chosen);
}
async function salvagePlan() {
	Stash.plan = null;
	if (Stash.selected.size) { const a = await ask('craft.plan', { action: { type: 'salvage', items: [...Stash.selected] } }); Stash.plan = a.plan; }
	draw();
}
async function salvage() {
	const items = [...Stash.selected], risky = items.map(itemBy).filter(i => i && (i.rarity === 'rare' || i.rarity === 'unique')).length;
	if (risky && setting('ui.confirmRisky') !== false && !await confirmBox(t('stash.salvageTitle'), t('stash.salvageText', risky), t(items.length === 1 ? 'stash.salvageOne' : 'stash.salvage', items.length))) return;
	const answer = await tryAsk('craft.do', { action: { type: 'salvage', items } });
	if (!answer) return;
	merge(answer);
	Stash.selected.clear();
	Stash.plan = null;
	Stash.hover = 0;
	toast(t('stash.got', answer.gained.map(g => `${g.count} ${g.name}`).join(', ')));
	draw();
}

SCREENS.stash = {
	icon: 'stash', key: 'keys.stash',
	open() {
		for (const uid of Stash.selected) if (!itemBy(uid)) Stash.selected.delete(uid);
		if (!Stash.chosen && Stash.tab !== 'gear') { const first = S.state.wallet.find(w => w.kind === Stash.tab.replace(/s$/, '')); if (first) return stashChoose(first.id); }
		draw();
	},
	render() {
		const tabs = [['currency', 'coin'], ['shards', 'shard'], ['augments', 'support'], ['books', 'tome'], ['gear', 'body']];
		return [h('div.stash-main', {}, h('div.stash-bar', {}, h('div.tabs', {}, tabs.map(([id, i]) => h('button', { type: 'button', class: Stash.tab === id ? 'on' : '', onclick: () => { Stash.tab = id; Stash.chosen = ''; Stash.plan = null; Stash.search = ''; Stash.hover = 0; this.open(); if (id === 'gear') salvagePlan(); } }, icon(i), t('stash.' + id)))), h('span.gold', {}, icon('coin'), fmt(owned('gold')))),
			this[Stash.tab]()), this.side()];
	},
	slot(id, name, iconName, cls, counts, extra) {
		const total = Object.values(counts).reduce((a, b) => a + b, 0), best = Math.min(...Object.keys(counts).map(Number));
		return h('button.slot', { type: 'button', class: (Stash.chosen === id ? 'on' : '') + (total ? '' : ' empty'), onclick: () => stashChoose(id) }, icon(iconName, cls), h('span', {}, h('b', {}, name), extra ? h('small', {}, extra) : null, total && best >= 0 && best <= 9 ? tierChip(best) : null), h('b.total', {}, String(total)));
	},
	currency() {
		const list = S.content.currencies.filter(c => c.enabled !== false), scrap = countsOf('scrap', '');
		return h('div.stash-scroll', { 'data-keep': 'stash-currency' }, ['divine', 'daedric'].map(side => [h('h3', { class: side }, t('craft.' + side)), h('div.slots', {}, list.filter(c => c.side === side).map(c => this.slot(c.id, c.name, ICONS[c.id] ? c.id : 'currency', side, countsOf('currency', c.id), c.description)))]),
			list.some(c => !['divine', 'daedric'].includes(c.side)) ? [h('h3', {}, t('craft.other')), h('div.slots', {}, list.filter(c => !['divine', 'daedric'].includes(c.side)).map(c => this.slot(c.id, c.name, 'currency', '', countsOf('currency', c.id), c.description)))] : null,
			h('h3', {}, t('stash.scrap')), h('p.note', {}, t('stash.scrapHelp')), ladder(scrap, -1, () => {}));
	},
	/// Rows of kinds by columns of tiers, for materials that come in many kinds.
	grid(kind, entries, text) {
		const rows = entries.map(e => ({ e, counts: countsOf(kind, e.id) })).filter(r => Object.keys(r.counts).length && matches(r.e.name + ' ' + text(r.e, Math.min(...Object.keys(r.counts).map(Number))), Stash.search));
		return [searchBox('stash-search', Stash.search, v => { Stash.search = v; draw(); }), h('div.stash-scroll', { 'data-keep': 'stash-' + kind }, h('div.matrix', {}, h('div.head', {}, h('span', {}), Array.from({ length: 10 }, (_, i) => h('span', { class: 't' + (9 - i) }, tierName(9 - i)))), rows.map(({ e, counts }) => h('div', { class: Stash.chosen === e.id ? 'on' : '' }, h('button.name', { type: 'button', onclick: () => stashChoose(e.id) }, h('b', {}, e.name), h('small', {}, text(e, Math.min(...Object.keys(counts).map(Number))))),
			Array.from({ length: 10 }, (_, i) => 9 - i).map(tier => counts[tier] ? h('button', { type: 'button', class: `t${tier}` + (Stash.chosen === e.id && Stash.tier === tier ? ' on' : ''), 'aria-label': `${e.name}, ${tierLabel(tier)}: ${counts[tier]}`, onclick: () => { Stash.chosen = e.id; Stash.tier = tier; draw(); stashPlan(); } }, String(counts[tier])) : h('span.none', {}))))), rows.length ? null : h('p.empty', {}, t(Stash.search ? 'craft.noMatch' : 'stash.empty')))];
	},
	shards() { return this.grid('shard', S.content.modifiers, (m, tier) => (S.content.modifierTexts[m.id] || {})[tier] || ''); },
	augments() { return this.grid('augment', S.content.augments, (a, tier) => Object.values(a.effects || {}).slice(0, 1).map(e => statText(e.stat, e.values[9 - tier])).join('')); },
	books() {
		const list = kind => S.state.wallet.filter(w => w.kind === kind).sort((a, b) => b.tier - a.tier);
		const slots = (entries, i, cls) => entries.length ? h('div.slots', {}, entries.map(w => h('div.slot.flat', {}, icon(i, cls(w)), h('span', {}, h('b', {}, w.name)), h('b.total', {}, String(w.count))))) : h('p.empty', {}, t('stash.empty'));
		return h('div.stash-scroll', { 'data-keep': 'stash-books' }, h('h3', {}, t('skills.tomes')), slots(list('tome'), 'tome', () => ''), h('h3', {}, t('skills.soulGems')), slots(list('soulgem'), 'support', w => 'g' + w.tier), h('p.note', {}, t('skills.libraryHelp') + ' ' + t('skills.supportsHelp')));
	},
	gear() {
		const list = S.state.items.filter(i => (Stash.group === 'all' || i.group === Stash.group) && matches(i.name + ' ' + i.className + ' ' + tierName(i.tier) + ' ' + i.mods.map(m => m.text).join(' '), Stash.search)).sort((a, b) => sizeOf(b)[0] * sizeOf(b)[1] - sizeOf(a)[0] * sizeOf(a)[1] || byBest(a, b));
		const select = rarity => { for (const i of list) if (i.rarity === rarity && !i.inUse.length) Stash.selected.add(i.uid); salvagePlan(); };
		return [h('div.row', {}, searchBox('stash-search', Stash.search, v => { Stash.search = v; draw(); }), groupTabs(Stash.group, g => { Stash.group = g; draw(); })),
			h('div.row', {}, button(t('stash.selectNormal'), () => select('normal')), button(t('stash.selectMagic'), () => select('magic')), Stash.selected.size ? button(t('stash.selectNone'), () => { Stash.selected.clear(); salvagePlan(); }) : null, h('small.note', {}, t('stash.salvageHelp'))),
			h('div.stash-scroll', { 'data-keep': 'stash-gear' }, h('div.bag', {}, list.map(i => {
				const [w, d] = sizeOf(i), on = Stash.selected.has(i.uid);
				return h('button.cell', { type: 'button', 'aria-label': i.name, 'aria-pressed': on ? 'true' : 'false', class: `b-${i.rarity}${on ? ' on' : ''}`, style: { '--w': w, '--d': d }, onclick: () => { if (i.inUse.length) return toast(t('item.inUse', i.inUse[0] + 1), 'bad'); on ? Stash.selected.delete(i.uid) : Stash.selected.add(i.uid); Stash.hover = i.uid; salvagePlan(); },
					onmouseenter: () => { Stash.hover = i.uid; const box = $('#stash-item'); if (box) box.replaceChildren(itemCard(i)); } }, icon(itemIcon(i.class, i.tags), 'r-' + i.rarity), h('span.tier', { class: 't' + i.tier }, String(i.tier)), i.inUse.length ? h('span.mark', {}, String(i.inUse[0] + 1)) : null);
			})), list.length ? null : h('p.empty', {}, t(S.state.items.length ? 'craft.noMatch' : 'craft.noGear')))];
	},
	side() {
		if (Stash.tab === 'gear') {
			const item = itemBy(Stash.hover), n = Stash.selected.size;
			return panel(null, 'stash-side', h('div', { id: 'stash-item', class: 'keep' }, item ? itemCard(item) : null), h('div.go', {}, Stash.plan && !Stash.plan.refusal ? [h('h4', {}, t('stash.gives')), Stash.plan.gives.map(g => h('div.line', {}, h('span', {}, g.name), h('b', {}, String(g.count))))] : Stash.plan ? h('p.refusal', {}, Stash.plan.reason) : null,
				button(t(n === 1 ? 'stash.salvageOne' : 'stash.salvage', n), salvage, 'primary big', { disabled: !n || !Stash.plan || !!Stash.plan.refusal })));
		}
		if (Stash.tab === 'books') return panel(null, 'stash-side', h('p.note', {}, ''), h('div.go', {}, button(t('nav.skills'), () => show('skills'), 'big')));
		const kind = Stash.tab.replace(/s$/, ''), thing = table({ currency: 'currencies', shard: 'modifiers', augment: 'augments' }[kind], Stash.chosen);
		if (!thing) return panel(null, 'stash-side', h('p', {}, t('stash.choose')));
		const counts = countsOf(kind, thing.id), tiered = !(kind === 'currency' && thing.tiered === false);
		const entry = S.state.wallet.find(w => w.key === keyOf(kind, thing.id, Stash.tier)), rate = entry && entry.rate, count = entry ? entry.count : 0;
		const next = Stash.plan && Stash.plan.gives[0] ? Stash.plan.gives[0].name : Stash.tier > 0 ? `${tierName(Stash.tier - 1)} ${thing.name}` : '';
		return panel(null, 'stash-side', h('header.what', { class: thing.side || '' }, icon(kind === 'currency' ? (ICONS[thing.id] ? thing.id : 'currency') : kind === 'shard' ? 'shard' : 'support'), h('div', {}, h('h2', {}, thing.name), h('p', {}, kind === 'currency' ? thing.description : kind === 'shard' ? (S.content.modifierTexts[thing.id] || {})[Math.max(0, Stash.tier)] || '' : ''))),
			tiered ? [h('h4', {}, t('stash.tiers')), ladder(counts, Stash.tier, tier => { Stash.tier = tier; draw(); stashPlan(); })] : h('p.note', {}, t('stash.cannot')),
			kind === 'augment' && Stash.tier >= 0 ? h('div', {}, Object.entries(thing.effects).map(([group, e]) => h('div.line', {}, h('span', {}, t('group.' + group)), h('b', {}, statText(e.stat, e.values[9 - Stash.tier]))))) : null,
			tiered ? h('div.go', {}, Stash.tier === 0 ? h('p.note', {}, t('stash.best')) : rate ? [h('p.note', {}, t('stash.combineHelp', rate, next)), count >= rate ? h('div.row', {}, button(t('stash.combineOne'), () => stashCombine(1), 'primary'), Math.floor(count / rate) > 1 ? button(t('stash.combineAll', Math.floor(count / rate)), () => stashCombine(Math.floor(count / rate)), 'primary') : null) : h('p.refusal', {}, t('stash.short', rate - count))] : null,
				kind !== 'augment' && Object.keys(counts).length ? button(t('stash.combineUp'), () => stashCombineAll(thing.name)) : null, button(t('stash.craft'), () => { Craft.pick = { type: kind, id: thing.id, tier: Stash.tier }; if (kind === 'augment') Craft.tab = 'augments'; if (kind === 'shard') Craft.tab = 'shards'; show('crafting'); })) : h('div.go', {}, button(t('stash.craft'), () => { Craft.pick = { type: kind, id: thing.id, tier: -1 }; show('crafting'); })));
	},
};
