// Drives the screens in a browser against the real rules engine, the way a player would.
//   tools/preview/build.sh dist/preview && node tests/screens.js dist/preview [folder for pictures]
'use strict';
const path = require('path');
const { chromium } = require('playwright');
const page_ = 'file://' + path.resolve(process.argv[2] || 'dist/preview', 'index.html'), pictures = process.argv[3];
let checks = 0, failed = 0;
const check = (ok, what, more) => { ++checks; if (!ok) { ++failed; console.log('FAILED ' + what + (more ? ': ' + more : '')); } };

const tests = {
	async crafting(p) {
		const pick = async (words, wanted) => { await p.fill('#craft-search', words); await p.locator('.gear .entry', wanted ? { hasText: wanted } : {}).first().click(); await p.waitForFunction(() => document.querySelector('.centre .item')); };
		const rarity = () => p.evaluate(() => itemBy(Craft.item).rarity);
		const settle = () => p.waitForFunction(() => !Craft.busy && (!Craft.pick || Craft.plan));
		const use = async name => { await p.locator('.stone', { hasText: name }).click(); await settle(); await p.click('#craft-go'); await p.waitForTimeout(60); await settle(); };
		await settle();
		check(await p.locator('.plan h2').innerText() !== '', 'a craft is chosen at the start');

		await pick('mace');
		check(await rarity() === 'normal', 'the mace starts Normal');
		const before = await p.evaluate(() => owned('currency:breath:4') + owned('currency:breath:5'));
		await use("Kynareth's Breath");
		check(await rarity() === 'magic', 'Kynareth’s Breath made it Magic');
		check(await p.locator('.mod.fresh').count() === 1, 'the new modifier is marked');
		check(before - await p.evaluate(() => owned('currency:breath:4') + owned('currency:breath:5')) <= 1, 'it cost at most one');
		await p.locator('.stone', { hasText: "Kynareth's Breath" }).click();
		await settle();
		check(await p.locator('.plan .refusal').innerText() === 'This needs a Normal item.', 'a wrong craft says why');
		check(await p.locator('#craft-go').isDisabled(), 'and can’t be done');

		await use("Mara's Bond");
		check(await p.locator('.centre .socket').count() === 1, 'Mara’s Bond added a socket');
		await p.locator('.trays .tabs button', { hasText: 'Augments' }).click();
		await p.locator('.trays .card:not(.blocked)').first().click();
		await settle();
		await p.click('#craft-go');
		await p.waitForSelector('.centre .socket.full');
		check(true, 'an augment went in');

		await p.locator('.trays .tabs button', { hasText: 'Smithing' }).click();
		await p.locator('.trays .card', { hasText: 'Temper' }).click();
		await settle();
		await p.click('#craft-go');
		await p.waitForFunction(() => itemBy(Craft.item).temper === 1);

		await p.locator('.stone', { hasText: "Molag Bal's Brand" }).click();
		await settle();
		check(await p.locator('.plan .odd').count() > 5, 'the final craft lists what could happen');
		const shown = await p.evaluate(() => Craft.plan.outcomes.reduce((sum, o) => sum + o.percent, 0));
		check(Math.abs(shown - 100) < 0.01, 'its chances add up to 100%');
		await p.click('#craft-go');
		await p.waitForSelector('#dialog-yes');
		await p.keyboard.press('Escape');
		check(await p.evaluate(() => !itemBy(Craft.item).locked), 'saying no leaves the item alone');
		await p.click('#craft-go');
		await p.click('#dialog-yes');
		await p.waitForFunction(() => !itemBy(Craft.item) || itemBy(Craft.item).locked);

		await pick('blood fang');
		await p.locator('.trays .tabs button', { hasText: 'Rune fragments' }).click();
		const shard = p.locator('.trays .card:not(.blocked)', { hasText: 'physical' });
		await shard.click();
		await settle();
		await p.click('#craft-go');
		await p.waitForFunction(() => itemBy(Craft.item).mods.some(m => m.id === 'weighty'));
		await p.locator('.stone', { hasText: "Clavicus's Bargain" }).dispatchEvent('mousedown', { button: 2 });
		await p.waitForTimeout(80);
		await settle();
		check(await p.locator('.mod.fresh').count() === 1, 'a right-click used the currency at once');
	},
	async station(p) {
		await p.evaluate(() => potPreview.open('crafting', false));
		await p.waitForSelector('.banner');
		check(await p.locator('.top-end', { hasText: "Skyrim's crafting menu" }).count() === 0, 'no way to a station menu when away from one');
	},
	async skills(p) {
		await p.locator('.loadout-bar button', { hasText: 'Loadout 2' }).click();
		await p.locator('.skill').first().click();
		await p.locator('.library .entry', { hasText: 'Ice Spike' }).click();
		await p.waitForFunction(() => (S.state.loadouts.list[1].slots.main || {}).skill === 'ice-spike');
		check((await p.locator('.hand').first().innerText()).includes('Empty hand') && await p.locator('.hand').first().locator('.support').count() === 0, 'an empty hand holds a skill, but no supports');
		await p.locator('.weapon').first().click();
		await p.locator('.library .entry', { hasText: 'Greatsword' }).click();
		await p.waitForFunction(() => S.state.loadouts.list[1].main);
		check(await p.locator('.weapon').nth(1).innerText().then(x => x.includes('Held in both hands')), 'a two-handed weapon fills both hands');
		await p.locator('.skill').first().click();
		await p.locator('.library .entry', { hasText: 'Ice Spike' }).click();
		await p.waitForFunction(() => S.state.loadouts.list[1].slots.main.skill === 'ice-spike');
		const damage = () => p.evaluate(() => S.state.loadouts.list[1].slots.main.stats.damage);
		const plain = await damage();
		await p.locator('.support').first().click();
		await p.waitForFunction(() => Object.keys(Skills.fits).length);
		await p.locator('.library .entry', { hasText: 'Giant' }).click();
		await p.waitForFunction(() => document.querySelector('.support.full'));
		check(await damage() > plain, 'Giant’s Grip raised the damage');
		await p.locator('.loadout-bar button', { hasText: 'Use this loadout' }).click();
		await p.waitForFunction(() => S.state.loadouts.active === 1);
		await p.locator('.support.full').first().click();
		await p.locator('.library .entry', { hasText: 'Take it out' }).click();
		await p.waitForFunction(() => !document.querySelector('.support.full'));

		await p.locator('.library .entry', { hasText: 'Lightning Bolt' }).click();
		await p.locator('.chosen .primary').click();
		await p.waitForFunction(() => skillLevel('lightning-bolt').level > 0);
		check(await p.evaluate(() => skillLevel('lightning-bolt').level === skillLevel('lightning-bolt').qualified), 'the suggested tome reaches the level the character allows');
		await p.locator('.library .tabs button', { hasText: 'Supports' }).click();
		await p.locator('.library .entry', { hasText: 'Wide Horizon' }).click();
		await p.locator('.gems button:not(.dull)').first().click();
		await p.waitForFunction(() => S.state.supports['wide-horizon']);

		await p.locator('.library .tabs button').first().click();
		const all = await p.locator('.library .entry').count();
		await p.fill('#library-search', 'crossbow');
		await p.waitForFunction(n => { const now = document.querySelectorAll('.library .entry').length; return now > 3 && now < n / 2; }, all);
		await p.fill('#library-search', 'packrat');
		await p.locator('.library .entry', { hasText: "Packrat's Pride" }).click();
		await p.locator('.chosen .primary').click();
		await p.waitForSelector('.always-row');
		const held = () => p.evaluate(() => S.state.loadouts.list[1].reserved?.stamina || 0);
		check(await held() === 0, 'an always-on skill holds nothing back until it is on');
		await p.locator('.always-row', { hasText: "Packrat's Pride" }).locator('button, input').first().click();
		await p.waitForFunction(() => S.state.loadouts.list[1].always.includes('packrats-pride'));
		check(await held() > 0, 'switched on, it holds back some stamina');
		check((await p.locator('.always h2').innerText()).includes('%'), 'and the screen says how much');
		const raw = await p.evaluate(() => S.content.supports.filter(s => !s.values).flatMap(s => (s.effects || []).filter(e => tOr('num.' + e.stat, '') === '').map(e => s.name + ': ' + e.stat))
			.concat(S.content.supports.filter(s => /\b[a-z]+[A-Z]/.test(supportSays(s, 1)) || !supportSays(s, 1)).map(s => s.name)));
		check(raw.length === 0, 'every support speaks in plain words', raw.join(', '));
		const open = await p.evaluate(() => S.content.skills.concat(S.content.supports).flatMap(s => {
			const text = S.content.supports.includes(s) ? [1, 2, 3, 4, 5, 6].map(g => supportSays(s, g)).join(' ') : skillText(s) + skillText(s, { damage: 10 });
			return /[{}]|undefined|NaN|\ba (8|11|18)\b/.test(text) ? [s.id] : [];
		}));
		check(open.length === 0, 'every skill and support says all its numbers', open.join(' '));
	},
	async stash(p) {
		await p.locator('.slot', { hasText: "Dibella's Touch" }).click();
		await p.waitForSelector('.stash-side .primary');
		const total = () => p.evaluate(() => Object.values(countsOf('currency', 'touch')).reduce((a, b) => a + b, 0));
		const before = await total();
		await p.locator('.stash-side .primary').first().click();
		await p.waitForFunction(n => Object.values(countsOf('currency', 'touch')).reduce((a, b) => a + b, 0) === n - 3, before);
		await p.locator('.stash-side button', { hasText: 'Combine everything' }).click();
		await p.click('#dialog-yes');
		await p.waitForFunction(() => S.state.wallet.filter(w => w.kind === 'currency' && w.id === 'touch' && w.rate).every(w => w.count < w.rate));
		await p.locator('.stash-bar button', { hasText: 'Rune fragments' }).click();
		check(await p.locator('.matrix > div').count() > 10, 'fragments are listed by tier');
		await p.locator('.stash-bar button', { hasText: 'Augments' }).click();
		await p.locator('.matrix .name').first().click();
		await p.locator('.stash-bar button', { hasText: 'Tomes and gems' }).click();
		check(await p.locator('.slot.flat').count() > 3, 'tomes and soul gems are listed');
		await p.locator('.stash-bar button', { hasText: 'Gear' }).click();
		const gear = await p.evaluate(() => S.state.items.length);
		await p.locator('button', { hasText: 'Select Normal' }).click();
		await p.waitForSelector('.stash-side .primary:not(:disabled)');
		const chosen = await p.locator('.cell.on').count();
		await p.locator('.stash-side .primary').click();
		await p.waitForFunction(n => S.state.items.length === n, gear - chosen);
		check(chosen > 2, 'Normal gear was selected and broken down');
	},
	async filter(p) {
		await p.waitForSelector('.filter-editor');
		check(await p.locator('.pills .on').innerText() === 'Standard', 'the filter in use is marked');
		await p.locator('.rule .name', { hasText: 'Magic gear' }).click();
		await p.locator('.filter-editor .tabs button', { hasText: 'Hide' }).click();
		await p.waitForFunction(() => Loot.preview.lines.filter(l => l.show && l.rarity === 'magic').length === 0);
		await p.locator('button', { hasText: 'Add a rule' }).click();
		await p.waitForFunction(() => Loot.content.rules[0].name === 'New rule');
		await p.locator('#rule-condition > button').click();
		await p.locator('#rule-condition .choice-list button', { hasText: 'Item level' }).click();
		await p.waitForSelector('#cond-levelAtLeast');
		await p.fill('#cond-levelAtLeast', '60');
		await p.locator('#cond-levelAtLeast').blur();
		await p.waitForFunction(() => Loot.content.rules[0].when.levelAtLeast === 60);
		await p.keyboard.press('Escape');
		await p.waitForSelector('.dialog');
		await p.keyboard.press('Escape');
		check(await p.locator('.filter-editor').count() === 1, 'unsaved changes are not lost by accident');
		await p.locator('button', { hasText: 'Save filter' }).click();
		await p.waitForFunction(() => Loot.id === 'my-standard');
		check(await p.locator('.pills button', { hasText: 'Standard' }).count() === 2, 'the original filter is still there');
		await p.locator('.filter-preview button', { hasText: 'Delete' }).click();
		await p.click('#dialog-yes');
		await p.waitForFunction(() => Loot.id === 'standard');
	},
	async settings(p) {
		const page = name => p.locator('.pages button', { hasText: name }).first().click();
		await p.click('[id="set-keys.crafting"]');
		await p.keyboard.press('j');
		await p.waitForFunction(() => setting('keys.crafting') === 36);
		check(await p.locator('[id="set-keys.crafting"]').innerText() === 'J', 'a new key is captured');
		await p.locator('.setting.changed .reset button').first().click();
		await p.waitForFunction(() => setting('keys.crafting') === 0);

		await p.fill('#settings-search', 'loot amount');
		await p.fill('[id="set-loot.quantity"]', '250');
		await p.locator('[id="set-loot.quantity"]').blur();
		await p.waitForFunction(() => setting('loot.quantity') === 250);
		await p.fill('#settings-search', '');
		await page('Presets');
		await p.locator('.setting', { hasText: 'Relaxed' }).locator('button').click();
		await p.click('#dialog-yes');
		await p.waitForFunction(() => setting('loot.quantity') !== 250);

		await page('Game content');
		await p.waitForSelector('.page .card b');  // the list takes a moment, and an empty one would skip these checks
		for (const name of await p.locator('.page .card b').allInnerTexts()) {
			await p.locator('.page .card', { has: p.locator(`b:text-is("${name}")`) }).click();
			await p.waitForSelector('.content-editor .field');
			check(await p.locator('.content-editor .field').count() > 0, name + ' can be edited');
			await p.locator('button', { hasText: 'All tables' }).click();
			await p.waitForSelector('.page .card');
		}
		await p.locator('.page .card', { hasText: 'Skills' }).click();
		await p.fill('#content-find', 'Mammoth Weather');
		await p.locator('.content-editor .list button', { hasText: 'Mammoth Weather' }).click();
		await p.fill('#edit-values-height', '55');
		await p.locator('#edit-values-height').blur();
		await p.waitForFunction(() => table('skills', 'mammoth-weather').values.height === 55);
		check(await p.evaluate(() => skillText(table('skills', 'mammoth-weather')).includes('55 feet')), 'a changed number of a skill shows in its text');
		check(await p.locator('#edit-spend-glory').count() === 1, 'what a skill uses up can be edited');
		await p.locator('button', { hasText: 'All tables' }).click();
		await p.waitForSelector('.page .card');
		await p.locator('.page .card', { hasText: 'Modifiers' }).click();
		await p.waitForSelector('#edit-tiers-9-1');
		await p.fill('#edit-tiers-9-1', '12');
		await p.locator('#edit-tiers-9-1').blur();
		await p.waitForFunction(() => S.content.modifierTexts.sharp[9].includes('12'));
		await p.fill('#edit-weight', '-5');
		await p.locator('#edit-weight').blur();
		await p.waitForSelector('.toast.bad');
		check(await p.evaluate(() => table('modifiers', 'sharp').weight) === 100, 'an impossible value is refused');
		await p.locator('button', { hasText: 'Undo my changes' }).click();
		await p.waitForFunction(() => !S.content.modifierTexts.sharp[9].includes('12'));

		await page('Problems');
		await p.waitForSelector('.page button');
		check((await p.locator('.page .note').innerText()).includes('without problems'), 'the shipped files have no problems');
		await page('Test tools');
		await p.locator('button', { hasText: 'Turn on test tools' }).click();
		await p.locator('button', { hasText: 'Make it' }).click();
		await p.waitForSelector('.toast');
		await p.locator('.page button', { hasText: 'Measure' }).click();
		await p.waitForSelector('.drops');
		check(await p.locator('.drops .line').count() > 10, 'drops can be measured');
		await p.locator('button', { hasText: 'Give me 20' }).click();
		await p.waitForFunction(() => owned('currency:blessing:0') >= 20);
	},
	async play(p) {
		check(await p.locator('#hud-loot .loot-line').count() > 0, 'the loot list shows');
		check(await p.locator('.hud-skill').count() === 4, 'the four skills show');
		check(await p.locator('.gauge').count() === 4 && await p.locator('.pips i.on').count() === 2, 'the barrier and three gauges show');
		await p.locator('#preview-bar button', { hasText: 'Cast a skill' }).click();
		await p.waitForSelector('.hud-skill.waiting');
		check(await p.locator('.hud-note').count() === 1, 'a pickup note shows');
		await p.locator('#preview-bar button', { hasText: 'Stash' }).click();
		await p.waitForSelector('.stash-main');
		await p.keyboard.press('k');
		await p.waitForSelector('.loadout');
		await p.keyboard.press('Escape');
		await p.waitForFunction(() => document.getElementById('shell').hidden);
	},
};

(async () => {
	const browser = await chromium.launch();
	await Promise.all(Object.entries(tests).map(async ([name, run]) => {
		const p = await browser.newPage({ viewport: { width: 1920, height: 1080 } });
		p.setDefaultTimeout(5000);
		p.on('pageerror', e => check(false, `${name}: ${e.stack.split('\n').slice(0, 3).join(' | ')}`));
		try {
			await p.goto(page_ + '#' + name);
			await p.waitForFunction(() => S.groups.length && S.state && (S.screen || !document.getElementById('hud').hidden));
			await run(p);
		} catch (e) {
			check(false, `${name}: ${e.message.split('\n').slice(0, 4).join(' | ')}`);
		}
		if (pictures) await p.screenshot({ path: path.join(pictures, `after-${name}.png`) });
		await p.close();
	}));
	await browser.close();
	console.log(`${checks} checks, ${failed} failed`);
	process.exit(failed ? 1 : 0);
})();
