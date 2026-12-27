// Crafting: the item in the centre, every currency you own around it, and exactly what the chosen one would do.
'use strict';
const Craft = { item: 0, group: 'all', search: '', tab: 'shards', pick: null, plan: null, options: {}, socket: -1, fresh: null, busy: false };

/// What the player picked, as the action the rules engine understands.
function craftAction(pick = Craft.pick) {
	const item = Craft.item;
	switch (pick.type) {
	case 'currency': return { type: 'currency', currency: pick.id, tier: pick.tier, item };
	case 'shard': return { type: 'shard', modifier: pick.id, tier: pick.tier, item };
	case 'augment': return { type: 'augment', augment: pick.id, tier: pick.tier, item, socket: Craft.socket };
	default: return { type: pick.type, item };
	}
}
async function craftPlan() {
	const pick = Craft.pick;
	if (!pick || !Craft.item) { Craft.plan = null; return draw(); }
	const answer = await ask('craft.plan', { action: craftAction() });
	if (pick === Craft.pick) { Craft.plan = answer.ok ? answer.plan : { refusal: answer.error, reason: answer.message, cost: [], gives: [], odds: [], outcomes: [] }; draw(); }
}
async function craftOptions() {
	const uid = Craft.item;
	const answer = uid ? await ask('craft.options', { item: uid }) : { options: {} };
	if (uid !== Craft.item) return;
	Craft.options = answer.options || {};
	if (Craft.pick || !uid) return draw();
	// Start with something that works, so the screen shows what a craft looks like.
	const first = S.content.currencies.map(c => craftBest('currency', c.id)).find(p => p && Craft.options[keyOf('currency', p.id, p.tier)] === '');
	if (first) craftPick(first); else draw();
}
function craftItem(uid) {
	const item = itemBy(uid);
	Craft.item = item ? uid : 0;
	Craft.fresh = null;
	Craft.socket = item ? Math.max(item.sockets.findIndex(s => !s.augment), item.sockets.length ? 0 : -1) : -1;
	Craft.plan = null;
	if (Craft.pick && Craft.pick.type === 'currency') Craft.pick = craftBest('currency', Craft.pick.id) || Craft.pick;
	draw();
	craftOptions();
	craftPlan();
}
/// The best tier of a material to start from: one that works on this item, cheapest first, and otherwise one we own.
function craftBest(kind, id) {
	const counts = countsOf(kind, id), tiers = Object.keys(counts).map(Number).sort((a, b) => a - b);
	if (!tiers.length) return null;
	const works = tiers.filter(tier => Craft.options[keyOf(kind, id, tier)] === '');
	return { type: kind, id, tier: works.length ? works[0] : tiers[tiers.length - 1] };
}
const keyOf = (kind, id, tier) => kind + (id ? ':' + id : '') + (tier >= 0 ? ':' + tier : '');
function craftPick(pick) {
	Craft.pick = pick;
	Craft.plan = null;
	Craft.fresh = null;
	draw();
	return craftPlan();
}
async function craftDo() {
	const item = itemBy(Craft.item);
	if (Craft.busy || !Craft.plan || Craft.plan.refusal || !item) return;
	const final = Craft.plan.outcomes.length > 0;
	if (final && setting('ui.confirmRisky') !== false && !await confirmBox(t('craft.finalTitle'), t('craft.finalText', item.name), t('craft.finalYes'))) return;
	Craft.busy = true;
	const answer = await tryAsk('craft.do', { action: craftAction() });
	Craft.busy = false;
	if (!answer) return;
	const before = new Map(item.mods.map(m => [m.id, m.text + m.tier]));
	merge(answer);
	const after = itemBy(Craft.item);
	Craft.fresh = new Set(after ? after.mods.filter(m => before.get(m.id) !== m.text + m.tier).map(m => m.id) : []);
	if (answer.outcome) toast(`${answer.outcome.name}: ${answer.outcome.description}`);
	if (after && Craft.pick.type === 'augment' && after.sockets.length > Craft.socket + 1 && !after.sockets[Craft.socket + 1].augment) ++Craft.socket;
	if (after && Craft.socket < 0 && after.sockets.length) Craft.socket = 0;
	if (!after) Craft.item = 0;
	const { pick } = Craft;
	if (pick.type !== 'temper' && pick.type !== 'reforge' && !owned(keyOf(pick.type, pick.id, pick.tier))) Craft.pick = craftBest(pick.type, pick.id);
	Craft.plan = null;
	await craftOptions();
	craftPlan();
}

SCREENS.crafting = {
	icon: 'crafting', key: 'keys.crafting',
	open() {
		if (!itemBy(Craft.item)) {
			const first = S.state.items.filter(i => !i.locked).sort((a, b) => b.inUse.length - a.inUse.length || byBest(a, b))[0];
			Craft.item = first ? first.uid : 0;
		}
		Craft.fresh = null;
		craftItem(Craft.item);
	},
	render() {
		const item = itemBy(Craft.item);
		return [this.gear(), h('div.bench', {}, this.station(), this.table(item), this.trays(item)), this.plan(item)];
	},
	station() {
		return S.station || setting('crafting.station') === 'nothing' ? null : h('p.banner', {}, icon('anvil'), t('craft.awayFromStation'));
	},
	gear() {
		const list = S.state.items.filter(i => (Craft.group === 'all' || i.group === Craft.group) && matches(i.name + ' ' + i.className + ' ' + tierName(i.tier) + ' ' + i.mods.map(m => m.text).join(' '), Craft.search)).sort(byBest);
		return panel(t('craft.gear'), 'gear',
			searchBox('craft-search', Craft.search, v => { Craft.search = v; draw(); }), groupTabs(Craft.group, g => { Craft.group = g; draw(); }),
			h('div.list', { 'data-keep': 'craft-gear' }, list.map(i => h('button.entry', { type: 'button', class: i.uid === Craft.item ? 'on' : '', onclick: () => craftItem(i.uid) }, icon(itemIcon(i.class, i.tags), 'r-' + i.rarity), h('span', {}, rowLabel(i)), i.locked ? icon('lock', 'mark') : null, i.inUse.length ? h('span.mark', { title: t('item.inUse', i.inUse[0] + 1) }, String(i.inUse[0] + 1)) : null)),
				list.length ? null : h('p.empty', {}, t(S.state.items.length ? 'craft.noMatch' : 'craft.noGear'))));
	},
	table(item) {
		const currencies = S.content.currencies.filter(c => c.enabled !== false);
		const side = (id, list) => h('div.arc', { class: id }, h('h3', {}, t('craft.' + id), h('small', {}, t('craft.' + id + 'Help'))), h('div.stones', { style: { '--n': list.length } }, list.map((c, i) => this.stone(c, i, list.length))));
		return h('div.table', {}, side('divine', currencies.filter(c => c.side !== 'daedric')),
			h('div.centre', { 'data-keep': 'craft-item' }, item ? itemCard(item, { fresh: Craft.fresh, socket: Craft.socket, onsocket: i => { Craft.socket = i; Craft.tab = 'augments'; draw(); if (Craft.pick && Craft.pick.type === 'augment') craftPlan(); } }) : h('p.empty', {}, t('craft.choose'))),
			side('daedric', currencies.filter(c => c.side === 'daedric')));
	},
	stone(c, index, count) {
		const counts = countsOf('currency', c.id), total = Object.values(counts).reduce((a, b) => a + b, 0);
		const works = Object.keys(counts).some(tier => Craft.options[keyOf('currency', c.id, Number(tier))] === '');
		const on = Craft.pick && Craft.pick.type === 'currency' && Craft.pick.id === c.id;
		const bend = count > 1 ? Math.pow(2 * index / (count - 1) - 1, 2) : 0;
		const pick = () => craftPick(craftBest('currency', c.id) || { type: 'currency', id: c.id, tier: c.tiered === false ? -1 : 9 });
		return h('button.stone', { type: 'button', title: c.description, class: `${c.side}${on ? ' on' : ''}${total ? '' : ' empty'}${total && !works ? ' blocked' : ''}`, style: { '--bend': bend.toFixed(3) }, onclick: pick,
			onmousedown: e => { if (e.button === 2) { e.preventDefault(); pick().then(craftDo); } } }, h('span.gem', {}, icon(ICONS[c.id] ? c.id : 'currency')), h('span', {}, c.name), h('b', {}, String(total)));
	},
	trays(item) {
		const tabs = [['shards', 'shard'], ['augments', 'support'], ['smithing', 'hammer']];
		return h('section.panel.trays', {}, h('div.tabs', {}, tabs.map(([id, i]) => h('button', { type: 'button', class: Craft.tab === id ? 'on' : '', onclick: () => { Craft.tab = id; draw(); } }, icon(i), t('craft.' + id)))), h('div.tray', { 'data-keep': 'craft-tray-' + Craft.tab }, item ? this[Craft.tab](item) : null));
	},
	shards(item) {
		const kinds = [...new Set(S.state.wallet.filter(w => w.kind === 'shard').map(w => w.id))];
		const fits = kinds.filter(id => Object.keys(countsOf('shard', id)).some(tier => !['does-not-fit', 'unknown-material'].includes(Craft.options[keyOf('shard', id, Number(tier))])));
		const cards = fits.map(id => ({ mod: table('modifiers', id), best: craftBest('shard', id), counts: countsOf('shard', id) })).filter(c => c.mod && c.best).sort((a, b) => (a.mod.side > b.mod.side) - (a.mod.side < b.mod.side) || a.mod.name.localeCompare(b.mod.name));
		return [h('div.cards', {}, cards.map(({ mod, best, counts }) => {
			const refusal = Craft.options[keyOf('shard', mod.id, best.tier)], on = Craft.pick && Craft.pick.type === 'shard' && Craft.pick.id === mod.id;
			return h('button.card', { type: 'button', class: (on ? 'on' : '') + (refusal ? ' blocked' : ''), onclick: () => craftPick(best) }, h('b', {}, S.content.modifierTexts[mod.id][best.tier] || mod.name), h('small', {}, t('item.' + mod.side), ' · ', t(item.mods.some(m => m.id === mod.id) ? 'craft.upgrade' : 'craft.adds')), h('span.count', {}, tierChip(best.tier), ' × ', String(counts[best.tier])));
		})), cards.length ? null : h('p.empty', {}, t('craft.shardsNone')), kinds.length > fits.length ? h('p.note', {}, t('craft.shardsHidden', kinds.length - fits.length)) : null];
	},
	augments(item) {
		const kinds = [...new Set(S.state.wallet.filter(w => w.kind === 'augment').map(w => w.id))].map(id => table('augments', id)).filter(Boolean);
		if (!item.sockets.length) return h('p.empty', {}, item.maxSockets ? t('skills.noSocketsHere') : t('item.noSockets'));
		return [h('p.note', {}, t('craft.augmentsSocket')), h('div.cards', {}, kinds.map(a => {
			const counts = countsOf('augment', a.id), tiers = Object.keys(counts).map(Number).sort((x, y) => x - y), tier = tiers.find(n => n >= item.tier) ?? tiers[tiers.length - 1];
			const effect = a.effects && a.effects[item.group], on = Craft.pick && Craft.pick.type === 'augment' && Craft.pick.id === a.id;
			return h('button.card', { type: 'button', class: (on ? 'on' : '') + (effect ? '' : ' blocked'), onclick: () => craftPick({ type: 'augment', id: a.id, tier }) }, h('b', {}, a.name), h('small', {}, effect ? statText(effect.stat, effect.values[9 - tier]) : ''), h('span.count', {}, tierChip(tier), ' × ', String(counts[tier])));
		})), kinds.length ? null : h('p.empty', {}, t('craft.augmentsNone'))];
	},
	smithing(item) {
		return h('div.cards.wide', {}, ['temper', 'reforge'].map(type => h('button.card', { type: 'button', class: (Craft.pick && Craft.pick.type === type ? 'on' : '') + (Craft.options[type] ? ' blocked' : ''), onclick: () => craftPick({ type }) }, icon(type === 'temper' ? 'hammer' : 'anvil'), h('b', {}, t('craft.' + type)), h('small', {}, t(`craft.${type}Help`)))),
			h('div.scraps', {}, h('h4', {}, t('stash.scrap')), ladder(countsOf('scrap', ''), item.tier, () => {})));
	},
	plan(item) {
		const { pick, plan } = Craft;
		if (!pick || !item) return panel(t('craft.pickTitle'), 'plan', h('p', {}, t('craft.pickHelp')));
		const entry = { currency: () => table('currencies', pick.id), shard: () => table('modifiers', pick.id), augment: () => table('augments', pick.id) }[pick.type];
		const thing = entry ? entry() : null, tiered = thing && pick.tier >= 0;
		const upgrades = pick.type === 'shard' && item.mods.some(m => m.id === pick.id);
		const title = thing ? thing.name : t('craft.' + pick.type);
		const text = pick.type === 'currency' ? thing.description : pick.type === 'shard' ? S.content.modifierTexts[pick.id][pick.tier] : pick.type === 'augment' ? (thing.effects[item.group] ? statText(thing.effects[item.group].stat, thing.effects[item.group].values[9 - pick.tier]) : '') : t(`craft.${pick.type}Help`);
		const label = pick.type === 'currency' ? t('craft.use', title) : pick.type === 'shard' ? t(upgrades ? 'craft.upgradeTo' : 'craft.add', title) : pick.type === 'augment' ? t('craft.socketIn', title, Craft.socket + 1) : title;
		return panel(null, 'plan',
			h('header.what', { class: thing && thing.side || '' }, icon(pick.type === 'currency' ? (ICONS[pick.id] ? pick.id : 'currency') : { shard: 'shard', augment: 'support', temper: 'hammer', reforge: 'anvil' }[pick.type]), h('div', {}, h('h2', {}, title), h('p', {}, text))),
			tiered ? [h('h4', {}, t('craft.whichTier')), ladder(countsOf(pick.type, pick.id), pick.tier, tier => craftPick({ ...pick, tier }), tier => Craft.options[keyOf(pick.type, pick.id, tier)])] : null,
			plan ? h('div.details', { 'data-keep': 'craft-plan' }, this.details(plan)) : h('div.details'),
			h('div.go', {}, plan && plan.refusal ? h('p.refusal', {}, plan.reason) : null, button(label, craftDo, 'primary big', { id: 'craft-go', disabled: !plan || !!plan.refusal }), plan && plan.skill && !plan.refusal ? h('small', {}, t('craft.trains', tOr('skill.' + plan.skill, plan.skill))) : null));
	},
	details(plan) {
		const costs = plan.cost.length ? [h('h4', {}, t('craft.cost')), plan.cost.map(c => h('div.line', { class: c.have < c.count ? 'bad' : '' }, h('span', {}, c.name), h('b', {}, t('craft.have', c.count, c.have))))] : null;
		const gives = plan.gives.length ? [h('h4', {}, t('craft.gives')), plan.gives.map(c => h('div.line', {}, h('span', {}, c.name), h('b', {}, String(c.count))))] : null;
		return [costs, gives, plan.odds.length ? [h('h4', {}, plan.adds > 1 ? t('craft.oddsMany', plan.adds) : t('craft.odds')), h('div.odds', {}, oddsRows(plan.odds))] : null,
			plan.outcomes.length ? [h('h4', {}, t('craft.outcomes')), h('div.odds', {}, plan.outcomes.slice().sort((a, b) => b.percent - a.percent).map(o => h('div.odd', {}, h('div', {}, h('b', {}, o.name), h('small', {}, o.description)), h('em', {}, percent(o.percent)), h('i', { style: { '--p': o.percent + '%' } }))))] : null];
	},
};
/// Odds by modifier rather than by modifier and tier, so the list stays short enough to read.
function oddsRows(odds) {
	const groups = new Map();
	for (const o of odds) {
		const g = groups.get(o.id) || { ...o, percent: 0, tiers: [] };
		g.percent += o.percent;
		g.tiers.push(o);
		groups.set(o.id, g);
	}
	return [...groups.values()].sort((a, b) => b.percent - a.percent).map(g => {
		g.tiers.sort((a, b) => a.tier - b.tier);
		const best = g.tiers[0], worst = g.tiers[g.tiers.length - 1];
		return h('div.odd', { title: g.tiers.map(x => `${tierLabel(x.tier)}: ${x.text}, ${percent(x.percent)}`).join('\n') }, h('div', {}, h('b', {}, best.text), h('small', {}, g.name, ' · ', best.tier === worst.tier ? t('craft.tierOne', best.tier) : t('craft.tierSpan', worst.tier, best.tier))), h('em', {}, percent(g.percent)), h('i', { style: { '--p': g.percent + '%' } }));
	});
}
const statText = (id, value) => { const s = table('stats', id); return s ? s.text.replace('{0}', fmt(value)) : id; };
