// Stands in for the game: answers the screens with the real rules engine, and shows a stretch of tundra behind them.
'use strict';
(() => {
	let engine = null, ready = false, capturing = false, cooldowns = {};
	const send = message => setTimeout(() => window.potReceive(JSON.stringify(message)), 0);
	const handle = request => JSON.parse(engine.ccall('pot_handle', 'string', ['string'], [JSON.stringify(request)]));
	const slotNames = ['main', 'off', 'power', 'middle'];

	function skills(combat) {
		const { loadouts } = handle({ op: 'state' }).state, loadout = loadouts.list[loadouts.active];
		send({ type: 'skills', loadout: loadouts.active + 1, combat, slots: slotNames.map(slot => {
			const r = loadout.slots[slot], skill = r && table('skills', r.skill);
			return skill ? { slot, skill: r.skill, name: skill.name, tags: skill.tags, problem: !!r.problem, cooldown: r.stats.cooldown, left: Math.max(0, ((cooldowns[slot] || 0) - Date.now()) / 1000) } : { slot, skill: '' };
		}) });
	}
	function play() {
		skills(true);
		const gauge = (id, value) => { const g = table('gauges', id); return { id, name: g.name, color: g.color, max: g.max, points: g.points, value }; };
		send({ type: 'gauges', gauges: [gauge('rage', 18), gauge('glory', 64), gauge('frenzy', 2)], barrier: 85 });
		send({ type: 'visible', on: true });
		send(handle({ op: 'preview.loot' }));
		document.getElementById('preview-bar').hidden = false;
	}
	function open(screen, station) {
		document.getElementById('preview-bar').hidden = true;
		send({ type: 'visible', on: false });
		send({ type: 'open', screen, station: station !== false });
	}
	window.potPreview = { open, play, handle };

	document.addEventListener('keydown', e => {
		if (!capturing) return;
		e.preventDefault();
		e.stopPropagation();
		capturing = false;
		send({ type: 'key', code: keyCode(e.code) || 1 });
	}, true);

	const scene = document.createElement('div');
	scene.id = 'preview-scene';
	scene.innerHTML = `<svg viewBox="0 0 1600 900" preserveAspectRatio="xMidYMax slice" aria-hidden="true"><defs><linearGradient id="ps" x2="0" y2="1"><stop stop-color="#5f7f93"/><stop offset="1" stop-color="#dfc9a4"/></linearGradient></defs>
		<path fill="url(#ps)" d="M0 0h1600v900H0z"/><circle cx="1180" cy="330" r="60" fill="#f6e8c4"/><path fill="#9fb0b4" d="M0 520l190-190 90 70 180-240 150 190 100-60 210 190 160-150 140 120 180-170 200 220v400H0z"/><path fill="#e9eae6" d="M460 160l70 88-36-12-22 30-30-26-44 20zM1220 330l50 48-30 2-24 24-20-30-40 14zM190 330l40 32-30 6-16 20-26-20z"/>
		<path fill="#6f8483" d="M0 620l260-120 240 90 300-110 260 100 260-90 280 120v300H0z"/><path fill="#4f5f55" d="M0 720l400-70 420 60 380-70 400 80v200H0z"/><path fill="#33403a" d="M0 800l500-40 500 50 600-50v140H0z"/>
		<path fill="#2a3230" d="M260 780V560h26v220zM320 780V500h30v280zM250 548h110v18H250zM1330 800V600l16-60 16 60v200z"/><path fill="#5b4630" d="M880 776h150v62H880z"/><path fill="#7a5f3f" d="M880 776c0-34 24-46 75-46s75 12 75 46z"/><path fill="#c9a45a" d="M947 768h16v22h-16z"/></svg>`;
	const bar = document.createElement('div');
	bar.id = 'preview-bar';
	bar.hidden = true;
	const style = document.createElement('style');
	style.textContent = `#preview-scene{position:fixed;inset:0;z-index:-1}#preview-scene svg{width:100%;height:100%}#preview-bar{position:fixed;left:1rem;top:1rem;display:flex;flex-wrap:wrap;gap:.4rem;z-index:4;max-width:calc(100vw - 2rem)}#preview-bar p{flex-basis:100%;background:#171b1dcc;padding:.4rem .8rem;max-width:44rem}@media(max-width:700px){#hud-loot{left:auto!important;right:1rem}}`;
	document.head.append(style);
	document.body.prepend(scene);
	document.body.append(bar);

	PotEngine().then(module => {
		engine = module;
		engine.ccall('pot_start', null, ['number'], [2026]);
		window.potSend = text => {
			const request = JSON.parse(text);
			if (request.op === 'ui.ready') { ready = true; return; }
			if (request.op === 'ui.close' || request.op === 'ui.vanilla') return play();
			if (request.op === 'ui.capture') { capturing = request.on; return; }
			if (ready) send({ ...handle(request), type: 'answer' });
		};
		const make = (label, act) => { const b = document.createElement('button'); b.type = 'button'; b.textContent = label; b.onclick = act; return b; };
		const note = document.createElement('p');
		note.textContent = 'A preview with made-up gear, running the mod’s real rules. In the game you would see Skyrim here.';
		bar.append(note, ...Object.entries({ crafting: 'Crafting', skills: 'Skills', stash: 'Stash', filter: 'Loot filter', settings: 'Settings' }).map(([id, label]) => make(label, () => open(id))), make('Look in another chest', () => send(handle({ op: 'preview.loot' }))), make('Cast a skill', () => { cooldowns.middle = Date.now() + 4000; skills(true); send({ type: 'note', text: 'Glass Talos’s Favour', color: '#d9c79a' }); }));
		const wanted = location.hash.slice(1);
		const wait = setInterval(() => { if (!ready || !S.content || !S.state || !S.groups.length) return; clearInterval(wait); wanted === 'play' ? play() : open(TABS.includes(wanted) ? wanted : 'crafting'); }, 30);
	});
})();
