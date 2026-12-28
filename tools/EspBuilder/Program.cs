// Makes PathOfTamriel.esp, and checks that every Skyrim form and keyword the data files name really exists.
//
//   dotnet run --project tools/EspBuilder -- build <PathOfTamriel.esp>
//   dotnet run --project tools/EspBuilder -- check <data/SKSE/Plugins/PathOfTamriel>
//
// The records are mostly blank. The plugin fills them in when the game starts, from the content files, so new skills,
// stats and materials never need a new version of this file.

using System.Reflection;
using System.Text.Json;
using System.Text.RegularExpressions;
using Mutagen.Bethesda;
using Mutagen.Bethesda.FormKeys.SkyrimSE;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;

return args switch
{
    ["build", var path] => Build(path),
    ["check", var folder] => Check(folder),
    _ => Usage()
};

static int Usage()
{
    Console.Error.WriteLine("use: build <file.esp>  or  check <data folder>");
    return 2;
}

static int Build(string path)
{
    const SkyrimRelease Release = SkyrimRelease.SkyrimSE;
    var mod = new SkyrimMod(ModKey.FromFileName("PathOfTamriel.esp"), Release);
    mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;  // a light plugin: it takes no place in the load order
    mod.ModHeader.Author = "Fatecraft";
    mod.ModHeader.Description = "Path of Tamriel. The mod fills these records in while the game runs.";
    FormKey Id(uint id) => new(mod.ModKey, id);

    // These IDs are the same as in plugin/src/Mod.h. They are part of every save, so never change one.
    string[] materials = ["Divine", "Daedric", "Shard", "Scrap", "Tome", "Augment"];
    for (uint i = 0; i < materials.Length; ++i)
        mod.MiscItems.Add(new MiscItem(Id(0x800 + i), Release) { EditorID = "PoT_Material" + materials[i], Name = "Crafting material", Weight = 0, Value = 0 });

    (string Name, ActorValue Resist, IFormLinkGetter<IKeywordGetter>? Keyword, IFormLinkGetter<IEffectShaderGetter>? Shader)[] hits =
    [
        ("Physical", ActorValue.None, null, null),
        ("Fire", ActorValue.ResistFire, Skyrim.Keyword.MagicDamageFire, Skyrim.EffectShader.FireFXShader),
        ("Frost", ActorValue.ResistFrost, Skyrim.Keyword.MagicDamageFrost, Skyrim.EffectShader.FrostFXShader),
        ("Shock", ActorValue.ResistShock, Skyrim.Keyword.MagicDamageShock, Skyrim.EffectShader.ShockFXShader),
        ("Poison", ActorValue.PoisonResist, null, null)
    ];
    for (uint i = 0; i < hits.Length; ++i)
    {
        var hit = hits[i];
        var effect = new MagicEffect(Id(0x810 + i), Release)
        {
            EditorID = "PoT_HitEffect" + hit.Name,
            Name = hit.Name + " damage",
            Description = "",
            Archetype = new MagicEffectArchetype { ActorValue = ActorValue.Health },
            MagicSkill = ActorValue.None,
            ResistValue = hit.Resist,
            CastType = CastType.FireAndForget,
            TargetType = TargetType.Touch,
            Flags = MagicEffect.Flag.Hostile | MagicEffect.Flag.Detrimental | MagicEffect.Flag.NoDuration | MagicEffect.Flag.NoArea | MagicEffect.Flag.HideInUI
        };
        if (hit.Keyword is not null)
            effect.Keywords = [hit.Keyword.FormKey.ToLink<IKeywordGetter>()];
        if (hit.Shader is not null)
            effect.HitShader.SetTo(hit.Shader);
        mod.MagicEffects.Add(effect);
        mod.Spells.Add(NewSpell(0x818 + i, "PoT_Hit" + hit.Name, hit.Name + " damage", SpellType.Spell, CastType.FireAndForget, TargetType.Touch, [effect]));
    }

    var stats = new List<MagicEffect>();
    for (uint i = 0; i < 32; ++i)
    {
        var effect = new MagicEffect(Id(0x820 + i), Release)
        {
            EditorID = $"PoT_Stat{i:00}",
            Name = "Gear",
            Description = "",
            Archetype = new MagicEffectArchetype { ActorValue = ActorValue.Health },
            MagicSkill = ActorValue.None,
            ResistValue = ActorValue.None,
            CastType = CastType.ConstantEffect,
            TargetType = TargetType.Self,
            Flags = MagicEffect.Flag.Recover | MagicEffect.Flag.NoDuration | MagicEffect.Flag.NoArea | MagicEffect.Flag.HideInUI
        };
        mod.MagicEffects.Add(effect);
        stats.Add(effect);
    }
    mod.Spells.Add(NewSpell(0x840, "PoT_GearA", "Gear", SpellType.Ability, CastType.ConstantEffect, TargetType.Self, stats));
    mod.Spells.Add(NewSpell(0x841, "PoT_GearB", "Gear", SpellType.Ability, CastType.ConstantEffect, TargetType.Self, stats));

    // What skills do to others for a while. The strength and the seconds are set for each use.
    (string Name, ActorValue Value)[] afflictions =
    [
        ("Armour", ActorValue.DamageResist), ("Speed", ActorValue.SpeedMult), ("Damage", ActorValue.AttackDamageMult), ("AttackSpeed", ActorValue.WeaponSpeedMult),
        ("FireResist", ActorValue.ResistFire), ("FrostResist", ActorValue.ResistFrost), ("ShockResist", ActorValue.ResistShock), ("PoisonResist", ActorValue.PoisonResist), ("MagicResist", ActorValue.ResistMagic)
    ];
    for (uint i = 0; i < afflictions.Length; ++i)
        AddTouch(0x850 + i, 0x860 + i, afflictions[i].Name, new MagicEffectArchetype { ActorValue = afflictions[i].Value }, MagicEffect.Flag.Recover | MagicEffect.Flag.Detrimental);
    (string Name, MagicEffectArchetype.TypeEnum Type, ActorValue Value)[] minds =
    [
        ("Paralysis", MagicEffectArchetype.TypeEnum.Paralysis, ActorValue.Paralysis), ("Fear", MagicEffectArchetype.TypeEnum.Demoralize, ActorValue.Confidence),
        ("Calm", MagicEffectArchetype.TypeEnum.Calm, ActorValue.Aggression), ("Rage", MagicEffectArchetype.TypeEnum.Frenzy, ActorValue.Aggression)
    ];
    for (uint i = 0; i < minds.Length; ++i)
        AddTouch(0x870 + i, 0x878 + i, minds[i].Name, new MagicEffectArchetype(minds[i].Type) { ActorValue = minds[i].Value }, MagicEffect.Flag.Recover);

    // Creatures that skills call, and explosions that skills show. The plugin copies Skyrim's own into these.
    for (uint i = 0; i < 16; ++i)
    {
        var effect = new MagicEffect(Id(0x880 + i), Release)
        {
            EditorID = $"PoT_SummonEffect{i:00}",
            Name = "Summon",
            Description = "",
            Archetype = new MagicEffectArchetype { ActorValue = ActorValue.None },
            CastType = CastType.FireAndForget,
            TargetType = TargetType.TargetLocation,
            Flags = MagicEffect.Flag.HideInUI
        };
        mod.MagicEffects.Add(effect);
        mod.Spells.Add(NewSpell(0x890 + i, $"PoT_Summon{i:00}", "Summon", SpellType.Spell, CastType.FireAndForget, TargetType.TargetLocation, [effect]));
    }
    for (uint i = 0; i < 64; ++i)
        mod.Explosions.Add(new Explosion(Id(0x8A0 + i), Release) { EditorID = $"PoT_Burst{i:00}", Name = "" });

    // Skyrim lets a conjurer have one or two creatures. While a skill has more of them out, this perk makes room.
    var crowd = new Perk(Id(0x8F0), Release) { EditorID = "PoT_Crowd", Name = "", Description = "", NumRanks = 1, Hidden = true };
    crowd.Effects.Add(new PerkEntryPointModifyValue { EntryPoint = APerkEntryPointEffect.EntryType.ModCommandedActorLimit, Modification = PerkEntryPointModifyValue.ModificationType.Add, Value = 30, PerkConditionTabCount = 1 });
    mod.Perks.Add(crowd);

    for (uint i = 0; i < 256; ++i)
        mod.Spells.Add(NewSpell(0x900 + i, $"PoT_Skill{i:000}", "Skill", SpellType.Spell, CastType.FireAndForget, TargetType.Self, []));

    Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(path))!);
    mod.WriteToBinary(path);

    // Read it back, so a broken file never ships.
    using var read = SkyrimMod.CreateFromBinaryOverlay(path, Release);
    var ids = read.EnumerateMajorRecords().Select(r => r.FormKey.ID).ToList();
    if (!read.ModHeader.Flags.HasFlag(SkyrimModHeader.HeaderFlag.Small) || ids.Count != 6 + 2 * 5 + 32 + 2 + 2 * 9 + 2 * 4 + 2 * 16 + 64 + 1 + 256 || ids.Any(id => id is < 0x800 or > 0xFFF) || ids.Distinct().Count() != ids.Count)
    {
        Console.Error.WriteLine($"the written file is wrong: {ids.Count} records");
        return 1;
    }
    Console.WriteLine($"wrote {ids.Count} records to {path}; masters: {string.Join(", ", read.ModHeader.MasterReferences.Select(m => m.Master))}");
    return 0;

    void AddTouch(uint effectId, uint spellId, string name, MagicEffectArchetype archetype, MagicEffect.Flag flags)
    {
        var effect = new MagicEffect(Id(effectId), Release)
        {
            EditorID = "PoT_Effect" + name,
            Name = name,
            Description = "",
            Archetype = archetype,
            MagicSkill = ActorValue.None,
            ResistValue = ActorValue.None,
            CastType = CastType.FireAndForget,
            TargetType = TargetType.Touch,
            Flags = flags | MagicEffect.Flag.Hostile | MagicEffect.Flag.NoArea | MagicEffect.Flag.HideInUI
        };
        mod.MagicEffects.Add(effect);
        mod.Spells.Add(NewSpell(spellId, "PoT_Spell" + name, name, SpellType.Spell, CastType.FireAndForget, TargetType.Touch, [effect]));
    }

    Spell NewSpell(uint id, string editorId, string name, SpellType type, CastType cast, TargetType target, IEnumerable<MagicEffect> effects)
    {
        var spell = new Spell(Id(id), Release)
        {
            EditorID = editorId,
            Name = name,
            Description = "",
            Type = type,
            CastType = cast,
            TargetType = target,
            BaseCost = 0,
            Flags = SpellDataFlag.ManualCostCalc | SpellDataFlag.AreaEffectIgnoresLOS | SpellDataFlag.NoAbsorbOrReflect | SpellDataFlag.NoDualCastModification
        };
        spell.EquipmentType.SetTo(Skyrim.EquipType.EitherHand);
        foreach (var effect in effects)
            spell.Effects.Add(new Effect { BaseEffect = effect.ToNullableLink<IMagicEffectGetter>(), Data = new EffectData { Magnitude = 0, Area = 0, Duration = 0 } });
        return spell;
    }
}

static int Check(string folder)
{
    var forms = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    var names = new Dictionary<string, HashSet<string>>();
    foreach (var type in typeof(Skyrim).Assembly.GetTypes().Where(t => t.IsNested))
    {
        foreach (var member in type.GetProperties(BindingFlags.Public | BindingFlags.Static))
        {
            if (member.GetValue(null) is not IFormLinkGetter { FormKeyNullable: { } key })
                continue;
            forms.Add($"{key.ModKey.FileName}|0x{key.ID:X6}");
            if (!names.TryGetValue(type.Name, out var list))
                names[type.Name] = list = [];
            list.Add(member.Name);
        }
        foreach (var member in type.GetFields(BindingFlags.Public | BindingFlags.Static))
        {
            if (member.GetValue(null) is not IFormLinkGetter { FormKeyNullable: { } key })
                continue;
            forms.Add($"{key.ModKey.FileName}|0x{key.ID:X6}");
            if (!names.TryGetValue(type.Name, out var list))
                names[type.Name] = list = [];
            list.Add(member.Name);
        }
    }
    if (forms.Count < 50000)
    {
        Console.Error.WriteLine($"only {forms.Count} known forms were read, so nothing was checked");
        return 1;
    }

    var problems = new List<string>();
    int checkedForms = 0, checkedNames = 0;
    foreach (var file in Directory.EnumerateFiles(folder, "*.jsonc", SearchOption.AllDirectories))
    {
        // Comments explain the format with made-up examples, so they are taken out first.
        var text = JsonSerializer.Serialize(JsonDocument.Parse(File.ReadAllText(file), new JsonDocumentOptions { CommentHandling = JsonCommentHandling.Skip, AllowTrailingCommas = true }).RootElement,
            new JsonSerializerOptions { Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping });
        foreach (Match match in Regex.Matches(text, "\"([^\"|]+\\.es[mpl])\\|(0x[0-9A-Fa-f]+)\""))
        {
            ++checkedForms;
            if (!forms.Contains($"{match.Groups[1].Value}|0x{Convert.ToUInt32(match.Groups[2].Value, 16):X6}"))
                problems.Add($"{Path.GetFileName(file)}: no such form {match.Value}");
        }
    }

    var rules = JsonDocument.Parse(File.ReadAllText(Path.Combine(folder, "content", "classification.jsonc")), new JsonDocumentOptions { CommentHandling = JsonCommentHandling.Skip, AllowTrailingCommas = true }).RootElement;
    void Need(string kind, string name)
    {
        ++checkedNames;
        if (!names[kind].Contains(name))
            problems.Add($"classification.jsonc: no {kind} called {name}");
    }
    foreach (var table in new[] { "weapons", "weaponMaterials", "heavyMaterials", "lightMaterials", "foundMaterials" })
        foreach (var entry in rules.GetProperty(table).EnumerateObject())
            Need("Keyword", entry.Name);
    foreach (var list in new[] { "uniqueKeywords", "skipKeywords" })
        foreach (var entry in rules.GetProperty(list).EnumerateArray())
            Need("Keyword", entry.GetString()!);
    foreach (var entry in rules.GetProperty("enemies").EnumerateArray())
        Need("Keyword", entry.GetProperty("keyword").GetString()!);
    foreach (var list in new[] { "bossRefTypes", "bossChestRefTypes" })
        foreach (var entry in rules.GetProperty(list).EnumerateArray())
            Need("LocationReferenceType", entry.GetString()!);
    foreach (var entry in rules.GetProperty("sounds").EnumerateObject())
        Need("SoundDescriptor", entry.Value.GetString()!);
    // Named in the plugin's own code.
    foreach (var name in new[] { "ClothingCirclet", "ClothingRing", "ClothingNecklace", "VendorItemJewelry", "ArmorShield", "ArmorHelmet", "ClothingHead", "ArmorCuirass", "ClothingBody", "ArmorGauntlets",
                 "ClothingHands", "ArmorBoots", "ClothingFeet", "LocTypePlayerHouse", "CraftingSmithingForge", "CraftingSmithingSkyforge" })
        Need("Keyword", name);
    Need("SoundDescriptor", "ITMGenericUpSD");

    foreach (var problem in problems)
        Console.Error.WriteLine(problem);
    Console.WriteLine($"{checkedForms} forms and {checkedNames} names checked against {forms.Count} known ones, {problems.Count} problems");
    return problems.Count == 0 ? 0 : 1;
}
