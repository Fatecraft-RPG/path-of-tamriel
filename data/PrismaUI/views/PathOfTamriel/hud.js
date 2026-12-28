// What shows while playing: the quick loot list, the four skills, and notes about what you picked up.
'use strict';
const Hud = { visible: false, loot: null, skills: null, gauges: null, ends: {}, notes: [] };

function hudLoot() {
	const box = $('#hud-loot'), loot = Hud.loot;
	box.hidden = !loot || !loot.lines.length && !loot.hidden;
	if (box.hidden) return;
	box.style.left = (setting('hud.lootX') ?? 62) + '%';
	box.style.top = (setting('hud.lootY') ?? 38) + '%';
	const rows = setting('hud.lootRows') || 10, extra = loot.lines.length - rows + (loot.more || 0);
	box.replaceChildren();
	add(box, [h('h3', {}, loot.title || ''), loot.owned ? h('small.bad', {}, t('hud.owned')) : null,
		loot.lines.slice(0, rows).map(l => h('div.loot-line', { class: 's-' + l.size, style: { color: l.color || '' } }, l.particle && l.particle !== 'none' && ICONS[l.particle] ? icon(l.particle) : h('span.icon'), h('span', {}, l.name), l.count > 1 ? h('small', {}, '× ' + l.count) : null, l.sockets ? h('small', {}, '◇'.repeat(l.sockets)) : null)),
		extra > 0 ? h('small', {}, t('hud.more', extra)) : null, loot.hidden ? h('small', {}, t('hud.hidden', loot.hidden)) : null, loot.lines.length && setting('keys.takeAll') ? h('small.keys', {}, t('hud.takeAll', keyName(setting('keys.takeAll')))) : null]);
}
function hudSkills() {
	const box = $('#hud-skills'), s = Hud.skills;
	box.hidden = !s || setting('hud.skills') === false || !s.slots.some(x => x.skill);
	if (box.hidden) return;
	box.style.left = (setting('hud.skillsX') ?? 83) + '%';
	box.style.bottom = (setting('hud.skillsY') ?? 13) + '%';
	box.classList.toggle('faded', setting('hud.skillsFade') !== false && !s.combat);
	const labels = { main: icon('sword'), off: icon('shield'), power: keyName(setting('keys.powerSkill')), middle: keyName(setting('keys.middleSkill')) };
	box.replaceChildren();
	add(box, [s.slots.map(x => h('div.hud-skill', { class: (x.skill ? 'e-' + skillIcon(x.tags || []) : 'empty') + (x.problem ? ' problem' : ''), 'data-slot': x.slot }, x.skill ? icon(skillIcon(x.tags || [])) : null, h('b.left', {}), h('small', {}, labels[x.slot]))), h('small.which', {}, t('skills.loadout', s.loadout))]);
	for (const x of s.slots) Hud.ends[x.slot] = x.left > 0 ? performance.now() + x.left * 1000 : 0;
	hudTick();
}
/// What fights fill and skills spend. Only what holds something is shown, so a quiet walk shows nothing.
function hudGauges() {
	const box = $('#hud-gauges'), g = Hud.gauges;
	box.hidden = !g || setting('hud.gauges') === false || !g.gauges.length && !(g.barrier > 0);
	if (box.hidden) return;
	box.style.left = (setting('hud.gaugesX') ?? 50) + '%';
	box.style.bottom = (setting('hud.gaugesY') ?? 14) + '%';
	const row = (name, color, value, max, points) => h('div.gauge', { style: { '--gauge': color } }, h('span', {}, name), points
		? h('div.pips', {}, Array.from({ length: Math.min(12, Math.round(max)) }, (_, i) => h('i', { class: i < Math.round(value) ? 'on' : '' })))
		: h('div.bar', {}, h('i', { style: { width: Math.min(100, 100 * value / Math.max(1, max)) + '%' } })), points ? null : h('b', {}, String(Math.round(value))));
	Hud.barrierMost = g.barrier > 0 ? Math.max(Hud.barrierMost || 0, g.barrier) : 0;
	box.replaceChildren();
	add(box, [g.barrier > 0 ? row(t('hud.barrier'), '#9fc4d6', g.barrier, Hud.barrierMost, false) : null, g.gauges.map(x => row(x.name, x.color, x.value, x.max, x.points))]);
}
let ticking = 0;
function hudTick() {
	clearTimeout(ticking);
	let more = false;
	for (const el of document.querySelectorAll('.hud-skill')) {
		const left = Math.max(0, (Hud.ends[el.dataset.slot] || 0) - performance.now()) / 1000;
		el.classList.toggle('waiting', left > 0);
		el.querySelector('.left').textContent = left > 0 ? left >= 1 ? String(Math.ceil(left)) : left.toFixed(1) : '';
		more = more || left > 0;
	}
	if (more) ticking = setTimeout(hudTick, 100);
}
RECEIVE.loot = m => { Hud.loot = m.lines.length || m.hidden ? m : null; hudLoot(); };
RECEIVE.skills = m => { Hud.skills = m; hudSkills(); };
RECEIVE.gauges = m => { Hud.gauges = m; hudGauges(); };
RECEIVE.visible = m => { Hud.visible = m.on; $('#hud').hidden = !m.on; };
RECEIVE.note = m => {
	if (setting('hud.pickups') === false) return;
	const box = $('#hud-notes'), same = [...box.children].find(n => n.dataset.text === m.text);
	if (same) { same.dataset.count = Number(same.dataset.count) + 1; same.lastChild.textContent = ' × ' + same.dataset.count; clearTimeout(same.timer); same.timer = setTimeout(() => same.remove(), 4000); return; }
	const el = h('div.hud-note', { 'data-text': m.text, 'data-count': 1, style: { color: m.color || '' } }, h('span', {}, m.text), h('span', {}, ''));
	el.timer = setTimeout(() => el.remove(), 4000);
	box.append(el);
	while (box.children.length > 8) box.firstChild.remove();
};
function hudStart() {
	$('#hud').hidden = true;
	$('#hud').replaceChildren(h('div', { id: 'hud-loot' }), h('div', { id: 'hud-skills' }), h('div', { id: 'hud-gauges' }), h('div', { id: 'hud-notes' }));
	$('#hud-loot').hidden = $('#hud-skills').hidden = $('#hud-gauges').hidden = true;
}
