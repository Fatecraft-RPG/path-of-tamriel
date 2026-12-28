// Skills: loadouts of up to four skills, the supports in the sockets of each hand, and inscribing tomes and soul gems.
'use strict';
const Skills = { loadout: -1, side: 'library', pick: null, chosen: '', plan: null, fits: {}, search: '' };
const SLOT_ICONS = { main: 'sword', off: 'shield', power: 'shock', middle: 'fire' };
const skillLevel = id => (S.state.skills.find(s => s.id === id) || { level: 0, qualified: 0 });
const gemName = grade => (S.content.soulGems.find(g => g.grade === grade) || { name: t('item.tier', grade) }).name;

/// "OneHanded|TwoHanded" as words.
const needs = text => (text || '').split('|').filter(Boolean).map(id => tOr('skill.' + id, id)).reduce((all, x) => all ? t('skills.or', all, x) : x, '');
/// The description with its numbers filled in. A number is one of the skill's own values, or one that levels and supports change.
function skillText(skill, stats) {
	const values = { ...skill, ...skill.values, ...stats };
	return (skill.description || '').replace(/\{(\w+)\}/g, (all, id) => typeof values[id] === 'number' ? fmt(values[id]) : all);
}
/// The same for a support, whose values have one number for each soul gem grade.
function supportWords(support, grade) {
	const at = v => Array.isArray(v) ? v[Math.min(Math.max(1, grade), v.length) - 1] : v;
	return (support.description || '').replace(/\{(\w+)\}/g, (all, id) => support.values && id in support.values ? fmt(at(support.values[id])) : all);
}
/// Which weapons a skill needs, in words.
const heldIn = skill => skill.trigger === 'always' ? '' : (skill.weapons || []).length ? skill.weapons.map(w => tOr('weapon.' + w, w)).reduce((all, x) => all ? t('skills.or', all, x) : x, '') : t('skills.anyHand');
const resourceName = skill => t('resource.' + (skill.resource || 'magicka'));
/// Numbers of a skill worth showing, in a fixed order.
function skillNumbers(stats, tags) {
	const show = [['damage', v => String(Math.round(v))], ['cost', v => String(Math.round(v))], ['interval', v => t('num.seconds', fmt(v))], ['cooldown', v => t('num.seconds', fmt(v))], ['projectiles', v => v > 1 ? fmt(v) : ''], ['area', v => t('num.feet', fmt(v))],
		['critChance', v => t('num.percent', fmt(v))], ['splash', v => t('num.percent', fmt(v))], ['repeat', v => t('num.percent', fmt(v))], ...['fireShare', 'frostShare', 'shockShare', 'poisonShare', 'opener'].map(k => [k, v => t('num.percent', fmt(v))]), ['healthOnHit', v => fmt(v)], ['resourceOnHit', v => fmt(v)]];
	return show.filter(([k, f]) => stats[k] && f(stats[k])).map(([k, f]) => h('span', {}, t(k === 'damage' && tags.includes('healing') ? 'num.healing' : 'num.' + k), ' ', h('b', {}, f(stats[k]))));
}
/// What one support does at a soul gem grade, in words.
const supportText = (support, grade) => (support.effects || []).map(e => {
	const v = e.values[Math.min(grade, e.values.length) - 1], name = tOr('num.' + e.stat, e.stat).toLowerCase();
	const share = e.op === 'more' || ['critChance', 'splash', 'repeat', 'speed', 'opener'].includes(e.stat) || e.stat.endsWith('Share');
	return `${v > 0 ? '+' : ''}${fmt(v)}${share ? '%' : ''} ${name}`;
}).join(', ');
const supportSays = (support, grade) => (support.values ? supportWords : supportText)(support, grade);

async function loadoutDo(op, data) {
	const answer = await tryAsk('loadout.' + op, { loadout: Skills.loadout, ...data });
	if (!answer) return false;
	merge(answer);
	draw();
	return true;
}
function skillsPick(pick) {
	Skills.pick = pick;
	Skills.side = pick ? 'pick' : 'library';
	Skills.search = '';
	Skills.fits = {};
	draw();
	if (pick && pick.kind === 'support')
		ask('loadout.check', { loadout: Skills.loadout, hand: pick.slot }).then(a => { Skills.fits = a.compatible || {}; draw(); });
}

SCREENS.skills = {
	icon: 'skills', key: 'keys.skills',
	open() {
		if (Skills.loadout < 0 || Skills.loadout >= S.state.loadouts.list.length) Skills.loadout = S.state.loadouts.active;
		Skills.pick = null;
		if (Skills.side === 'pick') Skills.side = 'library';
		if (!Skills.chosen) Skills.chosen = (S.state.skills.find(s => s.level > 0) || S.state.skills[0] || { id: '' }).id;
		draw();
	},
	render() {
		const { list, active } = S.state.loadouts, loadout = list[Skills.loadout];
		return [h('div.loadout', { 'data-keep': 'loadout' },
			h('div.loadout-bar', {}, h('div.tabs', {}, list.map((_, i) => button([t('skills.loadout', i + 1), i === active ? h('small', {}, t('skills.active')) : null], () => { Skills.loadout = i; skillsPick(null); }, i === Skills.loadout ? 'on' : ''))),
				Skills.loadout === active ? h('small', {}, t('skills.switchKey', keyName(setting('keys.swapLoadout')))) : button(t('skills.activate'), () => loadoutDo('activate', {}))),
			h('div.hands', {}, this.hand('main', loadout), this.hand('off', loadout)), h('div.hands.loose', {}, this.loose('power', loadout), this.loose('middle', loadout)), this.always(loadout)), this.side()];
	},
	hand(slot, loadout) {
		const item = itemBy(loadout[slot] || (slot === 'off' && 0)), main = itemBy(loadout.main), both = slot === 'off' && main && main.hand === 'both';
		const holding = both ? main : item, setup = holding && holding.setups[Skills.loadout], supports = setup && setup.supports || [];
		const picking = (kind, index) => Skills.pick && Skills.pick.slot === slot && Skills.pick.kind === kind && Skills.pick.index === index;
		return h('section.panel.hand', {}, h('h2', {}, t('slot.' + slot)),
			h('button.weapon', { type: 'button', class: (holding ? 'b-' + holding.rarity : 'empty') + (picking('weapon') ? ' on' : ''), disabled: both, onclick: () => skillsPick({ kind: 'weapon', slot }) }, icon(holding ? itemIcon(holding.class, holding.tags) : SLOT_ICONS[slot], holding ? 'r-' + holding.rarity : ''),
				h('span', {}, holding ? [h('b', { class: 'r-' + holding.rarity }, holding.name), h('small', {}, both ? t('skills.bothHands') : [holding.className, ' · ', tierLabel(holding.tier)])] : [h('b', {}, t('skills.noWeapon')), h('small', {}, t('skills.chooseWeapon'))])),
			this.skill(slot, loadout),
			holding ? h('div.support-row', {}, holding.sockets.map((s, i) => {
				const id = supports[i], support = id && table('supports', id), grade = support && S.state.supports[id];
				return h('button.support', { type: 'button', class: (support ? 'full' : s.augment ? 'augment' : '') + (picking('support', i) ? ' on' : ''), disabled: both, onclick: () => s.augment ? toast(`${s.name}: ${s.text}`) : skillsPick({ kind: 'support', slot, index: i }) },
					h('i.dot', {}, support ? icon('support') : null), h('span', {}, support ? [h('b', {}, support.name), h('small', {}, supportSays(support, grade || 1))] : s.augment ? [h('b', {}, s.name), h('small', {}, s.text)] : h('small', {}, t('item.socketEmpty'))));
			}), holding.sockets.length ? null : h('p.note', {}, t('skills.noSocketsHere'))) : h('p.note', {}, t('skills.emptyHand')));
	},
	skill(slot, loadout) {
		const r = loadout.slots[slot], skill = r && table('skills', r.skill), basic = skill && skill.status === 'basic';
		const on = Skills.pick && Skills.pick.slot === slot && Skills.pick.kind === 'skill';
		return h('button.skill', { type: 'button', class: (on ? 'on' : '') + (r && r.problem ? ' bad' : '') + (skill && !basic ? '' : ' empty'), onclick: () => skillsPick({ kind: 'skill', slot }) }, icon(skill ? skillIcon(skill.tags) : 'tome', skill ? 'e-' + skillIcon(skill.tags) : ''),
			h('span', {}, h('b', {}, skill ? basic ? t('skills.plain') : skill.name : t('skills.noSkill')), h('small', {}, skill && !basic ? t('skills.level', r.level) : t('skills.chooseSkill')), r && r.problem ? h('small.bad', {}, r.problem) : null, r && r.stats && !basic ? h('span.numbers', {}, skillNumbers(r.stats, skill.tags)) : null));
	},
	always(loadout) {
		const list = S.state.skills.filter(s => s.level > 0).map(s => table('skills', s.id)).filter(s => s && s.trigger === 'always').sort((a, b) => a.name.localeCompare(b.name));
		const held = Object.entries(loadout.reserved || {}).filter(([, v]) => v > 0);
		return h('section.panel.always', {}, h('h2', {}, t('skills.always'), held.map(([id, v]) => h('small', {}, t('skills.held', fmt(v), t('resource.' + id))))), h('p.note', {}, t(list.length ? 'skills.alwaysHelp' : 'skills.noAlways')),
			list.map(s => { const on = loadout.always.includes(s.id); return h('div.always-row', { class: on ? 'on' : '' }, h('div', {}, h('b', {}, s.name), h('small', {}, [t('skills.holds', fmt(s.reserve), resourceName(s)), '. ', skillText(s)])), toggle('always-' + s.id, on, v => loadoutDo('always', { skill: s.id, on: v }), s.name)); }));
	},
	loose(slot, loadout) { return h('section.panel.hand', {}, h('h2', {}, t('slot.' + slot)), this.skill(slot, loadout), h('p.note', {}, t('skills.loose'))); },

	side() {
		if (Skills.side === 'pick') return this.picker();
		const tabs = h('div.tabs', {}, [['library', 'tome'], ['supports', 'support']].map(([id, i]) => h('button', { type: 'button', class: Skills.side === id ? 'on' : '', onclick: () => { Skills.side = id; Skills.chosen = ''; draw(); } }, icon(i), t('skills.' + id))));
		return h('section.panel.library', {}, tabs, this[Skills.side]());
	},
	library() {
		const list = S.state.skills.map(s => ({ ...s, skill: table('skills', s.id) })).filter(s => s.skill && s.skill.status !== 'basic' && matches([s.skill.name, needs(s.skill.requirement), heldIn(s.skill), s.skill.tags.join(' '), s.skill.trigger === 'always' ? t('skills.always') : ''].join(' '), Skills.search)).sort((a, b) => b.level - a.level || a.skill.name.localeCompare(b.skill.name));
		const chosen = list.find(s => s.id === Skills.chosen) || list[0];
		const tomes = S.state.wallet.filter(w => w.kind === 'tome').sort((a, b) => b.tier - a.tier);
		// The smallest tome that reaches the level this character qualifies for, so better ones aren't wasted.
		const useful = chosen ? tomes.filter(w => Math.min(w.tier, chosen.qualified) > chosen.level) : [];
		const best = useful.filter(w => w.tier >= chosen.qualified).pop() || useful[0];
		return [h('p.note', {}, t('skills.libraryHelp')), searchBox('library-search', Skills.search, v => { Skills.search = v; draw(); }), h('div.list', { 'data-keep': 'skills-library' }, list.map(s => h('button.entry', { type: 'button', class: s === chosen ? 'on' : '', onclick: () => { Skills.chosen = s.id; draw(); } }, icon(skillIcon(s.skill.tags), 'e-' + skillIcon(s.skill.tags)), h('span', {}, h('b', {}, s.skill.name), h('small', {}, s.level ? t('skills.level', s.level) : t('skills.notOwned')))))),
			chosen ? h('div.chosen', {}, h('h3', {}, chosen.skill.name), h('p', {}, skillText(chosen.skill)), this.facts(chosen.skill), h('p.note', {}, t('skills.qualified', needs(chosen.skill.requirement), chosen.qualified)),
				best ? button([t('skills.inscribe', best.tier), h('small', {}, t('skills.becomes', Math.min(best.tier, chosen.qualified)))], () => this.inscribe({ type: 'inscribe-skill', skill: chosen.id, tome: best.tier }), 'primary') : null,
				h('h4', {}, t('skills.tomes')), tomes.length ? h('div.pills', {}, tomes.map(w => button([t('skills.level', w.tier), h('b', {}, '× ' + w.count)], () => this.inscribe({ type: 'inscribe-skill', skill: chosen.id, tome: w.tier }), useful.includes(w) ? '' : 'dull'))) : h('p.empty', {}, t('skills.noTomes'))) : null];
	},
	facts(skill) {
		const spends = Object.entries(skill.spend || {}).map(([id, n]) => t('skills.spends', fmt(n), (table('gauges', id) || { name: id }).name));
		return h('p.facts', {}, [skill.trigger === 'always' ? t('skills.always') : t('skills.heldIn', heldIn(skill)), skill.trigger === 'always' ? t('skills.holds', fmt(skill.reserve), resourceName(skill)) : null, ...spends].filter(Boolean).map(x => h('span', {}, x)));
	},
	supports() {
		const list = S.content.supports.filter(s => s.enabled !== false).sort((a, b) => (S.state.supports[b.id] || 0) - (S.state.supports[a.id] || 0) || a.name.localeCompare(b.name));
		const chosen = list.find(s => s.id === Skills.chosen) || list[0], gems = S.state.wallet.filter(w => w.kind === 'soulgem').sort((a, b) => b.tier - a.tier);
		const grade = chosen && S.state.supports[chosen.id] || 0;
		return [h('p.note', {}, t('skills.supportsHelp')), h('div.list', { 'data-keep': 'skills-supports' }, list.map(s => h('button.entry', { type: 'button', class: s === chosen ? 'on' : '', onclick: () => { Skills.chosen = s.id; draw(); } }, icon('support', S.state.supports[s.id] ? 'g' + S.state.supports[s.id] : 'dull'), h('span', {}, h('b', {}, s.name), h('small', {}, S.state.supports[s.id] ? t('skills.grade', gemName(S.state.supports[s.id])) : t('skills.notOwned')))))),
			chosen ? h('div.chosen', {}, h('h3', {}, chosen.name), h('p', {}, supportWords(chosen, grade || chosen.minGrade || 1)), grade && !chosen.values && supportText(chosen, grade) ? h('p.note', {}, `${gemName(grade)}: ${supportText(chosen, grade)}`) : null,
				h('h4', {}, t('skills.soulGems')), gems.length ? h('div.gems', {}, gems.map(w => {
					const weak = w.tier < (chosen.minGrade || 1), useful = w.tier > grade && !weak;
					return h('button', { type: 'button', class: useful ? '' : 'dull', onclick: () => this.inscribe({ type: 'inscribe-support', support: chosen.id, grade: w.tier }) }, h('span', {}, h('b', {}, gemName(w.tier)), h('small', {}, weak ? t('skills.minGrade', gemName(chosen.minGrade)) : supportSays(chosen, w.tier))), h('b', {}, '× ' + w.count));
				})) : h('p.empty', {}, t('skills.noGems'))) : null];
	},
	async inscribe(action) {
		const answer = await tryAsk('craft.do', { action });
		if (!answer) return;
		await refreshState();
		draw();
	},

	picker() {
		const { kind, slot, index } = Skills.pick, loadout = S.state.loadouts.list[Skills.loadout];
		const title = kind === 'support' ? t('skills.pickSupport', index + 1) : t(kind === 'weapon' ? 'skills.chooseWeapon' : 'skills.chooseSkill');
		const entry = (iconName, cls, name, small, onclick, dull) => h('button.entry', { type: 'button', class: dull ? 'dull' : '', onclick }, icon(iconName, cls), h('span', {}, h('b', { class: kind === 'weapon' ? cls : '' }, name), h('small', {}, small)));
		const done = async worked => { if (await worked) skillsPick(null); };
		let rows = [];
		if (kind === 'weapon') {
			const list = S.state.items.filter(i => slot === 'main' ? i.group === 'weapon' : i.group === 'offhand' || i.group === 'weapon' && i.hand === 'main').filter(i => matches(i.name + ' ' + i.className, Skills.search)).sort((a, b) => b.usable - a.usable || byBest(a, b));
			rows = list.map(i => entry(itemIcon(i.class, i.tags), 'r-' + i.rarity, i.name, [i.className, ' · ', tierLabel(i.tier), i.usable ? '' : ' · ' + t('item.requires', tOr('skill.' + i.useSkill, i.useSkill), fmt(i.requirement))], () => done(loadoutDo('weapon', { hand: slot, item: i.uid })), !i.usable));
		} else if (kind === 'skill') {
			rows = S.state.skills.filter(s => s.level > 0).map(s => ({ s, skill: table('skills', s.id) })).filter(({ skill }) => skill && skill.trigger !== 'always' && matches(skill.name + ' ' + heldIn(skill), Skills.search)).map(({ s, skill }) => entry(skillIcon(skill.tags), 'e-' + skillIcon(skill.tags), skill.name, [t('skills.level', s.level), ' · ', heldIn(skill), ' · ', skillText(skill)], () => done(loadoutDo('skill', { slot, skill: skill.id }))));
		} else {
			rows = Object.entries(S.state.supports).map(([id, grade]) => ({ support: table('supports', id), grade })).filter(({ support }) => support && matches(support.name, Skills.search)).sort((a, b) => (Skills.fits[b.support.id] ? 1 : 0) - (Skills.fits[a.support.id] ? 1 : 0) || a.support.name.localeCompare(b.support.name))
				.map(({ support, grade }) => entry('support', 'g' + grade, support.name, [supportSays(support, grade), Skills.fits[support.id] === false ? ' · ' + t('skills.unfit') : ''], () => done(loadoutDo('support', { hand: slot, socket: index, support: support.id })), Skills.fits[support.id] === false));
		}
		const filled = kind === 'weapon' ? loadout[slot] : kind === 'skill' ? loadout[slot === 'power' || slot === 'middle' ? slot : 'slots'] && (loadout.slots[slot] || {}).skill : true;
		const clear = () => done(loadoutDo(kind, kind === 'weapon' ? { hand: slot, item: 0 } : kind === 'skill' ? { slot, skill: '' } : { hand: slot, socket: index, support: '' }));
		return h('section.panel.library', {}, h('div.picker-head', {}, button(icon('left'), () => skillsPick(null), 'quiet', { 'aria-label': t('back') }), h('div', {}, h('h2', {}, title), h('small', {}, t('slot.' + slot)))), searchBox('skills-search', Skills.search, v => { Skills.search = v; draw(); }), kind === 'support' ? h('p.note', {}, t('skills.usedOnce')) : null,
			h('div.list', { 'data-keep': 'skills-picker' }, filled ? h('button.entry.quiet', { type: 'button', onclick: clear }, icon('cross'), h('span', {}, h('b', {}, t('skills.takeOut')))) : null, rows, rows.length ? null : h('p.empty', {}, kind === 'support' ? t('skills.noSupports') : t('craft.noMatch'))));
	},
};
