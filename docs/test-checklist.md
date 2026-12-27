# Test checklist

**Ticked points passed in the mod's own self-test inside Skyrim 1.7.104.** It gives itself items and presses no keys, so the rest still needs a person. The order matters: the first parts carry everything after them, so stop and report if one fails. Each entry names what is most likely to go wrong.

Before you start: use a new save, turn on **Settings, Testing, Test tools** and **Detailed log**, and keep a second save to go back to. Test tools hand out materials and gear, so you don't have to farm.

## 1. It starts

- [x] The main menu loads without a crash or a message from the mod.
- [x] `PathOfTamriel.log` ends its start-up without the word "error".
- [ ] In a new game, F7 opens Settings and Esc closes it.
- [ ] You can type in the search field, scroll with the mouse wheel, and drag a slider.
- [ ] After closing, you can move and look around normally.
- [ ] F8, K and N open their screens.

## 2. Items keep their identity

This is the riskiest part, because Skyrim has to remember which sword is which.

- [x] Give yourself two swords of the same kind with Test tools. Craft on one. Only that one changes.
- [x] Save and load. The modifiers are still there.
- [ ] The same after quitting to the desktop.
- [x] Drop the sword and pick it up again.
- [x] Put it in a chest and take it back.
- [ ] The same after leaving the area for a while.
- [ ] Sell it and buy it back.
- [ ] Put it on a weapon rack or mannequin.
- [ ] Improve or enchant a copy in Skyrim's own menu. Nothing gets mixed up.

## 3. Modifiers work

- [x] Equip an item with health. Your health goes up. Unequip it, and it goes back down.
- [x] Do that ten times quickly. The numbers still match.
- [x] Load a save while wearing it. The bonus counts once, not twice.
- [ ] Movement speed changes straight away, not only after sneaking.
- [ ] Added fire, frost, shock and poison damage show on hit.
- [ ] Health on hit and on kill work with a sword, a bow and a spell.

## 4. Crafting

- [ ] A forge and an enchanting table open the crafting screen. "Skyrim's crafting menu" opens the old one.
- [ ] Away from a station, changing gear is refused, but combining works.
- [ ] Each currency does what it says and costs what the screen shows.
- [x] Tempering makes the item stronger in your inventory. Reforging changes its material.
- [ ] Sockets and augments work on a weapon and a shield.
- [ ] The final craft locks the item.
- [ ] Smithing, Enchanting and Alchemy gain experience.

## 5. Loot

- [x] Killed enemies and unopened chests hold our loot.
- [ ] The quick loot list shows up, matches what is really inside, and takes only what it shows.
- [ ] Merchant chests, player homes, owned containers and quest items are left alone.
- [x] Materials go to the stash, not your inventory.
- [ ] Changing the loot filter changes the list at once.
- [ ] Gear only drops in kinds that make sense. **Watch for quest items and odd robes, staffs or jewellery.** Stop one from dropping with `neverDrop` in `classification.jsonc`.
- [ ] A crowded fight doesn't stutter when many enemies die at once.

## 6. Skills

- [ ] Inscribe a tome, put the skill on your weapon, and cast it with attack.
- [ ] Shield or off-hand, powers key and middle mouse cast their own skills.
- [ ] Twin Paths fires more projectiles, and they go where you aim in first **and** third person.
- [ ] Cost, cooldown and damage match the Skills screen.
- [x] Switching loadouts swaps the weapons.
- [ ] V does that.
- [ ] Attacking still feels normal without a skill in that hand, and with a menu, lockpicking or dialogue open.

## 7. Known weak spots

- Damage follows Skyrim's difficulty, as its own damage does. On Master, hits do half of what the screens say.
- Skills don't have casting animations yet. They simply go off.
- Block and evade chance give the health back after the hit, so they can't save you from a killing blow.
- Gamepad buttons can fire skills, but the screens need a mouse and keyboard.

## Reporting

For each problem, note the step, what happened, your game version, and add `PathOfTamriel.log`. If the game crashed, the crash log from Crash Logger SSE helps most.
