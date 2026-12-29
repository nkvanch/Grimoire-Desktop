// Made by the phone app's scripts/build-stat-block-reader.mjs from src/content/monsters and src/content/pdf. Change it there.
if (!Array.prototype.flatMap) Object.defineProperty(Array.prototype, 'flatMap', { value: function (f) {
  const all = [];
  this.forEach((v, i) => { const part = f(v, i, this); if (Array.isArray(part)) part.forEach(p => all.push(p)); else all.push(part); });
  return all;
} });
var MonsterReader = (() => {
  var __defProp = Object.defineProperty;
  var __defProps = Object.defineProperties;
  var __getOwnPropDesc = Object.getOwnPropertyDescriptor;
  var __getOwnPropDescs = Object.getOwnPropertyDescriptors;
  var __getOwnPropNames = Object.getOwnPropertyNames;
  var __getOwnPropSymbols = Object.getOwnPropertySymbols;
  var __hasOwnProp = Object.prototype.hasOwnProperty;
  var __propIsEnum = Object.prototype.propertyIsEnumerable;
  var __defNormalProp = (obj, key, value) => key in obj ? __defProp(obj, key, { enumerable: true, configurable: true, writable: true, value }) : obj[key] = value;
  var __spreadValues = (a, b) => {
    for (var prop in b || (b = {}))
      if (__hasOwnProp.call(b, prop))
        __defNormalProp(a, prop, b[prop]);
    if (__getOwnPropSymbols)
      for (var prop of __getOwnPropSymbols(b)) {
        if (__propIsEnum.call(b, prop))
          __defNormalProp(a, prop, b[prop]);
      }
    return a;
  };
  var __spreadProps = (a, b) => __defProps(a, __getOwnPropDescs(b));
  var __objRest = (source, exclude) => {
    var target = {};
    for (var prop in source)
      if (__hasOwnProp.call(source, prop) && exclude.indexOf(prop) < 0)
        target[prop] = source[prop];
    if (source != null && __getOwnPropSymbols)
      for (var prop of __getOwnPropSymbols(source)) {
        if (exclude.indexOf(prop) < 0 && __propIsEnum.call(source, prop))
          target[prop] = source[prop];
      }
    return target;
  };
  var __export = (target, all2) => {
    for (var name in all2)
      __defProp(target, name, { get: all2[name], enumerable: true });
  };
  var __copyProps = (to, from, except, desc) => {
    if (from && typeof from === "object" || typeof from === "function") {
      for (let key of __getOwnPropNames(from))
        if (!__hasOwnProp.call(to, key) && key !== except)
          __defProp(to, key, { get: () => from[key], enumerable: !(desc = __getOwnPropDesc(from, key)) || desc.enumerable });
    }
    return to;
  };
  var __toCommonJS = (mod) => __copyProps(__defProp({}, "__esModule", { value: true }), mod);
  var __publicField = (obj, key, value) => __defNormalProp(obj, typeof key !== "symbol" ? key + "" : key, value);

  // <stdin>
  var stdin_exports = {};
  __export(stdin_exports, {
    bookText: () => bookText,
    importMonsters: () => importMonsters,
    openPdf: () => openPdf,
    traitFromText: () => traitFromText
  });

  // src/engine/types/primitives.ts
  var asRulesetId = (id) => id;

  // src/engine/abilityMath.ts
  var modifier = (score) => Math.floor((score - 10) / 2);
  var proficiencyBonus = (level) => Math.ceil(1 + level / 4);

  // src/engine/homebrewValidator.ts
  function validateFeature(f, path) {
    const errors = [];
    const warnings = [];
    if (!f || typeof f !== "object") {
      return { valid: false, errors: [`${path}: not an object`], warnings: [] };
    }
    const feat = f;
    if (!feat.id || typeof feat.id !== "string") errors.push(`${path}.id: required string`);
    if (!feat.name || typeof feat.name !== "string") errors.push(`${path}.name: required string`);
    if (!feat.source || typeof feat.source !== "object") errors.push(`${path}.source: required`);
    const VALID_SOURCE_KINDS = /* @__PURE__ */ new Set(["race", "class", "subclass", "background", "feat", "item", "spell", "condition", "campaign", "manual"]);
    if (feat.source && !VALID_SOURCE_KINDS.has(feat.source.kind)) {
      warnings.push(`${path}.source.kind: "${feat.source.kind}" is not a known kind`);
    }
    if (!Array.isArray(feat.effects)) errors.push(`${path}.effects: must be an array`);
    if (!Array.isArray(feat.actions)) warnings.push(`${path}.actions: missing (using [])`);
    if (!Array.isArray(feat.choices)) warnings.push(`${path}.choices: missing (using [])`);
    if (Array.isArray(feat.effects)) {
      const VALID_EFFECT_TYPES = /* @__PURE__ */ new Set([
        "stat_modifier",
        "grant_proficiency",
        "grant_resistance",
        "grant_immunity",
        "apply_condition",
        "grant_resource",
        "override_rule",
        "base_ac_formula",
        "suppress_condition_effects",
        "condition_immunity",
        "grant_spell",
        "grant_sense",
        "grant_movement",
        "ability_substitute"
      ]);
      for (const [i, e] of feat.effects.entries()) {
        if (!VALID_EFFECT_TYPES.has(e.type)) {
          warnings.push(`${path}.effects[${i}].type: "${e.type}" is not a known effect type`);
        }
      }
    }
    return { valid: errors.length === 0, errors, warnings };
  }
  function validateMonster(data) {
    const errors = [];
    const warnings = [];
    if (!data || typeof data !== "object") {
      return { valid: false, errors: ["Root: not an object"], warnings: [] };
    }
    const m = data;
    if (!m.id || typeof m.id !== "string") errors.push("id: required string");
    if (!m.name || typeof m.name !== "string") errors.push("name: required string");
    if (typeof m.cr !== "number" || m.cr < 0) errors.push("cr: must be a number, 0 or higher");
    if (!m.size || typeof m.size !== "string") errors.push("size: required string");
    if (!m.type || typeof m.type !== "string") errors.push("type: required string");
    if (!m.alignment || typeof m.alignment !== "string") errors.push("alignment: required string");
    const abilities = ["str", "dex", "con", "int", "wis", "cha"];
    if (!m.stats || typeof m.stats !== "object") {
      errors.push("stats: required object");
    } else {
      for (const a of abilities) {
        const v = m.stats[a];
        if (typeof v !== "number") errors.push(`stats.${a}: required number`);
        else if (v < 1 || v > 30) warnings.push(`stats.${a}: ${v} is outside the usual 1-30 range`);
      }
    }
    if (!m.hp || typeof m.hp.dice !== "string" || !m.hp.dice.trim()) errors.push("hp.dice: required string");
    else if (!/^\d+d\d+([+-]\d+)?$/.test(m.hp.dice.trim())) warnings.push(`hp.dice: "${m.hp.dice}" doesn't look like a dice expression (e.g. "2d6+2")`);
    if (!m.hp || typeof m.hp.average !== "number" || m.hp.average <= 0) errors.push("hp.average: must be a positive number");
    if (!m.ac || typeof m.ac.value !== "number" || m.ac.value <= 0) errors.push("ac.value: must be a positive number");
    if (typeof m.speed !== "number" || m.speed < 0) errors.push("speed: must be a number, 0 or higher");
    if (!Array.isArray(m.features)) warnings.push("features: missing (using [])");
    return { valid: errors.length === 0, errors, warnings };
  }

  // src/content/monsters/toolBlock.ts
  var isObject = (v) => typeof v === "object" && v !== null && !Array.isArray(v);
  var listOf = (v) => Array.isArray(v) ? v : v === void 0 || v === null || v === "" ? [] : [v];
  var at = (v, ...path) => path.reduce((o, key) => isObject(o) ? o[key] : void 0, v);
  var textOf = (v) => typeof v === "string" ? v.trim() : typeof v === "number" ? String(v) : "";
  var signed = (n) => n < 0 ? String(n) : `+${n}`;
  var ABILITY_NAMES = ["Strength", "Dexterity", "Constitution", "Intelligence", "Wisdom", "Charisma"];
  var rating = (cr) => {
    var _a;
    return (_a = { "0.125": "1/8", "0.25": "1/4", "0.5": "1/2" }[String(cr)]) != null ? _a : String(cr);
  };
  var MOVES = ["walk", "burrow", "climb", "fly", "swim"];
  function speedOf(v) {
    if (!isObject(v)) return Array.isArray(v) ? v.map(textOf).join(", ") : typeof v === "number" ? `${v} ft.` : textOf(v);
    return MOVES.filter((m) => m === "walk" || v[m]).map((m) => {
      const far = isObject(v[m]) ? at(v[m], "number") : v[m];
      const feet = `${parseInt(textOf(far), 10) || 0} ft.`;
      const hover = m === "fly" && (v.hover === true || v.canHover === true) ? " (hover)" : "";
      return `${m === "walk" ? "" : `${m} `}${feet}${hover}`;
    }).join(", ");
  }

  // src/content/monsters/foundryMonsters.ts
  var SIZES = { tiny: "Tiny", sm: "Small", med: "Medium", lg: "Large", huge: "Huge", grg: "Gargantuan" };
  var SKILLS = {
    acr: "Acrobatics",
    ani: "Animal Handling",
    arc: "Arcana",
    ath: "Athletics",
    dec: "Deception",
    his: "History",
    ins: "Insight",
    itm: "Intimidation",
    inv: "Investigation",
    med: "Medicine",
    nat: "Nature",
    prc: "Perception",
    prf: "Performance",
    per: "Persuasion",
    rel: "Religion",
    slt: "Sleight of Hand",
    ste: "Stealth",
    sur: "Survival"
  };
  var SHORT = ["str", "dex", "con", "int", "wis", "cha"];
  var SECTION = {
    action: "Actions",
    bonus: "Bonus Actions",
    reaction: "Reactions",
    legendary: "Legendary Actions",
    mythic: "Legendary Actions",
    lair: "Lair Actions"
  };
  var values = (v) => isObject(v) ? Object.keys(v).map((k) => v[k]) : listOf(v);
  function foundryBlock(actor) {
    var _a, _b, _c, _d;
    const s = isObject(actor.system) ? actor.system : actor.data;
    if (!isObject(at(s, "attributes")) || !isObject(at(s, "abilities")) || actor.type && actor.type !== "npc") return null;
    const scores = SHORT.map((a) => Number(at(s, "abilities", a, "value")) || 10);
    const mod = (ability) => {
      var _a2;
      return modifier((_a2 = scores[SHORT.indexOf(ability)]) != null ? _a2 : 10);
    };
    const cr = Number(at(s, "details", "cr")) || 0;
    const pb = proficiencyBonus(Math.max(1, cr));
    const newer = at(s, "source", "rules") === "2024";
    const items = listOf(actor.items).filter(isObject);
    const list = (key) => [...listOf(at(s, "traits", key, "value")).map(textOf), textOf(at(s, "traits", key, "custom"))].filter(Boolean).join(", ");
    const guarded = (key) => {
      const weapons = ["bludgeoning", "piercing", "slashing"];
      const all2 = listOf(at(s, "traits", key, "value")).map(textOf);
      if (!listOf(at(s, "traits", key, "bypasses")).length || !weapons.every((w) => all2.includes(w))) return list(key);
      return [...all2.filter((d) => !weapons.includes(d)), textOf(at(s, "traits", key, "custom"))].filter(Boolean).join(", ") + `; ${weapons.join(", ")} from nonmagical attacks`;
    };
    function armorClass() {
      var _a2, _b2, _c2, _d2;
      const ac = at(s, "attributes", "ac");
      const calc = textOf(at(ac, "calc"));
      if (calc !== "default" && textOf((_a2 = at(ac, "flat")) != null ? _a2 : at(ac, "value")))
        return `${textOf((_b2 = at(ac, "flat")) != null ? _b2 : at(ac, "value"))}${calc === "natural" ? " (natural armor)" : ""}`;
      const worn = items.filter(
        (i) => i.type === "equipment" && at(i, "system", "equipped") !== false && Number(at(i, "system", "armor", "value"))
      );
      const kind2 = (i) => {
        var _a3;
        return textOf((_a3 = at(i, "system", "type", "value")) != null ? _a3 : at(i, "system", "armor", "type"));
      };
      const shield = worn.find((i) => kind2(i) === "shield");
      const suit = worn.find((i) => ["light", "medium", "heavy"].includes(kind2(i)));
      const most = suit ? { light: 99, medium: 2, heavy: 0 }[kind2(suit)] : 99;
      const total = Number((_c2 = at(suit, "system", "armor", "value")) != null ? _c2 : 10) + Math.min(mod("dex"), most) + Number((_d2 = at(shield, "system", "armor", "value")) != null ? _d2 : 0);
      const names = [suit, shield].filter(isObject).map((i) => textOf(i.name).toLowerCase());
      return `${total}${names.length ? ` (${names.join(", ")})` : ""}`;
    }
    const bonusOf = (v, ability) => textOf(v).replace(/@abilities\.(\w+)\.mod/g, (_, a) => String(mod(a))).replace(/@mod/g, String(ability === "none" ? 0 : mod(ability))).replace(/@prof/g, String(pb)).split("+").reduce((sum, part) => sum + (Number(part) || 0), 0);
    const rolled = (n, die, more) => `${Math.max(1, Math.floor(n * (die + 1) / 2) + more)} (${n}d${die}${more ? ` ${more < 0 ? "-" : "+"} ${Math.abs(more)}` : ""})`;
    function damage(part, ability, own = 0) {
      var _a2;
      const more = own + bonusOf(at(part, "bonus"), ability);
      const [n, die] = [Number(at(part, "number")), Number(at(part, "denomination"))];
      const type = (_a2 = listOf(at(part, "types")).map(textOf)[0]) != null ? _a2 : "";
      const kind2 = newer ? type.charAt(0).toUpperCase() + type.slice(1) : type;
      if (n && die) return `${rolled(n, die, more)} ${kind2}`.trim();
      const custom = at(part, "custom", "enabled") === true ? textOf(at(part, "custom", "formula")) : "";
      return custom || more > 0 ? `${custom || more} ${kind2}`.trim() : "";
    }
    function entry(item) {
      var _a2, _b2, _c2, _d2;
      const own = (_a2 = item.system) != null ? _a2 : item.data;
      const acts = values(at(own, "activities")).filter(isObject);
      const attack = acts.find((a) => a.type === "attack");
      const save = acts.find((a) => a.type === "save");
      const range = at(own, "range");
      const props = at(own, "properties");
      const weapon = textOf(at(own, "type", "value")) || textOf(at(own, "weaponType"));
      const ranged = textOf(at(attack, "attack", "type", "value")) === "ranged" || /R$/.test(weapon);
      const nimble = weapon === "natural" || (Array.isArray(props) ? props.includes("fin") : at(props, "fin") === true);
      const usual = ranged || nimble && mod("dex") > mod("str") ? "dex" : "str";
      const ability = textOf(at(attack, "attack", "ability")) || usual;
      const ownMod = ability === "none" ? 0 : mod(ability);
      const extra = bonusOf(at(attack, "attack", "bonus"), ability) + (Number(at(own, "magicalBonus")) || 0);
      const toHit = at(attack, "attack", "flat") === true ? extra : ownMod + pb + extra;
      const saveAbility = (act) => {
        const by = textOf(at(act, "save", "dc", "calculation"));
        return by === "spellcasting" ? textOf(at(s, "attributes", "spellcasting")) || "int" : by || "str";
      };
      const hurts = (act) => {
        const hits = (act == null ? void 0 : act.type) === "attack";
        const base = hits && at(act, "damage", "includeBase") !== false ? [damage(at(own, "damage", "base"), ability, ownMod)] : [];
        const parts = listOf(at(act, "damage", "parts")).map((p) => damage(p, hits ? ability : saveAbility(act)));
        return [...base, ...parts].filter(Boolean).join(" damage plus ");
      };
      const far2 = textOf(at(range, "value")) && (ranged || at(range, "long")) ? `range ${textOf(at(range, "value"))}${at(range, "long") ? `/${textOf(at(range, "long"))}` : ""} ft.` : "";
      const reach = ranged && far2 ? "" : `reach ${textOf(at(range, "reach")) || "5"} ft.`;
      const how = `${[reach && "Melee", far2 && "Ranged"].filter(Boolean).join(" or ")}`;
      const where = [reach, far2].filter(Boolean).join(" or ");
      const spell = textOf(at(attack, "attack", "type", "classification")) === "spell" ? "Spell" : "Weapon";
      const attackLine = newer ? `${how} Attack Roll: ${signed(toHit)}, ${where}` : `${how} ${spell} Attack: ${signed(toHit)} to hit, ${where}, one target`;
      const meant = (given, otherwise) => {
        var _a3, _b3;
        const activity = at(at(own, "activities"), (_b3 = (_a3 = /activity=(\w+)/.exec(given)) == null ? void 0 : _a3[1]) != null ? _b3 : "");
        return isObject(activity) ? activity : otherwise;
      };
      const lookup = (given, shown = "") => {
        const act = meant(given, acts[0]);
        if (/@name/.test(given)) return textOf(actor.name).toLowerCase();
        if (/@item\.name/.test(given)) return textOf(item.name).toLowerCase();
        if (/duration/.test(given)) {
          const [n, unit] = [textOf(at(act, "duration", "value")), textOf(at(act, "duration", "units"))];
          return n && unit ? `${n} ${unit}${n === "1" ? "" : "s"}` : shown;
        }
        const size = textOf(at(act, "target", "template", "size"));
        if (/template\.size/.test(given)) return size || shown;
        if (/template/.test(given)) return size ? `${size}-foot ${textOf(at(act, "target", "template", "type"))}` : shown;
        if (/range/.test(given)) return textOf(at(act, "range", "value")) ? `${textOf(at(act, "range", "value"))} feet` : shown;
        return shown;
      };
      const text = textOf((_b2 = at(own, "description", "value")) != null ? _b2 : at(own, "description")).replace(
        /\[\[\/attack([^\]]*)\]\](?:\{[^}]*\})?/g,
        (_, given) => /extended/.test(given) ? attackLine : `${signed(toHit)}${newer ? "" : " to hit"}`
      ).replace(/\[\[\/(damage|heal)([^\]]*)\]\](?:\{[^}]*\})?/g, (_, does, given) => {
        var _a3, _b3, _c3;
        const dice = /(\d+)d(\d+)(?: ?\+ ?(\d+))?/.exec(given);
        const type = (_a3 = /\b(?:acid|bludgeoning|cold|fire|force|lightning|necrotic|piercing|poison|psychic|radiant|slashing|thunder)\b/.exec(
          given
        )) == null ? void 0 : _a3[0];
        if (dice) return `${rolled(Number(dice[1]), Number(dice[2]), Number((_b3 = dice[3]) != null ? _b3 : 0))}${type ? ` ${type}` : ""}`;
        if (does === "heal")
          return `${damage(
            at(
              meant(
                given,
                acts.find((a) => a.type === "heal")
              ),
              "healing"
            ),
            "none"
          ).replace(/ healing$/i, "")} hit points`;
        const act = meant(given, /extended/.test(given) ? attack != null ? attack : save : (_c3 = save != null ? save : attack) != null ? _c3 : acts[0]);
        return /extended/.test(given) ? `Hit: ${hurts(act)} damage` : hurts(act);
      }).replace(/\[\[\/save([^\]]*)\]\](?:\{[^}]*\})?( saving throw)?/g, (_, given, follows) => {
        var _a3, _b3, _c3, _d3;
        const act = meant(given, save);
        const rest = given.replace(/\w+=\S+/g, "");
        const short = (_a3 = SHORT.find((a) => new RegExp(`\\b${a}`, "i").test(rest))) != null ? _a3 : textOf(listOf(at(act, "save", "ability"))[0]) || "dex";
        const by = (_b3 = ABILITY_NAMES[SHORT.indexOf(short)]) != null ? _b3 : "Dexterity";
        const dc = (_d3 = (_c3 = /\d+/.exec(rest)) == null ? void 0 : _c3[0]) != null ? _d3 : textOf(at(act, "save", "dc", "formula")) || 8 + pb + mod(saveAbility(act));
        return newer && !follows ? `${by} Saving Throw: DC ${dc}` : `DC ${dc} ${by} saving throw`;
      }).replace(/\[\[lookup ([^\]]*)\]\](?:\{([^}]*)\})?/g, (_, given, shown) => lookup(given, shown)).replace(/(?:\[\[[^\]]*\]\]|@\w+\[[^\]]*\]|&(?:amp;)?Reference\[[^\]]*\])\{([^}]*)\}/gi, "$1").replace(/&(?:amp;)?Reference\[(?:\w+=)?([\w ]+?)(?: \w+=\w+)*\]/gi, "$1").replace(/\[\[[^\]]*\]\]|@\w+\[[^\]]*\]/g, "").replace(/<\/(?:p|li|h\d|tr|div)>|<br ?\/?>/g, " ").replace(/<[^>]*>/g, "").replace(/&nbsp;/g, " ").replace(/&(?:rsquo|lsquo|apos|#39);/g, "'").replace(/&(?:quot|ldquo|rdquo);/g, '"').replace(/&(?:ndash|mdash|minus);/g, "-").replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&amp;/g, "&").replace(/ +([.,])/g, "$1").replace(/\bft\.\./g, "ft.");
      const uses = at(own, "uses");
      const recovery = listOf(at(uses, "recovery"))[0];
      const max = textOf(at(uses, "max"));
      const from = textOf(at(recovery, "formula")) || "6";
      const often = at(recovery, "period") === "recharge" ? from === "6" ? "Recharge 6" : `Recharge ${from}-6` : max && at(recovery, "period") === "day" ? `${max}/Day` : "";
      const name = textOf(item.name).replace(/\.$/, "");
      const said = item.type === "weapon" && attack && !/Attack(?: Roll)?:/.test(text) ? `${attackLine}. Hit: ${hurts(attack)} damage. ${text}` : text;
      const kind2 = (_c2 = acts.map((a) => textOf(at(a, "activation", "type"))).find((k) => SECTION[k])) != null ? _c2 : textOf(at(own, "activation", "type"));
      return {
        section: (_d2 = SECTION[kind2]) != null ? _d2 : name === "Multiattack" || item.type === "weapon" ? "Actions" : name === "Legendary Actions" ? name : "",
        entry: { name: often && !name.includes("(") ? `${name} (${often})` : name === "Legendary Actions" ? "" : name, text: said }
      };
    }
    const read = items.filter((i) => i.type === "feat" || i.type === "weapon").map(entry);
    const spells = items.filter((i) => i.type === "spell").map((i) => textOf(i.name));
    if (spells.length) read.push({ section: "", entry: { name: "Spells", text: `${spells.join(", ")}.` } });
    const senses = at(s, "attributes", "senses");
    const far = ["darkvision", "blindsight", "tremorsense", "truesight"].filter((k) => {
      var _a2;
      return Number((_a2 = at(senses, k)) != null ? _a2 : at(senses, "ranges", k));
    }).map((k) => {
      var _a2;
      return `${k} ${textOf((_a2 = at(senses, k)) != null ? _a2 : at(senses, "ranges", k))} ft.`;
    });
    const skills = Object.keys(SKILLS).filter((k) => Number(at(s, "skills", k, "value")));
    const skill = (k) => {
      var _a2;
      return mod(textOf(at(s, "skills", k, "ability")) || "wis") + Math.floor(pb * Number((_a2 = at(s, "skills", k, "value")) != null ? _a2 : 0));
    };
    const perception = skill("prc") || mod("wis");
    const swarm = textOf(at(s, "details", "type", "swarm"));
    const creature = textOf((_a = at(s, "details", "type", "value")) != null ? _a : at(s, "details", "type")) || "humanoid";
    const kind = swarm ? `swarm of ${(_b = SIZES[swarm]) != null ? _b : "Tiny"} ${creature}s` : creature;
    const subtype = textOf(at(s, "details", "type", "subtype"));
    const legendary = textOf(at(s, "resources", "legact", "max"));
    if (Number(legendary) && !read.some((r) => r.section === "Legendary Actions" && !r.entry.name))
      read.unshift({ section: "Legendary Actions", entry: { name: "", text: `It can take ${legendary} legendary actions.` } });
    return {
      name: textOf(actor.name),
      head: `${(_c = SIZES[textOf(at(s, "traits", "size"))]) != null ? _c : "Medium"} ${kind}${subtype ? ` (${subtype.toLowerCase()})` : ""}, ${textOf(at(s, "details", "alignment")).toLowerCase() || "unaligned"}`,
      ac: armorClass(),
      hp: `${textOf((_d = at(s, "attributes", "hp", "max")) != null ? _d : at(s, "attributes", "hp", "value"))}${textOf(at(s, "attributes", "hp", "formula")) ? ` (${textOf(at(s, "attributes", "hp", "formula"))})` : ""}`,
      speed: speedOf(at(s, "attributes", "movement")),
      scores,
      lines: [
        [
          "Saving Throws",
          SHORT.filter((a) => Number(at(s, "abilities", a, "proficient"))).map((a) => `${ABILITY_NAMES[SHORT.indexOf(a)]} ${signed(mod(a) + pb)}`).join(", ")
        ],
        ["Skills", skills.map((k) => `${SKILLS[k]} ${signed(skill(k))}`).join(", ")],
        ["Damage Vulnerabilities", guarded("dv")],
        ["Damage Resistances", guarded("dr")],
        ["Damage Immunities", guarded("di")],
        ["Condition Immunities", list("ci")],
        ["Senses", [...far, `passive Perception ${10 + perception}`].join(", ")],
        ["Languages", list("languages")]
      ],
      cr: rating(cr),
      sections: ["", "Actions", "Bonus Actions", "Reactions", "Legendary Actions", "Lair Actions"].map((h) => [
        h,
        read.filter((r) => r.section === h).map((r) => r.entry)
      ])
    };
  }

  // src/content/monsters/jsonMonsters.ts
  var first = (o, ...keys) => keys.map((k) => o[k]).find((v) => v !== void 0 && v !== null && v !== "");
  var capital = (s) => s.charAt(0).toUpperCase() + s.slice(1);
  var label = (key) => key.replace(/[_-]/g, " ").split(" ").map((w) => w === "of" ? w : capital(w)).join(" ");
  var SIZES2 = { T: "Tiny", S: "Small", M: "Medium", L: "Large", H: "Huge", G: "Gargantuan" };
  var ALIGNMENTS = {
    L: "lawful",
    N: "neutral",
    C: "chaotic",
    G: "good",
    E: "evil",
    U: "unaligned",
    A: "any alignment"
  };
  var ATTACKS = { m: "Melee", r: "Ranged" };
  var TAGS = {
    // {@atk mw,rw}: a melee or ranged weapon attack; {@atkr m}: the same in the words of 2024
    atk: (v) => {
      const kinds2 = v.split(",").map((k) => k.trim());
      return `${[...new Set(kinds2.map((k) => {
        var _a;
        return (_a = ATTACKS[k[0]]) != null ? _a : "Melee";
      }))].join(" or ")} ${kinds2[0][1] === "s" ? "Spell" : "Weapon"} Attack:`;
    },
    atkr: (v) => `${v.split(",").map((k) => {
      var _a;
      return (_a = ATTACKS[k.trim()]) != null ? _a : "Melee";
    }).join(" or ")} Attack Roll:`,
    hit: (v) => /^[+-]/.test(v) ? v : `+${v}`,
    h: () => "Hit: ",
    hom: () => "Hit or Miss: ",
    dc: (v) => `DC ${v}`,
    recharge: (v) => v && v !== "6" ? `(Recharge ${v}-6)` : "(Recharge 6)",
    chance: (v) => `${v} percent`,
    actSave: (v) => {
      var _a;
      return `${(_a = ABILITY_NAMES.find((a) => a.toLowerCase().startsWith(v))) != null ? _a : v} Saving Throw:`;
    },
    actSaveFail: () => "Failure:",
    actSaveSuccess: () => "Success:",
    actSaveSuccessOrFail: () => "Failure or Success:",
    actTrigger: () => "Trigger:",
    actResponse: () => "Response:"
  };
  function untagged(text) {
    for (let before = ""; before !== text; ) {
      before = text;
      text = text.replace(/\{@(\w+)(?: ([^{}]*))?\}/g, (_, tag, value = "") => {
        const [name, , shown] = value.split("|");
        if (TAGS[tag]) return TAGS[tag](name);
        return shown || /^(?:dice|damage|scaledice)$/.test(tag) && value.split("|")[1] || name;
      });
    }
    return text;
  }
  function words(v) {
    if (typeof v === "string") return untagged(v);
    if (typeof v === "number") return String(v);
    if (Array.isArray(v)) return v.map(words).filter(Boolean).join(" ");
    if (!isObject(v)) return "";
    const name = textOf(v.name);
    const inside = words([v.entries, v.entry, v.items, v.rows].filter((part) => part !== void 0));
    return name ? `${untagged(name).replace(/[.:]?$/, ".")} ${inside}` : inside;
  }
  var EVERY = [
    ["will", "At will"],
    ["constant", "Constant"],
    ["ritual", "Rituals"]
  ];
  function spellcasting(v) {
    return listOf(v).filter(isObject).map((s) => {
      var _a;
      const lines = EVERY.filter(([key]) => s[key]).map(([key, said]) => `${said}: ${listOf(s[key]).map(words).join(", ")}`);
      const daily = isObject(s.daily) ? s.daily : {};
      for (const key of Object.keys(daily))
        lines.push(`${parseInt(key, 10)}/day${key.endsWith("e") ? " each" : ""}: ${listOf(daily[key]).map(words).join(", ")}`);
      const levels = isObject(s.spells) ? s.spells : {};
      for (const key of Object.keys(levels)) {
        const n = Number(key);
        const slots = textOf(at(levels[key], "slots"));
        const nth = (_a = ["Cantrips", "1st", "2nd", "3rd"][n]) != null ? _a : `${n}th`;
        lines.push(
          `${n ? `${nth} level (${slots || "no"} slots)` : "Cantrips (at will)"}: ${listOf(at(levels[key], "spells")).map(words).join(", ")}`
        );
      }
      return {
        name: untagged(textOf(s.name) || "Spellcasting"),
        text: [words(s.headerEntries), ...lines, words(s.footerEntries)].filter(Boolean).join(" ")
      };
    });
  }
  function usage(o) {
    var _a, _b;
    const said = textOf(o.Usage).replace(/^\(|\)$/g, "");
    if (said) return said;
    const limit = first(o, "usage", "usage_limits");
    const times2 = textOf((_b = (_a = at(limit, "times")) != null ? _a : at(limit, "param")) != null ? _b : at(limit, "min_value"));
    if (!times2) return "";
    return /recharge/i.test(textOf(at(limit, "type"))) ? times2 === "6" ? "Recharge 6" : `Recharge ${times2}-6` : `${times2}/Day`;
  }
  var entriesOf = (v) => listOf(v).filter(isObject).map((o) => {
    var _a;
    const name = untagged(textOf(first(o, "name", "Name"))).replace(/[.:]$/, "");
    const often = usage(o);
    return {
      name: often && !name.includes("(") ? `${name} (${often})` : name,
      text: words((_a = first(o, "desc", "Content", "entries")) != null ? _a : "")
    };
  });
  function kinds(v) {
    const plain = [];
    const groups = [];
    for (const part of listOf(v)) {
      if (!isObject(part)) plain.push(textOf(part).toLowerCase());
      else if (part.special) groups.push(words(part.special));
      else if (part.name) plain.push(textOf(part.name).toLowerCase());
      else {
        const inner = first(part, "resist", "immune", "vulnerable", "conditionImmune");
        groups.push([textOf(part.preNote), kinds(inner), textOf(part.note)].filter(Boolean).join(" "));
      }
    }
    return [plain.filter(Boolean).join(", "), ...groups].filter(Boolean).join("; ");
  }
  function armor(o) {
    const v = first(o, "armor_class", "ac", "AC");
    const main = Array.isArray(v) ? v[0] : v;
    if (!isObject(main))
      return [textOf(main), first(o, "armor_desc", "armor_detail") ? `(${textOf(first(o, "armor_desc", "armor_detail"))})` : ""].join(" ").trim();
    const value = textOf(first(main, "value", "ac", "Value", "special"));
    const from = listOf(main.from).map(words).join(", ") || textOf(main.Notes).replace(/^\(|\)$/g, "") || (main.type === "natural" ? "natural armor" : textOf(main.type));
    return from && from !== "dex" ? `${value} (${from})` : value;
  }
  function hitPoints(o) {
    const v = first(o, "hit_points", "hp", "HP");
    if (!isObject(v)) {
      const dice2 = textOf(first(o, "hit_points_roll", "hit_dice"));
      return dice2 ? `${textOf(v)} (${dice2})` : textOf(v);
    }
    const dice = textOf(first(v, "formula", "Notes")).replace(/^\(|\)$/g, "");
    return `${textOf(first(v, "average", "Value", "special"))}${dice ? ` (${dice})` : ""}`;
  }
  function bonuses(v, own) {
    const pairs = isObject(v) ? Object.keys(v).map((key) => [key, v[key]]) : listOf(v).map((p) => {
      var _a, _b;
      return [textOf((_a = at(p, "Name")) != null ? _a : at(p, "proficiency", "name")), (_b = at(p, "Modifier")) != null ? _b : at(p, "value")];
    });
    return pairs.filter(([name, value]) => name && textOf(value) && !isNaN(Number(value)) && (!own || own.test(name))).map(([name, value]) => `${label(own ? name.replace(own, "").toLowerCase() : name)} ${signed(Number(value))}`).join(", ");
  }
  function sensesOf(o) {
    var _a;
    const v = first(o, "senses", "Senses");
    const said = isObject(v) ? Object.keys(v).filter((k) => k !== "passive_perception").map((k) => `${k} ${textOf(v[k])}`) : listOf(v).map(words);
    for (const sense of ["darkvision", "blindsight", "tremorsense", "truesight"])
      if (o[`${sense}_range`]) said.push(`${sense} ${textOf(o[`${sense}_range`])} ft.`);
    const passive = textOf((_a = at(v, "passive_perception")) != null ? _a : first(o, "passive_perception", "passive"));
    if (passive && !/passive/i.test(said.join())) said.push(`passive Perception ${passive}`);
    return said.join(", ");
  }
  function headOf(o) {
    var _a;
    const whole = textOf(o.Type);
    if (whole) return new RegExp(`^(?:${Object.values(SIZES2).join("|")})\\b`).test(whole) ? whole : `Medium ${whole}`;
    const size = listOf(isObject(o.size) ? o.size.name : o.size).map(textOf).map((s) => {
      var _a2;
      return (_a2 = SIZES2[s]) != null ? _a2 : capital(s.toLowerCase());
    }).join(" or ") || "Medium";
    let type = textOf(isObject(o.type) ? (_a = o.type.name) != null ? _a : o.type.type : o.type).toLowerCase();
    if (!type)
      type = listOf(at(o.type, "type", "choose")).map(textOf).join(" or ") || "humanoid";
    const swarm = SIZES2[textOf(at(o.type, "swarmSize"))];
    if (swarm) type = `swarm of ${swarm} ${type}s`;
    const tags = [
      textOf(o.subtype),
      ...listOf(at(o.type, "tags")).map((t) => isObject(t) ? `${textOf(t.prefix)} ${textOf(t.tag)}`.trim() : textOf(t))
    ].filter(Boolean);
    const codes = listOf(o.alignment);
    const letters = codes.length <= 2 && codes.every((c) => ALIGNMENTS[textOf(c)]);
    const alignment = !Array.isArray(o.alignment) ? textOf(o.alignment) : letters ? codes.map((c) => ALIGNMENTS[textOf(c)]).join(" ") : "any alignment";
    return `${size} ${type}${tags.length ? ` (${tags.join(", ")})` : ""}, ${alignment || "unaligned"}`;
  }
  function blockOf(o) {
    const scores = isObject(o.Abilities) ? o.Abilities : isObject(o.ability_scores) ? o.ability_scores : o;
    const guards = isObject(o.resistances_and_immunities) ? o.resistances_and_immunities : o;
    const skill = /^Skill: /;
    const save = /^Saving Throw: /;
    const kept = ABILITY_NAMES.filter((a) => o[`${a.toLowerCase()}_save`]).map((a) => `${a} ${signed(Number(o[`${a.toLowerCase()}_save`]))}`);
    const languages = first(o, "languages", "Languages");
    const cr = first(o, "challenge_rating", "cr", "Challenge");
    const actions = listOf(first(o, "actions", "action", "Actions")).filter(isObject);
    const of = (kind) => actions.filter((a) => kind.test(textOf(a.action_type)));
    const casting = listOf(o.spellcasting).filter(isObject);
    const casts = (where) => spellcasting(casting.filter((s) => (textOf(s.displayAs) || "trait") === where));
    const legend = textOf(o.legendary_desc) || words(o.legendaryHeader);
    return {
      name: textOf(first(o, "name", "Name")),
      head: headOf(o),
      ac: armor(o),
      hp: hitPoints(o),
      speed: speedOf(first(o, "speed", "Speed")),
      scores: ABILITY_NAMES.map((a) => {
        var _a;
        return Number((_a = first(scores, a.toLowerCase(), a.slice(0, 3).toLowerCase(), a.slice(0, 3))) != null ? _a : 10) || 0;
      }),
      lines: [
        ["Saving Throws", kept.join(", ") || bonuses(first(o, "saving_throws", "save", "Saves")) || bonuses(o.proficiencies, save)],
        ["Skills", bonuses(first(o, "skills", "skill_bonuses", "skill", "Skills")) || bonuses(o.proficiencies, skill)],
        [
          "Damage Vulnerabilities",
          kinds(first(guards, "damage_vulnerabilities_display", "damage_vulnerabilities", "vulnerable", "DamageVulnerabilities"))
        ],
        ["Damage Resistances", kinds(first(guards, "damage_resistances_display", "damage_resistances", "resist", "DamageResistances"))],
        ["Damage Immunities", kinds(first(guards, "damage_immunities_display", "damage_immunities", "immune", "DamageImmunities"))],
        [
          "Condition Immunities",
          kinds(first(guards, "condition_immunities_display", "condition_immunities", "conditionImmune", "ConditionImmunities"))
        ],
        ["Senses", sensesOf(o)],
        ["Languages", isObject(languages) ? textOf(languages.as_string) : listOf(languages).map(textOf).join(", ")]
      ],
      cr: textOf(isObject(cr) ? cr.cr : typeof cr === "number" ? rating(cr) : cr),
      sections: [
        ["", [...entriesOf(first(o, "special_abilities", "traits", "trait", "Traits")), ...casts("trait")]],
        ["Actions", [...entriesOf(actions.filter((a) => !/BONUS|REACTION|LEGENDARY|LAIR/.test(textOf(a.action_type)))), ...casts("action")]],
        ["Bonus Actions", [...entriesOf(first(o, "bonus_actions", "bonus", "BonusActions")), ...entriesOf(of(/BONUS/)), ...casts("bonus")]],
        ["Reactions", [...entriesOf(first(o, "reactions", "reaction", "Reactions")), ...entriesOf(of(/REACTION/)), ...casts("reaction")]],
        [
          "Legendary Actions",
          [
            ...legend ? [{ name: "", text: legend }] : [],
            ...entriesOf(first(o, "legendary_actions", "legendary", "LegendaryActions")),
            ...entriesOf(of(/LEGENDARY/)),
            ...casts("legendary")
          ]
        ]
      ]
    };
  }
  function printed(b) {
    const newer = b.sections.some(([, list]) => list.some((e) => /\bAttack Roll:|\bSaving Throw: DC\b/.test(e.text)));
    const [over, under] = b.cr.split("/").map(Number);
    const pb = proficiencyBonus(Math.max(1, over / (under || 1) || 1));
    const line = (text) => text.replace(/\*+/g, "").replace(/\s+/g, " ").trim();
    return [
      line(b.name),
      line(b.head),
      `Armor Class ${line(b.ac)}`,
      `Hit Points ${line(b.hp).replace(/(\d) ?([+-]) ?(\d)/g, "$1 $2 $3")}`,
      `Speed ${line(b.speed)}`,
      "STR DEX CON INT WIS CHA",
      b.scores.map((s) => `${s} (${signed(modifier(s))})`).join(" "),
      ...b.lines.filter(([, value]) => value).map(([key, value]) => `${key} ${line(value)}`),
      `Challenge ${b.cr}${newer ? ` (PB +${pb})` : ""}`,
      ...b.sections.flatMap(
        ([heading, list]) => list.length === 0 ? [] : [...heading ? [heading] : [], ...list.map((e) => e.name ? `***${line(e.name)}.*** ${line(e.text)}` : line(e.text))]
      )
    ].join("\n");
  }
  var NEEDED = [
    ["name", "Name"],
    ["armor_class", "ac", "AC"],
    ["hit_points", "hp", "HP"]
  ];
  var isMonster = (o) => NEEDED.every((keys) => first(o, ...keys) !== void 0);
  function ownRecord(o) {
    if (!isObject(o.stats) || !Array.isArray(o.features) || !validateMonster(o).valid) return null;
    if (!o.features.every((f, i) => validateFeature(f, `features[${i}]`).valid)) return null;
    const _a = o, { srd: _srd, provenance: _provenance } = _a, own = __objRest(_a, ["srd", "provenance"]);
    return __spreadValues({ savingThrows: [], skills: {}, senses: [], languages: [] }, own);
  }
  function monstersOfJson(text) {
    if (!/^\s*[[{]/.test(text)) return null;
    let root;
    try {
      root = JSON.parse(text);
    } catch (e) {
      return null;
    }
    const found = [];
    const look = (v, depth) => {
      var _a;
      if (Array.isArray(v)) v.forEach((part) => look(part, depth));
      if (!isObject(v)) return;
      const own2 = ownRecord(v);
      if (own2) return void found.push(own2);
      const block = (_a = foundryBlock(v)) != null ? _a : isMonster(v) ? blockOf(v) : null;
      if (block) found.push(printed(block));
      else if (depth < 5) Object.keys(v).forEach((key) => look(v[key], depth + 1));
    };
    const own = at(root, "homebrew");
    if (isObject(own)) listOf(own.monsters).forEach((m) => isObject(m) && look(m, 5));
    else look(root, 0);
    return found;
  }

  // src/content/monsters/statBlockActions.ts
  var SIZE = "(?:Tiny|Small|Medium|Large|Huge|Gargantuan)";
  var DAMAGE = "(?:Acid|Bludgeoning|Cold|Fire|Force|Lightning|Necrotic|Piercing|Poison|Psychic|Radiant|Slashing|Thunder)";
  var CONDITION = "(?:Blinded|Charmed|Deafened|Exhaustion|Frightened|Grappled|Incapacitated|Invisible|Paralyzed|Petrified|Poisoned|Prone|Restrained|Stunned|Unconscious)";
  var SAVE = "(Strength|Dexterity|Constitution|Intelligence|Wisdom|Charisma)";
  function all(pattern, text) {
    const found = [];
    const own = new RegExp(pattern.source, pattern.flags);
    for (let m = own.exec(text); m; m = own.exec(text)) found.push(m);
    return found;
  }
  var sentences = (text) => text.replace(/([.!?]) (?=[A-Z])/g, "$1\0").split("\0");
  var lower = (list, of) => all(new RegExp(`\\b${of}\\b`, "g"), list).map((m) => m[0].toLowerCase());
  var RESULT = new RegExp(
    `(\\bor |\u2014or )?(an extra )?(\\d+)(?: \\((\\d+d\\d+(?: [+-] \\d+)?)\\))? (${DAMAGE}) damage(?!(?: plus [^.,]*)? (?:at the (?:start|end) of|if ))`,
    "g"
  );
  var GIVES = new RegExp(`\\bha(?:s|ve) the ((?:${CONDITION}(?:, and |, | and )?)+) conditions?((?:(?! ha(?:s|ve) the )[^.])*)`, "g");
  var ALWAYS = new RegExp(
    `^(?:\\d|The target\\b|It otherwise takes|If the target is an? (?:creature|${SIZE} or smaller creature), |Until the (?:grapple|curse) ends, the target has|(?:A swallowed creature|An engulfed target)\\b|While (?:swallowed|in the \\w+|the \\w+ is attached), )`
  );
  function results(text, half) {
    var _a, _b, _c;
    const found = [];
    const has = (condition) => found.some((e) => e.type === "apply_condition" && e.conditionId === condition);
    const ends = (_a = /After (\d+) (minute|hour)s?, it succeeds automatically/.exec(text)) != null ? _a : /is cursed for (\d+) (minute|hour)/.exec(text);
    for (const sentence of sentences(text)) {
      const during = new RegExp(`^While (${CONDITION}), the target (?:also )?has`).exec(sentence);
      if (!ALWAYS.test(sentence) && !(during && has(during[1].toLowerCase()))) continue;
      for (const m of all(RESULT, sentence)) {
        if (m[1] || m[2]) continue;
        found.push(__spreadValues({
          type: "damage",
          dice: ((_b = m[4]) != null ? _b : m[3]).replace(/ /g, ""),
          damageType: m[5].toLowerCase()
        }, half ? { saveOnSuccess: "half" } : {}));
      }
      for (const m of all(GIVES, sentence)) {
        const time = (_c = /^[^.]*?\bfor (\d+) (round|minute|hour)/.exec(m[2])) != null ? _c : ends;
        const duration = time ? { unit: `${time[2]}s`, remaining: Number(time[1]) } : /until the (?:end|start) of/.test(m[2]) ? { unit: "rounds", remaining: 1 } : { unit: "permanent", remaining: 0 };
        for (const c of lower(m[1], CONDITION)) if (!has(c)) found.push({ type: "apply_condition", conditionId: c, duration });
      }
    }
    return found;
  }
  function read2024(actionType, text) {
    const attack = /Attack Roll: [+-]\d+(?: \([^)]*\))?, (?:reach (\d+) (?:ft\.|feet))?(?: or )?(?:range ([\d/]+) (?:ft\.|feet))?/.exec(text);
    const save = new RegExp(`${SAVE} Saving Throw: DC (\\d+)([^.]*)`).exec(text);
    const who = save ? save[3] : text;
    const shape = /(\d+)-foot(?:-long, \d+-foot-wide|-radius)? (Cone|Line|Cube|Sphere|Emanation|Cylinder)/.exec(who), within = /within (\d+) (?:feet|ft\.)/.exec(who);
    const from = shape && !/centered on a point/.test(who) ? `${shape[1]} feet ${shape[2].toLowerCase()}` : within ? `${within[1]} feet` : null;
    const parts = text.split(
      /\b((?:First |Second |Third |Subsequent )?Failures?(?: by \d+ or More| or Success)?|Success|Hit|Trigger|Response): /
    );
    const under = (labels) => parts.filter((_, i) => i > 0 && i % 2 === 0 && labels.includes(parts[i - 1]));
    const effects = (labels, half) => under(labels).reduce((list, t) => list.concat(results(t, half)), []);
    return {
      activation: {
        actionType,
        resourceCost: null,
        range: attack ? [attack[1], attack[2]].filter(Boolean).map((r) => `${r} feet`).join(" or ") : from,
        target: attack ? "single" : shape || /\b(?:each|any|all) /i.test(who) ? "area" : /\bone |\bthe target\b|\ba creature\b/.test(who) ? "single" : "self",
        requiresSave: save ? { ability: save[1].slice(0, 3).toLowerCase(), dc: Number(save[2]) } : null
      },
      abilityEffects: [...effects(["Hit"], false), ...effects(["Failure", "First Failure"], /\bSuccess: Half damage/.test(text))]
    };
  }
  var DAMAGE_WORD = DAMAGE.toLowerCase();
  var CONDITION_WORD = CONDITION.toLowerCase();
  var HIT = new RegExp(
    `(\\bor |, |extra )?(\\d+) \\((\\d+d\\d+(?: ?[+-] ?\\d+)?)\\) (?:magical )?(${DAMAGE_WORD})(?: or ${DAMAGE_WORD})? damage( (?:if|when) (?:it is )?(?:used|wielded)| at the (?:start|end) of| (?:for )?every| with \\w+)?`,
    "g"
  );
  var SUFFERS = new RegExp(
    `(?:\\bor (?:be |become |becomes |fall |falls )?|\\b(?:is|are|be|becomes?) |\\band (?:knocked |falls? )|\\) and )(?:(?!${CONDITION_WORD})\\w+ and )?(?:also |instead |knocked |magically |fall )*((?:${CONDITION_WORD}(?:, and |, | and )?)+)(?! creature)(?=([^.]*))`,
    "g"
  );
  var LATER = /^At the (?:start|end) of|^If the [^.]* takes \d+ damage or more on a single turn/;
  var SOMETIMES = /fails? (?:the saving throw |its saving throw |the save )?by \d+ or more|to 0 hit points|has advantage (?:against the target|on the attack roll)|\b(?:ends|lasts|until|unless|if)\b[^.]* is incapacitated|^If the [^.]*grappled by the|^(?:On a|If the) success|successful saving throw|\bimmune\b|^A (?:target|creature) (?:is immune|can repeat)/;
  function conditions2014(certain) {
    var _a;
    const found = [];
    let last = null;
    for (const sentence of certain) {
      const goesOn = /^(?:Until this|While)\b|while \w+ in this way/.test(sentence);
      for (const m of all(SUFFERS, sentence)) {
        const time = (_a = /for (?:up to )?(\d+) (round|minute|hour)/.exec(m[2])) != null ? _a : /\(?\b(1) (minute|hour|round)\b/.exec(m[2]);
        const duration = time ? { unit: `${time[2]}s`, remaining: Number(time[1]) } : goesOn && last ? last : /until the (?:end|start) of/.test(m[2]) ? { unit: "rounds", remaining: 1 } : { unit: "permanent", remaining: 0 };
        last = duration;
        for (const c of lower(m[1], CONDITION_WORD)) {
          if (c === "exhaustion" || c === "invisible" || found.some((f) => f.conditionId === c)) continue;
          if (c === "grappled" && !/grappled \(escape DC \d+\)/.test(sentence)) continue;
          found.push({ type: "apply_condition", conditionId: c, duration });
        }
      }
    }
    return found;
  }
  function read2014(actionType, printed2) {
    var _a, _b;
    const choice = /following breath weapons\.\n([^\n]*)/.exec(printed2);
    const once = (choice ? choice[1] : printed2).replace(
      /\((\d+d\d+ ?\+ ?\d+) plus (\d+d\d+)\) (\w+) damage/g,
      "($1) $3 damage plus 1 ($2) $3 damage"
    );
    const saves = new RegExp(`(with a successful )?DC (\\d+) ${SAVE}(?: or [A-Z][a-z]+)?(?: \\([A-Za-z]+\\))? sav`, "g");
    const second = all(saves, once)[1], kept = sentences(second ? once.slice(0, second.index).replace(/[^.]*$/, "") || once : once).filter((s) => !LATER.test(s)), text = kept.join(" ");
    const save = all(saves, text).filter((m) => !m[1])[0];
    const reach = /(?:reach|ranged?) (\d+(?:\/\d+)?) ?(?:ft\.|feet)/.exec(text), thrown = /reach \d+ (?:ft\.|feet) (?:or|and) range (\d+(?:\/\d+)?) (?:ft\.|feet)/.exec(text);
    const shape = /(\d+)-foot(?:-radius)?[- ](cone|line|cube|sphere|cylinder|radius)|(line|cone)(?: of \w+)? that is (\d+) feet/.exec(text), within = /within (\d+) (?:feet|ft\.)/.exec(text);
    const breath = !!shape && (!!shape[3] || shape[2] === "cone" || shape[2] === "line");
    const area = /[Ee]ach (?:other )?(?:\w+ )?(?:creature|target|enemy|humanoid)|[Ee]ach non|[Aa]ll other creatures|[Aa]ny creature|[Ee]very (?:creature|humanoid)|[Cc]reatures? in (?:that|the) area/.test(
      text
    );
    const single = /\bone (?:target|creature|humanoid|beast|willing)|the target|\ba (?:creature|target)|another creature/i.test(text);
    const attack = /^(?:Melee|Ranged)/.test(text);
    const activation = {
      actionType,
      resourceCost: null,
      range: reach ? `${reach[1]} feet${thrown ? ` or ${thrown[1]} feet` : ""}` : within && !breath ? `${within[1]} feet` : shape ? `${(_a = shape[1]) != null ? _a : shape[4]} feet ${(_b = shape[2]) != null ? _b : shape[3]}` : /\btouch(?:es)? /.test(text) ? "5 feet" : null,
      target: !attack && (area || shape && shape[2] !== "cube") ? "area" : single || reach ? "single" : "self",
      requiresSave: save ? { ability: save[3].slice(0, 3).toLowerCase(), dc: Number(save[2]) } : null
    };
    if (/\b1\. [A-Z][\s\S]*\b2\. [A-Z]/.test(printed2)) return { activation: __spreadProps(__spreadValues({}, activation), { requiresSave: null }), abilityEffects: [] };
    const found = [];
    const flat = new RegExp(`Hit: (\\d+) (${DAMAGE_WORD}) damage`).exec(text), heal = /target (?:magically )?regains \d+ \((\d+d\d+(?: ?[+-] ?\d+)?)\) hit points/.exec(text);
    if (flat) found.push({ type: "damage", dice: flat[1], damageType: flat[2] });
    const half = !!save && /half as much|half the (?:\w+ )?damage|half damage/.test(once);
    for (const m of all(HIT, text)) {
      if (m[1] || m[5]) continue;
      found.push(__spreadValues({
        type: "damage",
        dice: m[3].replace(/ /g, ""),
        damageType: m[4]
      }, half && m.index > save.index ? { saveOnSuccess: "half" } : {}));
    }
    if (heal) found.push({ type: "heal", dice: heal[1].replace(/ /g, "") });
    const after = attack ? sentences(text.slice(Math.max(0, text.indexOf("Hit: ")))) : kept;
    return {
      activation,
      abilityEffects: [
        ...found,
        ...conditions2014(after.filter((s, i) => {
          var _a2;
          return !SOMETIMES.test(s) && !(/^While swallowed/.test(s) && SOMETIMES.test((_a2 = after[i - 1]) != null ? _a2 : ""));
        }))
      ]
    };
  }
  function readAction(actionType, text, edition) {
    const newer = edition ? edition === "5.5e" : /Attack Roll: |Saving Throw: DC|\bTrigger: /.test(text);
    return newer ? read2024(actionType, text) : read2014(actionType, text);
  }

  // src/content/monsters/statBlock.ts
  var ABILITIES = ["str", "dex", "con", "int", "wis", "cha"];
  var ACTION_OF = {
    Traits: null,
    Actions: "action",
    "Bonus Actions": "bonus_action",
    Reactions: "reaction",
    "Legendary Actions": "free",
    "Mythic Actions": "free",
    "Lair Actions": null
  };
  var SECTIONS = Object.keys(ACTION_OF);
  var sectionOf = (line) => SECTIONS.find((s) => s.toLowerCase().replace(" ", "") === line.replace(/[ :.]/g, "").toLowerCase());
  var slug = (text) => text.toLowerCase().replace(/'/g, "").replace(/[^a-z0-9]+/g, "_").replace(/^_|_$/g, "");
  var words2 = (list, of) => all(new RegExp(`\\b${of}\\b`, "gi"), list).map((m) => m[0].toLowerCase());
  var outside = (list, separators) => list.split(new RegExp(`[${separators}] (?![^(]*\\))`)).map((s) => s.trim()).filter(Boolean);
  function plainLine(line) {
    const bare = line.replace(/^[>\s]+/, "").replace(/^#+\s*/, "").replace(/^[-*•]\s+(?=\*\*)/, "").replace(/\|/g, " ");
    if (/^[\s:_-]*$/.test(bare)) return "";
    const name = /^(?:\*\*\*|\*\*_|_\*\*|\*\*|__)([^*_]+[.:])(?:\*\*\*|_\*\*|\*\*_|\*\*|__)(.*)$/.exec(bare.trim());
    const strip = (t) => t.replace(/\*+/g, "").replace(/(^|\W)_+(?=\S)/g, "$1").replace(/(\S)_+(?=\W|$)/g, "$1");
    const text = name ? `***${strip(name[1]).replace(/:$/, ".")}*** ${strip(name[2])}` : strip(bare);
    return text.replace(/\s+/g, " ").trim();
  }
  var HEADING = new RegExp(
    `^(${["LEGENDARY ACTIONS", "BONUS ACTIONS", "REACTIONS", "ACTIONS"].map((h) => h.replace(/\B/g, " ?")).join("|")}|(?:Legendary |Bonus )?Actions|Reactions) ([A-Z][^.]*[a-z)]\\. .*)$`
  );
  function printedLines(text) {
    return text.replace(/\t\r(?!\n)/g, " ").replace(/\r\n?/g, "\n").replace(/[\f\u2028\u2029]/g, "\n").replace(/[\u00AD\u200B-\u200D\u2060\uFEFF]/g, "").replace(/[\u2010-\u2013\u2212]/g, "-").replace(/[\u2018\u2019]/g, "'").replace(/[\u201C\u201D]/g, '"').replace(/\uFB01/g, "fi").replace(/\uFB02/g, "fl").replace(/\uFB00/g, "ff").replace(/([-—])(?=Challenge\b)/g, "$1 ").split("\n").map((l) => plainLine(l).replace(HEADING, "$1\n$2")).join("\n").split("\n").filter((l) => l && !/^\d+$/.test(l));
  }
  var joinLines = (list) => list.reduce((t, l) => {
    const end = t.slice(-2);
    if (/[a-z]-/.test(end) && /^[a-z]/.test(l) && !/^(?:foot|wide|long|high|radius|level|day)\b/.test(l)) return t.slice(0, -1) + l;
    return !t || /\w-/.test(end) ? t + l : `${t} ${l}`;
  }, "");
  var HEAD = new RegExp(`^(${SIZE})( (?:or|/) ${SIZE})? ([a-zA-Z][^,(]*(?:\\([^)]*\\))?),? ?(.*)$`);
  var isArmor = (line) => /^(?:Armor Class|AC)\b:? ?\d*/i.test(line);
  var title = (line) => {
    const name = line.replace(/\*+/g, "").replace(/[.:]$/, "").trim();
    return name === name.toUpperCase() ? name.toLowerCase().replace(/(^|[\s(-])([a-z])/g, (_, before, c) => before + c.toUpperCase()) : name;
  };
  function findStatBlocks(lines) {
    const starts = lines.map((_, i) => i).filter((i) => HEAD.test(lines[i]) && lines.slice(i + 1, i + 4).some(isArmor));
    return starts.map((start, k) => {
      const next = starts[k + 1], body = lines.slice(start, next ? next - 1 : lines.length);
      const before = body[body.length - 2], last = body[body.length - 1];
      if (next && /^[A-Z][A-Za-z' -]*$/.test(last) && (/[.)]$/.test(before) || lines[next - 1].includes(last.replace(/s$/, "")))) body.pop();
      return { name: start > 0 ? title(lines[start - 1]) : "", lines: body };
    });
  }
  var LABELS = {
    "Armor Class": "ac",
    AC: "ac",
    "Hit Points": "hp",
    HP: "hp",
    Speed: "speed",
    Initiative: "initiative",
    "Saving Throws": "saves",
    Skills: "skills",
    "Damage Resistance": "resistances",
    "Damage Vulnerabilities": "vulnerabilities",
    Vulnerabilities: "vulnerabilities",
    "Damage Resistances": "resistances",
    Resistances: "resistances",
    "Damage Immunities": "immunities",
    "Condition Immunities": "conditions",
    Immunities: "immunities",
    Gear: "gear",
    Senses: "senses",
    Languages: "languages",
    "Proficiency Bonus": "pb",
    "Challenge Rating": "cr",
    Challenge: "cr",
    CR: "cr"
  };
  var LABEL = new RegExp(
    `(?:^| )(${Object.keys(LABELS).sort((a, b) => b.length - a.length).join("|")}):?(?= )`,
    "g"
  );
  var CHALLENGE = /(?:^| )(?:Challenge(?: Rating)?|CR):? ?(?:\d|[½¼⅛]|-|—)/;
  function topEnd(lines) {
    const heading = lines.findIndex((l) => !!sectionOf(l)), cr = lines.findIndex((l) => CHALLENGE.test(l));
    if (cr < 0 || heading >= 0 && heading < cr) return heading >= 0 ? heading : lines.length;
    let end = cr + 1;
    const open = () => {
      const t = lines.slice(cr, end).join(" ");
      return t.split("(").length > t.split(")").length;
    };
    while (end < lines.length && (open() || /^(?:Proficiency Bonus|PB|\([\d,]+ XP)\b|^(?:STR|DEX|CON|INT|WIS|CHA)[ \d()+-]*$/.test(lines[end])))
      end++;
    return end;
  }
  function topValues(text) {
    var _a;
    const found = all(LABEL, text), top = {};
    found.forEach((m, i) => {
      var _a2, _b;
      const key = LABELS[m[1]];
      if (!(key in top)) top[key] = text.slice(m.index + m[0].length, (_b = (_a2 = found[i + 1]) == null ? void 0 : _a2.index) != null ? _b : text.length).trim();
    });
    const table = /(?:^| )(?:MOD|STR)\b.*$/i.exec((_a = top.speed) != null ? _a : "");
    if (table) {
      top.abilities = table[0].trim();
      top.speed = top.speed.slice(0, table.index).trim();
    }
    return top;
  }
  function abilityRow(text) {
    const number = (t) => t === void 0 ? null : Number(t);
    const row = text.replace(/\b(Str|Dex|Con|Int|Wis|Cha)(\d)/gi, "$1 $2").replace(/([+-]) (\d)/g, "$1$2");
    const each = all(/\b(?:Str|Dex|Con|Int|Wis|Cha)[a-z]* (\d+)(?: \(?([+-]?\d+)\)?)?(?: ([+-]?\d+)(?! ?\())?/gi, row);
    if (each.length === 6) return each.map((m) => ({ score: Number(m[1]), mod: number(m[2]), save: number(m[3]) }));
    return all(/(\d+) ?(?:\(([+-]?\d+)\))?/g, row).slice(0, 6).map((m) => ({ score: Number(m[1]), mod: number(m[2]), save: null }));
  }
  var FRACTIONS = { "\xBD": 0.5, "\xBC": 0.25, "\u215B": 0.125 };
  function challenge(text) {
    var _a, _b;
    const m = /^(\d+)(?:\/(\d+))?/.exec(text);
    return m ? Number(m[1]) / Number((_a = m[2]) != null ? _a : 1) : (_b = FRACTIONS[text[0]]) != null ? _b : null;
  }
  var CAPITAL = "(?:[A-Z][\\w'/-]*|\\d[\\w-]*)";
  var SMALL = "(?:of|the|and|in|to|or|from|with|a|for|on|by|at|as)";
  var NAME = new RegExp(`^((?:\\+\\d )?${CAPITAL}(?:,? (?:${CAPITAL}|${SMALL}))*(?: \\([^)]*\\))?)\\. (.+)$`);
  var ATTACK_NAME = /^([A-Z][\w' -]{2,40})\. ((?:Melee|Ranged) .+)$/;
  var SENTENCE = /^(?:Success|Failure|Hit|Trigger|Response|First|Second|The|If|Each|While|DC|Until|Whenever|When|It|A|An|This|In|On|At)\b(?! \w+ing\.)|^(?:Strength|Dexterity|Constitution|Intelligence|Wisdom|Charisma)(?:$| \()/;
  var PART = /^(?:Running Water|Harmed by Running Water|Stake to the Heart|Sunlight|Sunlight Hypersensitivity|(?:First|Second|Third) Roar|\d-\d)$/;
  var SPELLS = "(?:At [Ww]ill|\\d\\/[Dd]ay(?: [Ee]ach)?|Cantrips? \\([^)]*\\)|\\d(?:st|nd|rd|th)(?:-\\d(?:st|nd|rd|th))? level \\([^)]*\\)|1st-\\dth level \\([^)]*\\))";
  var CLOSED = new RegExp(`(?:[.)!?]"?|(?:^| )${SPELLS}: [^.]*)$`);
  var LIST_FOLLOWS = /\b(?:following|these) (?:additional )?(?:breath weapons|flaws|weaknesses|traits|magical effects)(?: at random)?[.:]$/;
  var OWN_LINE = new RegExp(
    ` (?=${SPELLS}: |(?:Forbiddance|Running Water|Harmed by Running Water|Stake to the Heart|Sunlight(?: Hypersensitivity)?|First Roar|Second Roar|Third Roar|[A-Z][a-z]+ Breath|\\d-\\d)\\. )`,
    "g"
  );
  var ENDING = 1e3;
  function entries(section) {
    const marked = section.some((l) => l.startsWith("***"));
    const list = [];
    section.forEach((line, i) => {
      var _a, _b, _c;
      const before = list[list.length - 1];
      const mark = /^\*\*\*(.+?)\.?\*\*\*\.? ?(.*)$/.exec(
        line.includes("***", 3) || !line.startsWith("***") ? line : `${line} ${(_a = section[i + 1]) != null ? _a : ""}`
      );
      if (mark) {
        const own = line.includes("***", 3);
        list.push({ name: mark[1], text: own ? `${mark[1]}. ${mark[2]}` : line.slice(3), open: false });
        return;
      }
      const text = line.replace(/\*\*\*/g, "");
      const m = marked ? null : (_c = (_b = NAME.exec(text)) != null ? _b : ATTACK_NAME.exec(text)) != null ? _c : /\. /.test(text) ? null : NAME.exec(joinLines(section.slice(i, i + 2)));
      const end = before ? before.text.slice(-ENDING) : "";
      if (before && !before.open && LIST_FOLLOWS.test(end)) before.open = true;
      if (m && !SENTENCE.test(m[1]) && !PART.test(m[1]) && (!before || (!before.open || / breath weapons[.:]/.test(before.text) && !/ Breath$/.test(m[1])) && CLOSED.test(end)))
        list.push({ name: m[1], text, open: false });
      else if (before) before.text = joinLines([before.text, text]);
      else list.push({ name: "", text, open: false });
    });
    return list.map(({ name, text }) => ({
      name,
      text: text.slice(name ? name.length + 2 : 0).replace(OWN_LINE, "\n").replace("Harmed by\nRunning", "Harmed by Running")
    }));
  }
  var effect = (type, target, operation, more = {}) => __spreadValues({
    type,
    target,
    operation,
    value: null,
    condition: null
  }, more);
  var NUMBER_WORDS = ["no", "one", "two", "three", "four", "five"];
  var always = (line) => outside(line, ";").filter((part) => !/nonmagical|\bonly\b|\bwhile\b|\bform\b|damage from|\bor\b/i.test(part)).join("; ");
  var traitAction = (text) => /^As a bonus action|\bcan use a bonus action to\b/.test(text) ? "bonus_action" : /^As an action\b/.test(text) ? "action" : /\bcan force [^.]*\bDC \d+/.test(text) ? "free" : null;
  function usesOther(features) {
    var _a, _b, _c;
    const base = (f) => f.name.replace(/ \(.*/, "").replace(/ (?:Attack|Swipe)$/, "");
    for (const f of features) {
      if (((_b = (_a = f.activation) == null ? void 0 : _a.resourceCost) == null ? void 0 : _b.resourceId) !== "legendary_actions" || ((_c = f.abilityEffects) == null ? void 0 : _c.length) || !/\b(?:makes one|makes a|uses)\b/.test(f.description))
        continue;
      const own = features.find((o) => o !== f && o.activation && !o.activation.resourceCost && base(o) === base(f));
      if (!own) continue;
      const { range, target, requiresSave } = own.activation;
      f.activation = __spreadProps(__spreadValues({}, f.activation), { range, target, requiresSave });
      f.abilityEffects = own.abilityEffects;
    }
  }
  function readStatBlock({ name, lines }, id) {
    var _a, _b, _c, _d, _e, _f, _g, _h, _i, _j, _k, _l, _m, _n, _o, _p, _q, _r, _s, _t, _u, _v, _w, _x, _y, _z, _A, _B, _C, _D, _E, _F, _G, _H;
    const doubts = [];
    const armor2 = Math.max(1, lines.findIndex(isArmor)), first2 = topEnd(lines);
    const [, size = "Medium", orSize, type = "humanoid", alignment] = (_a = HEAD.exec(joinLines(lines.slice(0, armor2)))) != null ? _a : [];
    const printedTop = joinLines(lines.slice(armor2, Math.max(first2, armor2))), top = topValues(printedTop);
    const missing = (what) => doubts.push(`${what} could not be read.`);
    const edition = top.initiative || /\bPB\b/.test((_b = top.cr) != null ? _b : "") ? "5.5e" : "5e";
    const cr = challenge((_c = top.cr) != null ? _c : ""), pb = proficiencyBonus(Math.max(1, cr != null ? cr : 1));
    if (cr === null) missing("The challenge rating");
    const printedPb = (_h = (_e = /\bPB \+(\d+)/.exec((_d = top.cr) != null ? _d : "")) == null ? void 0 : _e[1]) != null ? _h : (_g = /^\+(\d+)/.exec((_f = top.pb) != null ? _f : "")) == null ? void 0 : _g[1];
    if (cr !== null && printedPb && Number(printedPb) !== pb)
      doubts.push(`Challenge rating ${cr} goes with a proficiency bonus of +${pb}, the block says +${printedPb}.`);
    const table = abilityRow((_i = top.abilities) != null ? _i : "");
    const row = table.length === 6 ? table : abilityRow(all(/\d+ ?\([+-]?\d+\)/g, printedTop.slice(printedTop.search(/\bSTR\b/))).join(" "));
    if (row.length !== 6) missing("The ability scores");
    const stats = {}, savingThrows = [];
    ABILITIES.forEach((a, i) => {
      var _a2, _b2, _c2;
      const { score, mod, save } = (_a2 = row[i]) != null ? _a2 : { score: 10, mod: null, save: null };
      stats[a] = score;
      if (mod !== null && Math.abs(mod) !== Math.abs(modifier(score)))
        doubts.push(`${a.toUpperCase()} ${score} does not go with a modifier of ${mod}.`);
      const printed2 = (_c2 = new RegExp(`\\b${a}[a-z]* \\+?(-?\\d+)`, "i").exec((_b2 = top.saves) != null ? _b2 : "")) == null ? void 0 : _c2[1];
      if (printed2 !== void 0 || save === modifier(score) + pb) savingThrows.push(a);
      else if (save !== null && Math.abs(save) !== Math.abs(modifier(score)))
        doubts.push(`The ${a.toUpperCase()} save ${save} does not go with the rest.`);
      if (printed2 !== void 0 && Number(printed2) !== modifier(score) + pb)
        doubts.push(`The ${a.toUpperCase()} save +${printed2} is not ${modifier(score)} and the proficiency bonus of ${pb}.`);
    });
    const hp = /^(\d+)(?: ?\((\d+d\d+(?: ?[+-] ?\d+)?)\))?/.exec((_j = top.hp) != null ? _j : "");
    if (!hp) missing("The hit points");
    const average = Number((_k = hp == null ? void 0 : hp[1]) != null ? _k : 1), dice = ((_l = hp == null ? void 0 : hp[2]) != null ? _l : String(average)).replace(/ /g, ""), roll = /^(\d+)d(\d+)([+-]\d+)?$/.exec(dice);
    const expected = roll ? Math.max(1, Math.floor(Number(roll[1]) * (Number(roll[2]) + 1) / 2) + Number((_m = roll[3]) != null ? _m : 0)) : average;
    if (average !== expected) doubts.push(`${dice} averages ${expected} hit points, the block says ${average}.`);
    const ac = /^(\d+)(.*)$/.exec((_n = top.ac) != null ? _n : "");
    if (!ac) missing("The armor class");
    const worn = ((_o = ac == null ? void 0 : ac[2]) != null ? _o : "").trim(), source = (_q = (_p = /^\(([^()]*)\)$/.exec(worn)) == null ? void 0 : _p[1]) != null ? _q : worn.replace(/^, /, "");
    const skills = {};
    for (const s of outside((_r = top.skills) != null ? _r : "", ",")) {
      const m = /^([A-Za-z ]+?):? ([+-]) ?(\d+)/.exec(s);
      if (m) skills[slug(m[1])] = Number(m[2] + m[3]);
      else doubts.push(`The skill "${s}" could not be read.`);
    }
    const features = [], resources = [];
    const add = (label2, description, effects = [], more = {}) => {
      const own = `${id}_${slug(label2.replace(/ \(.*/, ""))}`, same = features.filter((f) => f.id === own || f.id.startsWith(`${own}__`)).length;
      features.push(__spreadValues({
        id: same ? `${own}__${same + 1}` : own,
        name: label2,
        description,
        source: { kind: "race", refId: id },
        level: null,
        effects,
        actions: [],
        choices: [],
        passive: !more.activation
      }, more));
      return features[features.length - 1];
    };
    const moves = all(/(Burrow|Climb|Fly|Swim) (\d+) ?(?:ft|feet)/gi, ((_s = top.speed) != null ? _s : "").replace(/\([^)]*\)/g, "")).map(
      (m) => effect("grant_movement", "movement", "add", {
        movementType: m[1].toLowerCase(),
        movementRange: Number(m[2])
      })
    );
    const walk = /(\d+) ?(?:ft|feet)/.exec(((_t = top.speed) != null ? _t : "").replace(/(?:Burrow|Climb|Fly|Swim) \d+ ?(?:ft|feet)/gi, ""));
    if (!walk && !moves.length) missing("The speed");
    if (orSize) add("Size", `${size}${orSize}.`);
    if (moves.length || /\(/.test((_u = top.speed) != null ? _u : "")) add("Movement", `Speed ${top.speed.replace(/\.$/, "")}.`, moves);
    const rolled = /^([+-]\d+)(?: \((\d+)\))?/.exec((_v = top.initiative) != null ? _v : "");
    if (rolled) {
      const bonus = Number(rolled[1]) - modifier(stats.dex), above = rolled[2] ? Number(rolled[2]) - 10 - Number(rolled[1]) : 0;
      if (above !== 0 && above !== 5) doubts.push(`Initiative ${rolled[0]} does not add up.`);
      if (bonus || above)
        add("Initiative", `Initiative ${rolled[0]}${above ? ", which counts Advantage on the roll" : ""}.`, [
          ...bonus ? [effect("stat_modifier", "initiative", "add", { value: bonus })] : [],
          ...above ? [effect("stat_modifier", "initiative", "advantage")] : []
        ]);
    }
    const immune = [top.immunities, top.conditions].filter(Boolean).join("; ");
    const said = [
      ["Vulnerabilities", top.vulnerabilities],
      ["Resistances", top.resistances],
      ["Immunities", immune]
    ].filter(([, line]) => line);
    if (said.length)
      add("Damage and conditions", said.map(([l, line]) => `${l}: ${line}.`).join(" "), [
        ...words2(always((_w = top.vulnerabilities) != null ? _w : ""), DAMAGE).map((d) => effect("grant_resistance", d, "vulnerability")),
        ...words2(always((_x = top.resistances) != null ? _x : ""), DAMAGE).map((d) => effect("grant_resistance", d, "resistance")),
        ...words2(always((_y = top.immunities) != null ? _y : ""), DAMAGE).map((d) => effect("grant_immunity", d, "immunity")),
        ...words2(always(immune), CONDITION).filter((c) => c !== "exhaustion").map((c) => effect("condition_immunity", c, "immunity"))
        // the app keeps exhaustion as a level, not as a condition
      ]);
    if (top.gear) add("Gear", `${top.gear}.`);
    let legendary = 0;
    for (let i = first2, section = "Traits"; i < lines.length; ) {
      if (sectionOf(lines[i])) section = sectionOf(lines[i++]);
      const end = lines.findIndex((l, k) => k >= i && !!sectionOf(l)), printed2 = entries(lines.slice(i, end < 0 ? lines.length : end));
      i = end < 0 ? lines.length : end;
      const taken = section === "Legendary Actions";
      if (taken) legendary = legendary || 3;
      for (const { name: label2, text } of printed2) {
        const actionType = ACTION_OF[section];
        if (!label2) {
          const number = /Uses: (\d+)|can take (\d+|\w+) legendary/.exec(text);
          if (taken && number) legendary = Number((_z = number[1]) != null ? _z : number[2]) || Math.max(1, NUMBER_WORDS.indexOf(number[2]));
          if (!taken && section !== "Lair Actions") doubts.push(`"${text.slice(0, 60)}" stands under ${section} without a name.`);
          add(section, text);
          continue;
        }
        const type2 = actionType != null ? actionType : edition === "5e" ? traitAction(text) : null;
        const feature = add(label2, text, [], type2 && label2.split(" (")[0] !== "Multiattack" ? readAction(type2, text, edition) : {});
        const uses = (_B = (_A = /\((\d+)\/Day/i.exec(label2)) == null ? void 0 : _A[1]) != null ? _B : /after a (?:Short|Long)/i.test(label2) ? 1 : null;
        if (uses)
          resources.push({
            resourceId: feature.id,
            name: label2.replace(/ \(.*/, ""),
            maximum: Number(uses),
            recharge: /Short/i.test(label2) ? "short_rest" : "long_rest"
          });
        const pool = taken ? "legendary_actions" : uses ? feature.id : null;
        if (feature.activation && pool)
          feature.activation.resourceCost = { resourceId: pool, quantity: taken ? Number((_D = (_C = /Costs (\d+)/.exec(label2)) == null ? void 0 : _C[1]) != null ? _D : 1) : 1 };
      }
    }
    if (edition === "5e") usesOther(features);
    if (legendary) {
      const intro = features.findIndex((f) => f.name === "Legendary Actions");
      const before = intro < 0 ? resources.length : resources.filter((r) => features.findIndex((f) => f.id === r.resourceId) < intro).length;
      resources.splice(before, 0, {
        resourceId: "legendary_actions",
        name: "Legendary Actions",
        maximum: legendary,
        recharge: "start_of_turn"
      });
    }
    if (!features.some((f) => f.activation)) doubts.push("No action was found.");
    if (features.length > 40)
      doubts.push(`It ends with text that is not its own: ${features.length} traits and actions were read. Paste this one by itself.`);
    const spoken = ((_E = top.languages) != null ? _E : "").replace(/^(?:None|-+|—)$/, "");
    return {
      monster: __spreadValues(__spreadValues({
        id,
        name,
        cr: cr != null ? cr : 0,
        size: size.toLowerCase(),
        type: type.trim().toLowerCase(),
        alignment: (alignment || "unaligned").toLowerCase(),
        stats,
        hp: { dice, average },
        ac: { value: Number((_F = ac == null ? void 0 : ac[1]) != null ? _F : 10), source },
        speed: Number((_G = walk == null ? void 0 : walk[1]) != null ? _G : moves.length ? 0 : 30),
        savingThrows,
        skills,
        senses: outside((_H = top.senses) != null ? _H : "", ",;").map((s) => (s[0].toLowerCase() + s.slice(1)).replace(/ft\./g, "ft")),
        languages: spoken ? spoken.split("; ").reduce((list, l) => list.concat(/understands|plus|only|knew|can't speak/i.test(l) ? [l] : l.split(", ")), []) : [],
        features
      }, legendary ? { legendaryActions: legendary } : {}), resources.length ? { resources } : {}),
      doubts,
      edition
    };
  }

  // src/content/monsters/importMonsters.ts
  function importMonsters(text, taken) {
    var _a;
    const ids = new Set(taken);
    const free = (base) => {
      let id = base;
      for (let n = 2; ids.has(id); n++) id = `${base}_${n}`;
      ids.add(id);
      return id;
    };
    return ((_a = monstersOfJson(text)) != null ? _a : [text]).flatMap((part) => {
      if (typeof part !== "string") return [{ monster: renamed(part, free(part.id)), doubts: [] }];
      return findStatBlocks(printedLines(part)).map((block) => {
        const { monster, doubts, edition } = readStatBlock(block, free(slug(block.name) || "monster"));
        const named = monster.name || "Unnamed monster";
        return {
          monster: __spreadValues(__spreadProps(__spreadValues({}, monster), { name: named }), edition === "5.5e" ? { rulesetId: asRulesetId("dnd5e-2024") } : {}),
          doubts: monster.name ? doubts : ["The name could not be read.", ...doubts]
        };
      });
    });
  }
  function renamed(monster, id) {
    if (id === monster.id) return monster;
    const text = JSON.stringify(monster).split(`"${monster.id}_`).join(`"${id}_`).split(`"refId":"${monster.id}"`).join(`"refId":"${id}"`);
    return __spreadProps(__spreadValues({}, JSON.parse(text)), { id });
  }
  var ACTS = /\b(?:Melee|Ranged)(?: or Ranged)? (?:Weapon |Spell )?Attack(?: Roll)?\b|\bDC \d+ [A-Z][a-z]+ sav|Saving Throw: DC \d+/;
  function traitFromText(trait, original, newId, sourceId) {
    var _a, _b, _c, _d;
    const { name, description } = trait, acts = ACTS.test(description);
    if (!original) {
      if (!acts) return null;
      return __spreadValues({
        id: newId,
        name,
        description,
        source: { kind: "campaign", refId: sourceId },
        level: null,
        effects: [],
        actions: [],
        choices: [],
        passive: false
      }, readAction("action", description));
    }
    const kept = __spreadProps(__spreadValues({}, original), { name, description });
    if (description === original.description || !acts && !ACTS.test(original.description)) return kept;
    const read = readAction((_b = (_a = original.activation) == null ? void 0 : _a.actionType) != null ? _b : "action", description);
    return __spreadProps(__spreadValues({}, kept), {
      passive: false,
      activation: __spreadProps(__spreadValues({}, read.activation), { resourceCost: (_d = (_c = original.activation) == null ? void 0 : _c.resourceCost) != null ? _d : null }),
      abilityEffects: read.abilityEffects
    });
  }

  // src/content/pdf/inflate.ts
  var LENGTHS = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258];
  var LENGTH_BITS = [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0];
  var DISTANCES = [
    1,
    2,
    3,
    4,
    5,
    7,
    9,
    13,
    17,
    25,
    33,
    49,
    65,
    97,
    129,
    193,
    257,
    385,
    513,
    769,
    1025,
    1537,
    2049,
    3073,
    4097,
    6145,
    8193,
    12289,
    16385,
    24577
  ];
  var ORDER = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15];
  function codesOf(lengths) {
    let bits = 1;
    for (let i = 0; i < lengths.length; i++) bits = Math.max(bits, lengths[i]);
    const table = new Uint16Array(1 << bits);
    for (let length = 1, code = 0; length <= bits; length++, code <<= 1) {
      for (let symbol = 0; symbol < lengths.length; symbol++) {
        if (lengths[symbol] !== length) continue;
        let turned = 0;
        for (let i = 0; i < length; i++) turned |= (code >> i & 1) << length - 1 - i;
        for (let at2 = turned; at2 < table.length; at2 += 1 << length) table[at2] = symbol * 16 + length;
        code++;
      }
    }
    return { table, bits };
  }
  var fixedLengths = Array.from({ length: 288 }, (_, i) => i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
  var fixed = null;
  function inflate(packed, most, spend) {
    let out = new Uint8Array(Math.min(most, Math.max(1024, packed.length * 4)));
    let size = 0;
    let at2 = 2;
    let held = 0;
    let count = 0;
    const room = (more) => {
      if (size + more <= out.length) return;
      const larger = new Uint8Array(Math.min(most, Math.max(out.length * 2, size + more)));
      larger.set(out);
      out = larger;
    };
    const take = (n) => {
      while (count < n) {
        held |= packed[at2++] << count;
        count += 8;
      }
      const value = held & (1 << n) - 1;
      held >>>= n;
      count -= n;
      return value;
    };
    const symbol = ({ table, bits }) => {
      while (count < bits) {
        held |= packed[at2++] << count;
        count += 8;
      }
      const entry = table[held & (1 << bits) - 1];
      held >>>= entry & 15;
      count -= entry & 15;
      return entry ? entry >> 4 : -1;
    };
    for (let last = 0; !last && at2 <= packed.length && size < most; ) {
      last = take(1);
      const kind = take(2);
      if (kind === 0) {
        at2 -= count >> 3;
        held = count = 0;
        const length = packed[at2] | packed[at2 + 1] << 8;
        const part = packed.subarray(at2 + 4, at2 + 4 + Math.min(length, most - size));
        room(part.length);
        out.set(part, size);
        size += part.length;
        at2 += 4 + length;
        continue;
      }
      if (kind === 3) break;
      let codes;
      if (kind === 1) codes = fixed != null ? fixed : fixed = [codesOf(fixedLengths), codesOf(new Array(30).fill(5))];
      else {
        const literals = take(5) + 257;
        const distances = take(5) + 1;
        const small = new Array(19).fill(0);
        for (let i = 0, n = take(4) + 4; i < n; i++) small[ORDER[i]] = take(3);
        const smallCodes = codesOf(small);
        const lengths = [];
        while (lengths.length < literals + distances) {
          const s = symbol(smallCodes);
          if (s < 0) return out.subarray(0, size);
          if (s < 16) lengths.push(s);
          else {
            const value = s === 16 ? lengths[lengths.length - 1] : 0;
            for (let n = s === 16 ? 3 + take(2) : s === 17 ? 3 + take(3) : 11 + take(7); n > 0; n--) lengths.push(value);
          }
        }
        codes = [codesOf(lengths.slice(0, literals)), codesOf(lengths.slice(literals))];
        spend((codes[0].table.length + codes[1].table.length) / 8);
      }
      for (; ; ) {
        const s = symbol(codes[0]);
        if (s === 256 || size === most) break;
        if (s < 0 || at2 > packed.length + 4) return out.subarray(0, size);
        if (s < 256) {
          if (size === out.length) room(1);
          out[size++] = s;
          continue;
        }
        const length = Math.min(LENGTHS[s - 257] + take(LENGTH_BITS[s - 257]), most - size);
        const d = symbol(codes[1]);
        const back = d < 0 ? 0 : DISTANCES[d] + take(d < 4 ? 0 : (d >> 1) - 1);
        if (!back || back > size) return out.subarray(0, size);
        room(length);
        for (let i = 0; i < length; i++, size++) out[size] = out[size - back];
      }
    }
    return out.subarray(0, size);
  }

  // src/content/pdf/pdfObjects.ts
  var Bytes = class {
    constructor(data) {
      __publicField(this, "data", data);
    }
  };
  var Ref = class {
    constructor(id) {
      __publicField(this, "id", id);
    }
  };
  var Word = class {
    constructor(word) {
      __publicField(this, "word", word);
    }
  };
  var Stream = class {
    constructor(dict, at2) {
      __publicField(this, "dict", dict);
      __publicField(this, "at", at2);
    }
  };
  var SPACE = new Uint8Array(256);
  for (const c of [0, 9, 10, 12, 13, 32]) SPACE[c] = 1;
  for (const c of "()<>[]{}/%") SPACE[c.charCodeAt(0)] = 2;
  var LETTERS = Array.from({ length: 256 }, (_, c) => String.fromCharCode(c));
  var hex = (c) => c >= 48 && c <= 57 ? c - 48 : (c | 32) >= 97 && (c | 32) <= 102 ? (c | 32) - 87 : -1;
  var Lexer = class {
    constructor(bytes) {
      __publicField(this, "bytes", bytes);
      __publicField(this, "at", 0);
    }
    /** The next value; undefined at the end. In a page "1 0 R" is no reference, so that is left to `object`. */
    next() {
      const { bytes } = this;
      for (; ; ) {
        while (SPACE[bytes[this.at]] === 1) this.at++;
        if (bytes[this.at] !== 37) break;
        while (this.at < bytes.length && bytes[this.at] !== 10 && bytes[this.at] !== 13) this.at++;
      }
      if (this.at >= bytes.length) return void 0;
      const c = bytes[this.at];
      if (c >= 48 && c <= 57 || c === 45 || c === 46 || c === 43) return this.number();
      if (c === 47) return this.name();
      if (c === 40) return this.text();
      if (c === 60) return bytes[this.at + 1] === 60 ? this.dict() : this.hexText();
      if (c === 91) {
        this.at++;
        return this.until("]");
      }
      if (SPACE[c] === 2) {
        this.at += c === 62 && bytes[this.at + 1] === 62 ? 2 : 1;
        return new Word(c === 62 ? ">>" : String.fromCharCode(c));
      }
      const word = this.word();
      return word === "true" ? true : word === "false" ? false : word === "null" ? null : new Word(word);
    }
    word() {
      const { bytes } = this;
      const from = this.at;
      let at2 = from;
      while (at2 < bytes.length && !SPACE[bytes[at2]]) at2++;
      this.at = at2;
      if (at2 - from === 1) return LETTERS[bytes[from]];
      if (at2 - from === 2) return LETTERS[bytes[from]] + LETTERS[bytes[from + 1]];
      return String.fromCharCode(...this.bytes.subarray(from, Math.min(this.at, from + 200)));
    }
    number() {
      const { bytes } = this;
      const from = this.at;
      const minus = bytes[from] === 45;
      let at2 = minus ? from + 1 : from;
      let digits = 0;
      let whole = 0;
      let parts = 0;
      for (let c = bytes[at2]; c >= 48 && c <= 57 || c === 46 && !parts; c = bytes[++at2]) {
        if (c === 46) parts = 1;
        else {
          whole = whole * 10 + c - 48;
          parts *= 10;
          digits++;
        }
      }
      if (digits && digits < 16 && (at2 >= bytes.length || SPACE[bytes[at2]])) {
        this.at = at2;
        const n2 = parts ? whole / parts : whole;
        return minus ? -n2 : n2;
      }
      const word = this.word();
      const n = Number(word);
      if (n === n) return n;
      const start = /^[+-]*\d*\.?\d*/.exec(word)[0];
      if (start.length === 0) return new Word(word);
      this.at = from + word.length;
      return Number(start.replace(/^[+-]*(?=[+-])/, "")) || 0;
    }
    name() {
      this.at++;
      return "/" + this.word().replace(/#([0-9a-fA-F]{2})/g, (_, h) => String.fromCharCode(parseInt(h, 16)));
    }
    text() {
      const { bytes } = this;
      const out = [];
      this.at++;
      for (let depth = 1; this.at < bytes.length; ) {
        let c = bytes[this.at++];
        if (c === 40) depth++;
        else if (c === 41 && --depth === 0) break;
        else if (c === 92) {
          c = bytes[this.at++];
          if (c >= 48 && c <= 55) {
            let n = c - 48;
            for (let i = 0; i < 2 && bytes[this.at] >= 48 && bytes[this.at] <= 55; i++) n = n * 8 + bytes[this.at++] - 48;
            c = n & 255;
          } else if (c === 13 || c === 10) {
            if (c === 13 && bytes[this.at] === 10) this.at++;
            continue;
          } else c = c === 110 ? 10 : c === 114 ? 13 : c === 116 ? 9 : c === 98 ? 8 : c === 102 ? 12 : c;
        }
        out.push(c);
      }
      return new Bytes(Uint8Array.from(out));
    }
    hexText() {
      const digits = [];
      for (this.at++; this.at < this.bytes.length && this.bytes[this.at] !== 62; this.at++) {
        const digit = hex(this.bytes[this.at]);
        if (digit >= 0) digits.push(digit);
      }
      this.at++;
      const out = new Uint8Array(digits.length + 1 >> 1);
      digits.forEach((d, i) => out[i >> 1] |= i & 1 ? d : d << 4);
      return new Bytes(out);
    }
    /** Everything up to the closing word, with "5 0 R" made one reference. */
    until(end) {
      const out = [];
      for (let v = this.next(); v !== void 0; v = this.next()) {
        if (v instanceof Word) {
          if (v.word === end) return out;
          if (v.word === "R" && out.length > 1) {
            out.pop();
            out.push(new Ref(out.pop()));
            continue;
          }
        }
        out.push(v);
      }
      return out;
    }
    dict() {
      this.at += 2;
      const list = this.until(">>");
      const dict = /* @__PURE__ */ new Map();
      for (let i = 0; i + 1 < list.length; i += 2) if (typeof list[i] === "string") dict.set(list[i], list[i + 1]);
      return dict;
    }
  };
  var isDict = (v) => v instanceof Map;
  var PAGE = 16e6;
  var PdfFile = class {
    constructor(read, size) {
      __publicField(this, "read", read);
      __publicField(this, "size", size);
      __publicField(this, "left");
      __publicField(this, "kept", 0);
      __publicField(this, "places", /* @__PURE__ */ new Map());
      __publicField(this, "packs", /* @__PURE__ */ new Map());
      __publicField(this, "trailer", /* @__PURE__ */ new Map());
      this.left = 2 * PAGE + 4 * size;
      const head = String.fromCharCode(...read(0, Math.min(1024, size)));
      if (!head.includes("%PDF-")) throw new Error("This is not a PDF file.");
      const from = Math.max(0, size - 2048);
      const tail = String.fromCharCode(...read(from, size - from));
      const start = /startxref\s+(\d+)(?![\s\S]*startxref)/.exec(tail);
      try {
        const seen = /* @__PURE__ */ new Set();
        const next = start ? [Number(start[1])] : [];
        for (let at2 = next.pop(); at2 !== void 0; at2 = next.pop()) {
          if (seen.has(at2)) continue;
          seen.add(at2);
          const older = this.table(at2);
          for (const key of ["/Prev", "/XRefStm"]) if (typeof older.get(key) === "number") next.push(older.get(key));
        }
      } catch (e) {
        this.places.clear();
      }
      if (!isDict(this.get(this.trailer.get("/Root")))) this.search();
      if (this.trailer.has("/Encrypt")) throw new Error("This PDF is protected, so its text cannot be read out of the file.");
    }
    /** Counts work done for the file. A small file can stand for endless work, made so by mistake or on purpose: that ends here. */
    spend(work) {
      this.left -= work >= 0 ? work : Infinity;
      this.kept += work;
      if (!(this.left >= 0)) throw new Error("This PDF asks for far more work than a book does, so it is not read.");
    }
    /** A new page may work anew. True when so much was read since the last time that what is remembered should be let go. */
    nextPage() {
      this.left = PAGE;
      if (this.kept < 4 * PAGE) return false;
      this.kept = 0;
      this.packs.clear();
      return true;
    }
    /** What the value stands for: the object, where it is a reference to one. */
    get(value) {
      for (let n = 0; value instanceof Ref && n < 20; n++) value = this.object(value.id);
      return value instanceof Ref ? void 0 : value;
    }
    dict(value) {
      const v = this.get(value);
      return v instanceof Stream ? v.dict : isDict(v) ? v : /* @__PURE__ */ new Map();
    }
    /** What a stream holds, unpacked. Empty for one packed in a way only pictures use. */
    bytes({ dict, at: at2 }) {
      var _a, _b;
      const given = this.get(dict.get("/Length"));
      const length = Math.max(0, Math.min(typeof given === "number" ? given : 0, this.size - at2));
      this.spend(length + 1e3);
      let data = this.read(at2, length);
      const list = (v) => Array.isArray(v) ? v : v === void 0 || v === null ? [] : [v];
      const filters = list(this.get((_a = dict.get("/Filter")) != null ? _a : dict.get("/F")));
      const settings = list(this.get((_b = dict.get("/DecodeParms")) != null ? _b : dict.get("/DP")));
      filters.forEach((f, i) => {
        const filter = this.get(f);
        if (filter === "/FlateDecode" || filter === "/Fl")
          data = unpredicted(
            inflate(data, this.left + 1, (work) => this.spend(work)),
            this.dict(settings[i])
          );
        else if (filter === "/ASCII85Decode" || filter === "/A85") data = ascii85(data);
        else if (filter === "/ASCIIHexDecode" || filter === "/AHx") data = new Lexer(Uint8Array.from([60, ...data])).next().data;
        else data = new Uint8Array(0);
        this.spend(data.length);
      });
      return data;
    }
    object(id) {
      var _a;
      const place = this.places.get(id);
      if (!place) return void 0;
      if ("at" in place) return (_a = this.objectAt(place.at)) == null ? void 0 : _a.value;
      let pack = this.packs.get(place.inside);
      if (!pack) {
        const stream = this.object(place.inside);
        if (!(stream instanceof Stream)) return void 0;
        const bytes = this.bytes(stream);
        const lexer2 = new Lexer(bytes);
        const first2 = this.get(stream.dict.get("/First"));
        const starts = [];
        for (let n = this.get(stream.dict.get("/N")); n > 0 && lexer2.at < bytes.length; n--) {
          lexer2.next();
          starts.push(first2 + lexer2.next());
        }
        this.packs.set(place.inside, pack = { bytes, starts });
      }
      const lexer = new Lexer(pack.bytes);
      lexer.at = pack.starts[place.index];
      const value = lexer.next();
      this.spend(Math.max(0, lexer.at - pack.starts[place.index]) || 0);
      return value;
    }
    /** The object written at a place: "12 0 obj ...". Read in a piece that grows until the object is whole. */
    objectAt(at2) {
      for (let length = 1024; ; length *= 8) {
        const lexer = new Lexer(this.read(at2, Math.min(length, this.size - at2)));
        const id = lexer.next();
        lexer.next();
        const obj = lexer.next();
        if (typeof id !== "number" || !(obj instanceof Word) || obj.word !== "obj") return null;
        const value = lexer.next();
        const after = lexer.next();
        this.spend(lexer.at);
        if (after === void 0 && at2 + length < this.size) continue;
        if (value === void 0) return null;
        if (!(after instanceof Word) || after.word !== "stream" || !isDict(value)) return { id, value };
        if (lexer.at + 2 > lexer.bytes.length) continue;
        if (lexer.bytes[lexer.at] === 13) lexer.at++;
        if (lexer.bytes[lexer.at] === 10) lexer.at++;
        return { id, value: new Stream(value, at2 + lexer.at) };
      }
    }
    place(id, place) {
      if (!this.places.has(id)) this.places.set(id, place);
    }
    keep(trailer) {
      trailer.forEach((v, k) => this.trailer.has(k) || this.trailer.set(k, v));
      return trailer;
    }
    /** One table of places, in either of its two forms; gives its trailer. */
    table(at2) {
      var _a, _b;
      const packed = (_a = this.objectAt(at2)) == null ? void 0 : _a.value;
      if (packed instanceof Stream) {
        const { dict } = packed;
        const bytes = this.bytes(packed);
        const widths = dict.get("/W");
        if (!(widths[0] + widths[1] + widths[2] > 0)) throw new Error("no table");
        const ranges = (_b = dict.get("/Index")) != null ? _b : [0, dict.get("/Size")];
        let i = 0;
        const field = (width, otherwise) => {
          let n = width ? 0 : otherwise;
          for (let k = 0; k < width && i < bytes.length; k++) n = n * 256 + bytes[i++];
          return n;
        };
        for (let r = 0; r < ranges.length; r += 2) {
          for (let id = ranges[r]; id < ranges[r] + ranges[r + 1] && i < bytes.length; id++) {
            const [kind, a, b] = [field(widths[0], 1), field(widths[1], 0), field(widths[2], 0)];
            if (kind === 1) this.place(id, { at: a });
            else if (kind === 2) this.place(id, { inside: a, index: b });
          }
        }
        return this.keep(dict);
      }
      for (let length = 65536; ; length *= 4) {
        const lexer = new Lexer(this.read(at2, Math.min(length, this.size - at2)));
        const first2 = lexer.next();
        if (!(first2 instanceof Word) || first2.word !== "xref") throw new Error("no table");
        let v = lexer.next();
        while (typeof v === "number") {
          const count = lexer.next();
          for (let id = v; id < v + count && lexer.at < lexer.bytes.length; id++) {
            const place = lexer.next();
            lexer.next();
            const use = lexer.next();
            if (use instanceof Word && use.word === "n") this.place(id, { at: place });
          }
          v = lexer.next();
        }
        const trailer = lexer.next();
        this.spend(lexer.at);
        if (v instanceof Word && v.word === "trailer" && isDict(trailer)) return this.keep(trailer);
        if (at2 + length >= this.size) throw new Error("no trailer");
      }
    }
    /** Every "12 0 obj" of the file, for one whose table is missing or wrong. */
    search() {
      this.places.clear();
      const packs = [];
      const STEP = 1 << 20;
      for (let from = 0; from < this.size; from += STEP) {
        const bytes = this.read(from, Math.min(STEP + 32, this.size - from));
        for (let i = 4; i + 3 < bytes.length; i++) {
          if (bytes[i] !== 111 || bytes[i + 1] !== 98 || bytes[i + 2] !== 106) continue;
          let start = i - 1;
          for (const digits of [false, true, false, true]) {
            while (start >= 0 && (digits ? bytes[start] >= 48 && bytes[start] <= 57 : SPACE[bytes[start]] === 1)) start--;
          }
          const found = this.objectAt(from + start + 1);
          if (!found) continue;
          this.places.set(found.id, { at: from + start + 1 });
          const dict = found.value instanceof Stream ? found.value.dict : found.value;
          if (!isDict(dict)) continue;
          if (dict.get("/Type") === "/Catalog") this.trailer.set("/Root", new Ref(found.id));
          if (dict.get("/Type") === "/XRef") this.keep(dict);
          if (dict.get("/Type") === "/ObjStm") packs.push(found.id);
        }
      }
      for (const inside of packs) {
        const stream = this.object(inside);
        if (!(stream instanceof Stream)) continue;
        const lexer = new Lexer(this.bytes(stream));
        for (let index = 0, n = this.get(stream.dict.get("/N")); index < n && lexer.at < lexer.bytes.length; index++) {
          const id = lexer.next();
          lexer.next();
          if (typeof id === "number") this.place(id, { inside, index });
        }
      }
    }
  };
  function unpredicted(data, settings) {
    var _a, _b, _c, _d;
    if (Number((_a = settings.get("/Predictor")) != null ? _a : 1) < 10) return data;
    const step = Math.max(1, Number((_b = settings.get("/Colors")) != null ? _b : 1) * Number((_c = settings.get("/BitsPerComponent")) != null ? _c : 8) >> 3);
    const width = Number((_d = settings.get("/Columns")) != null ? _d : 1) * step;
    const rows2 = Math.floor(data.length / (width + 1));
    const out = new Uint8Array(rows2 * width);
    for (let row = 0; row < rows2; row++) {
      const kind = data[row * (width + 1)];
      for (let i = 0; i < width; i++) {
        const at2 = row * width + i;
        const left = i >= step ? out[at2 - step] : 0;
        const up = row ? out[at2 - width] : 0;
        const corner = row && i >= step ? out[at2 - width - step] : 0;
        const guess = left + up - corner;
        const [a, b, c] = [Math.abs(guess - left), Math.abs(guess - up), Math.abs(guess - corner)];
        const paeth = a <= b && a <= c ? left : b <= c ? up : corner;
        out[at2] = data[row * (width + 1) + 1 + i] + [0, left, up, left + up >> 1, paeth][kind];
      }
    }
    return out;
  }
  function ascii85(data) {
    const out = [];
    let group = [];
    const write = () => {
      const missing = 5 - group.length;
      const n = [...group, 84, 84, 84, 84].slice(0, 5).reduce((sum, d) => sum * 85 + d, 0);
      for (let i = 0; i < 4 - missing; i++) out.push(Math.floor(n / 256 ** (3 - i)) & 255);
      group = [];
    };
    for (const c of data) {
      if (c === 126) break;
      if (c === 122 && group.length === 0) out.push(0, 0, 0, 0);
      else if (c >= 33 && c <= 117 && group.push(c - 33) === 5) write();
    }
    if (group.length > 1) write();
    return Uint8Array.from(out);
  }

  // src/content/pdf/pdfFonts.ts
  var WINDOWS = "\u20AC \u201A\u0192\u201E\u2026\u2020\u2021\u02C6\u2030\u0160\u2039\u0152 \u017D  \u2018\u2019\u201C\u201D\u2022\u2013\u2014\u02DC\u2122\u0161\u203A\u0153 \u017E\u0178";
  var MAC = "\xC4\xC5\xC7\xC9\xD1\xD6\xDC\xE1\xE0\xE2\xE4\xE3\xE5\xE7\xE9\xE8\xEA\xEB\xED\xEC\xEE\xEF\xF1\xF3\xF2\xF4\xF6\xF5\xFA\xF9\xFB\xFC\u2020\xB0\xA2\xA3\xA7\u2022\xB6\xDF\xAE\xA9\u2122\xB4\xA8\u2260\xC6\xD8\u221E\xB1\u2264\u2265\xA5\xB5\u2202\u2211\u220F\u03C0\u222B\xAA\xBA\u03A9\xE6\xF8\xBF\xA1\xAC\u221A\u0192\u2248\u2206\xAB\xBB\u2026 \xC0\xC3\xD5\u0152\u0153\u2013\u2014\u201C\u201D\u2018\u2019\xF7\u25CA\xFF\u0178\u2044\u20AC\u2039\u203A\uFB01\uFB02\u2021\xB7\u201A\u201E\u2030\xC2\xCA\xC1\xCB\xC8\xCD\xCE\xCF\xCC\xD3\xD4\xD2\xDA\xDB\xD9\u0131\u02C6\u02DC\xAF\u02D8\u02D9\u02DA\xB8\u02DD\u02DB\u02C7";
  var STANDARD = /* @__PURE__ */ new Map([[39, "\u2019"], [96, "\u2018"], [170, "\u201C"], [171, "\xAB"], [172, "\u2039"], [173, "\u203A"], [174, "fi"], [175, "fl"], [177, "\u2013"], [178, "\u2020"], [183, "\u2022"], [186, "\u201D"], [187, "\xBB"], [188, "\u2026"], [208, "\u2014"]]);
  var NAMES = new Map(
    "space  |exclam !|quotedbl \"|numbersign #|dollar $|percent %|ampersand &|quotesingle '|parenleft (|parenright )|asterisk *|plus +|comma ,|hyphen -|period .|slash /|zero 0|one 1|two 2|three 3|four 4|five 5|six 6|seven 7|eight 8|nine 9|colon :|semicolon ;|less <|equal =|greater >|question ?|at @|bracketleft [|backslash \\|bracketright ]|underscore _|grave `|braceleft {|bar \xA6|braceright }|asciitilde ~|quoteleft \u2018|quoteright \u2019|quotedblleft \u201C|quotedblright \u201D|quotesinglbase \u201A|quotedblbase \u201E|endash \u2013|emdash \u2014|bullet \u2022|ellipsis \u2026|fi fi|fl fl|ff ff|ffi ffi|ffl ffl|minus \u2212|multiply \xD7|divide \xF7|degree \xB0|onehalf \xBD|onequarter \xBC|threequarters \xBE|fraction \u2044|nbspace  |sfthyphen -|dagger \u2020|daggerdbl \u2021|trademark \u2122|registered \xAE|copyright \xA9|germandbls \xDF|ae \xE6|AE \xC6|oe \u0153|OE \u0152|oslash \xF8|Oslash \xD8|periodcentered \xB7|section \xA7|paragraph \xB6".split("|").map((pair) => [pair.slice(0, pair.indexOf(" ")), pair.slice(pair.indexOf(" ") + 1)])
  );
  var ACCENTS = { acute: "\u0301", grave: "\u0300", circumflex: "\u0302", dieresis: "\u0308", tilde: "\u0303", ring: "\u030A", caron: "\u030C", cedilla: "\u0327" };
  function letterOf(name) {
    if (name.length === 1) return name;
    const known = NAMES.get(name);
    if (known !== void 0) return known;
    if (name.includes("_")) return name.replace(/\..*/, "").split("_").map(letterOf).join("");
    const accented = /^([A-Za-z])(acute|grave|circumflex|dieresis|tilde|ring|caron|cedilla)$/.exec(name);
    if (accented) return (accented[1] + ACCENTS[accented[2]]).normalize("NFC");
    const code = /^(?:uni|u)([0-9A-Fa-f]{4,6})/.exec(name);
    if (code && parseInt(code[1], 16) <= 1114111) return String.fromCodePoint(parseInt(code[1], 16));
    const dot = name.indexOf(".");
    return dot > 0 ? letterOf(name.slice(0, dot)) : "";
  }
  function plainLetter(encoding, code) {
    var _a, _b;
    if (code < 32) return "";
    if (encoding === "/StandardEncoding" && STANDARD.has(code)) return STANDARD.get(code);
    if (encoding === "/MacRomanEncoding" && code > 127) return (_a = MAC[code - 128]) != null ? _a : "";
    return code > 127 && code < 160 ? (_b = WINDOWS[code - 128]) != null ? _b : "" : String.fromCharCode(code);
  }
  var LAST = 65535;
  var ENTRY = 64;
  var LETTER = 16;
  var codeOf = (v) => v instanceof Bytes ? v.data.reduce((n, b) => n * 256 + b, 0) : Number(v);
  function utf16(v, more = 0) {
    if (!(v instanceof Bytes)) return "";
    let out = "";
    const end = Math.min(v.data.length, LETTER);
    for (let i = 0; i + 1 < end; i += 2) out += String.fromCharCode(v.data[i] * 256 + v.data[i + 1] + (i + 2 >= end ? more : 0));
    return out;
  }
  function lettersIn(file, bytes) {
    const letters = /* @__PURE__ */ new Map();
    const lexer = new Lexer(bytes);
    let given = [];
    for (let v = lexer.next(); v !== void 0; v = lexer.next()) {
      if (!(v instanceof Word)) {
        given.push(v);
        continue;
      }
      if (v.word === "endbfchar") for (let i = 0; i + 1 < given.length; i += 2) letters.set(codeOf(given[i]), utf16(given[i + 1]));
      if (v.word === "endbfrange") {
        for (let i = 0; i + 2 < given.length; i += 3) {
          const [from, to, letter] = [codeOf(given[i]), codeOf(given[i + 1]), given[i + 2]];
          const last = Math.min(to, LAST);
          if (!(from >= 0 && last >= from)) continue;
          file.spend(ENTRY * (last - from + 1));
          for (let c = from; c <= last; c++) letters.set(c, Array.isArray(letter) ? utf16(letter[c - from]) : utf16(letter, c - from));
        }
      }
      given = [];
    }
    return letters;
  }
  function widthsOf(file, font) {
    const widths = /* @__PURE__ */ new Map();
    const number = (v, otherwise) => {
      const n = file.get(v);
      return typeof n === "number" ? n : otherwise;
    };
    const inside = file.get(font.get("/DescendantFonts"));
    if (Array.isArray(inside)) {
      const own = file.dict(inside[0]);
      const list2 = file.get(own.get("/W"));
      if (Array.isArray(list2)) {
        for (let i = 0; i + 1 < list2.length; ) {
          const from = number(list2[i], 0);
          const next = file.get(list2[i + 1]);
          if (Array.isArray(next)) {
            next.forEach((w, k) => widths.set(from + k, number(w, 0)));
            i += 2;
          } else {
            const last = Math.min(number(next, 0), LAST);
            const wide = number(list2[i + 2], 0);
            i += 3;
            if (!(from >= 0 && last >= from)) continue;
            file.spend(ENTRY * (last - from + 1));
            for (let c = from; c <= last; c++) widths.set(c, wide);
          }
        }
      }
      const usual2 = number(own.get("/DW"), 1e3);
      return (code) => {
        var _a;
        return (_a = widths.get(code)) != null ? _a : usual2;
      };
    }
    const matrix = font.get("/Subtype") === "/Type3" ? file.get(font.get("/FontMatrix")) : null;
    const scale = Array.isArray(matrix) ? number(matrix[0], 1e-3) * 1e3 : 1;
    const first2 = number(font.get("/FirstChar"), 0);
    const list = file.get(font.get("/Widths"));
    if (Array.isArray(list)) list.forEach((w, i) => widths.set(first2 + i, number(w, 0) * scale));
    const usual = number(file.dict(font.get("/FontDescriptor")).get("/MissingWidth"), widths.size ? 0 : 500);
    return (code) => {
      var _a;
      return (_a = widths.get(code)) != null ? _a : usual;
    };
  }
  function readFont(file, font) {
    const table = file.get(font.get("/ToUnicode"));
    const letters = table instanceof Stream ? lettersIn(file, file.bytes(table)) : /* @__PURE__ */ new Map();
    const width = widthsOf(file, font);
    if (font.get("/Subtype") === "/Type0") return { bytes: 2, width, letter: (code) => {
      var _a;
      return (_a = letters.get(code)) != null ? _a : "";
    } };
    const encoding = file.get(font.get("/Encoding"));
    const base = isDict(encoding) ? file.get(encoding.get("/BaseEncoding")) : encoding;
    const plain = typeof base === "string" ? base : "/StandardEncoding";
    const named = /* @__PURE__ */ new Map();
    const differences = isDict(encoding) ? file.get(encoding.get("/Differences")) : null;
    if (Array.isArray(differences)) {
      let code = 0;
      for (const v of differences) {
        if (typeof v === "number") code = v;
        else if (typeof v === "string") named.set(code++, letterOf(v.slice(1)).slice(0, LETTER));
      }
    }
    return { bytes: 1, width, letter: (code) => {
      var _a, _b;
      return (_b = (_a = letters.get(code)) != null ? _a : named.get(code)) != null ? _b : plainLetter(plain, code);
    } };
  }
  var fontKey = (v) => v instanceof Ref ? v.id : v;

  // src/content/pdf/pdfText.ts
  var SAME = [1, 0, 0, 1, 0, 0];
  var times = (a, b) => [
    a[0] * b[0] + a[1] * b[2],
    a[0] * b[1] + a[1] * b[3],
    a[2] * b[0] + a[3] * b[2],
    a[2] * b[1] + a[3] * b[3],
    a[4] * b[0] + a[5] * b[2] + b[4],
    a[4] * b[1] + a[5] * b[3] + b[5]
  ];
  var moved = (m, x, y) => [m[0], m[1], m[2], m[3], x * m[0] + y * m[2] + m[4], x * m[1] + y * m[3] + m[5]];
  var Pieces = class {
    constructor(file) {
      __publicField(this, "file", file);
      __publicField(this, "list", []);
      __publicField(this, "last", { text: "", x: 0, y: 0 });
    }
    add(text, x, y, endX, size) {
      if (!text) return;
      if (text === this.last.text && Math.abs(y - this.last.y) < size * 0.2 && Math.abs(x - this.last.x) < size * 0.2) return;
      this.last = { text, x, y };
      const piece = this.list[this.list.length - 1];
      if (piece) {
        const gap = x - piece.endX;
        const wide = Math.max(size, piece.size);
        if (Math.abs(y - piece.y) <= wide * 0.5 && gap >= -wide * 0.5 && gap < Math.min(size, piece.size) * 1.5) {
          piece.text += gap > wide * 0.15 ? ` ${text}` : text;
          piece.endX = endX;
          piece.size = wide;
          return;
        }
      }
      this.file.spend(1e3);
      this.list.push({ text, x, endX, y, size });
    }
  };
  function openPdf(read, size) {
    const file = new PdfFile(read, size);
    const fonts = /* @__PURE__ */ new Map();
    const pages = [];
    const seen = /* @__PURE__ */ new Set();
    const collect = (value, above) => {
      var _a;
      if (value instanceof Ref) {
        if (seen.has(value.id)) return;
        seen.add(value.id);
      }
      const node = file.dict(value);
      const resources = (_a = node.get("/Resources")) != null ? _a : above;
      const kids = file.get(node.get("/Kids"));
      if (Array.isArray(kids)) kids.forEach((kid) => collect(kid, resources));
      else if (node.size) pages.push({ page: node, resources });
    };
    collect(file.dict(file.trailer.get("/Root")).get("/Pages"), void 0);
    function run(content, resources, start, pieces, depth) {
      var _a;
      let now = __spreadValues({}, start);
      const kept = [];
      let line = SAME;
      let at2 = SAME;
      let given = [];
      const n = (i) => typeof given[i] === "number" ? given[i] : 0;
      const down = (x, y) => at2 = line = moved(line, x, y);
      const show = (v) => {
        const { font } = now;
        if (!(v instanceof Bytes) || !font) return;
        const scale = now.size * now.stretch;
        let text = "";
        let wide = 0;
        for (let i = 0; i + font.bytes <= v.data.length; i += font.bytes) {
          const code = font.bytes === 2 ? v.data[i] * 256 + v.data[i + 1] : v.data[i];
          text += font.letter(code);
          wide += font.width(code) / 1e3 * scale + (now.letters + (code === 32 && font.bytes === 1 ? now.words : 0)) * now.stretch;
        }
        const from = moved(times(at2, now.place), 0, now.rise);
        at2 = moved(at2, wide, 0);
        const upright = Math.abs(from[1]) < Math.abs(from[0]) * 0.2 && from[0] > 0;
        if (upright) pieces.add(text, from[4], from[5], from[4] + wide * from[0], Math.abs(from[3] * now.size));
      };
      const lexer = new Lexer(content);
      for (let v = lexer.next(); v !== void 0; v = lexer.next()) {
        if (!(v instanceof Word)) {
          given.push(v);
          continue;
        }
        switch (v.word) {
          case "q":
            kept.push(__spreadValues({}, now));
            break;
          case "Q":
            now = (_a = kept.pop()) != null ? _a : now;
            break;
          case "cm":
            now.place = times([n(0), n(1), n(2), n(3), n(4), n(5)], now.place);
            break;
          case "BT":
            at2 = line = SAME;
            break;
          case "Tm":
            at2 = line = [n(0), n(1), n(2), n(3), n(4), n(5)];
            break;
          case "TD":
            now.leading = -n(1);
            down(n(0), n(1));
            break;
          case "Td":
            down(n(0), n(1));
            break;
          case "T*":
            down(0, -now.leading);
            break;
          case "TL":
            now.leading = n(0);
            break;
          case "Tc":
            now.letters = n(0);
            break;
          case "Tw":
            now.words = n(0);
            break;
          case "Tz":
            now.stretch = n(0) / 100;
            break;
          case "Ts":
            now.rise = n(0);
            break;
          case "Tf": {
            const value = file.dict(resources.get("/Font")).get(String(given[0]));
            const key = fontKey(value);
            let font = fonts.get(key);
            if (!font && value !== void 0) fonts.set(key, font = readFont(file, file.dict(value)));
            now.font = font != null ? font : null;
            now.size = n(1);
            break;
          }
          case "'":
            down(0, -now.leading);
            show(given[0]);
            break;
          case '"':
            now.words = n(0);
            now.letters = n(1);
            down(0, -now.leading);
            show(given[2]);
            break;
          case "Tj":
            show(given[0]);
            break;
          case "TJ":
            for (const part of Array.isArray(given[0]) ? given[0] : []) {
              if (typeof part === "number") at2 = moved(at2, -part / 1e3 * now.size * now.stretch, 0);
              else show(part);
            }
            break;
          case "Do": {
            const form = file.get(file.dict(resources.get("/XObject")).get(String(given[0])));
            if (!(form instanceof Stream) || form.dict.get("/Subtype") !== "/Form" || depth > 8) break;
            const matrix = file.get(form.dict.get("/Matrix"));
            const place = Array.isArray(matrix) ? times(matrix, now.place) : now.place;
            const own = form.dict.has("/Resources") ? file.dict(form.dict.get("/Resources")) : resources;
            run(file.bytes(form), own, __spreadProps(__spreadValues({}, now), { place }), pieces, depth + 1);
            break;
          }
          case "ID":
            while (lexer.at < content.length && !(content[lexer.at] === 69 && content[lexer.at + 1] === 73 && content[lexer.at - 1] <= 32 && !(content[lexer.at + 2] > 32)))
              lexer.at++;
            lexer.at += 2;
            break;
        }
        given = [];
      }
    }
    return {
      pages: pages.length,
      page(index) {
        const { page, resources } = pages[index];
        if (file.nextPage()) fonts.clear();
        const contents = file.get(page.get("/Contents"));
        const parts = (Array.isArray(contents) ? contents : [contents]).map((part) => file.get(part)).filter((part) => part instanceof Stream);
        const bytes = parts.map((part) => file.bytes(part));
        const whole = new Uint8Array(bytes.reduce((sum, b) => sum + b.length + 1, 0)).fill(32);
        let at2 = 0;
        for (const b of bytes) {
          whole.set(b, at2);
          at2 += b.length + 1;
        }
        const pieces = new Pieces(file);
        run(
          whole,
          file.dict(resources),
          { place: SAME, font: null, size: 1, letters: 0, words: 0, stretch: 1, leading: 0, rise: 0 },
          pieces,
          0
        );
        const printed2 = /* @__PURE__ */ new Set();
        return pieces.list.map((p) => __spreadProps(__spreadValues({}, p), { text: p.text.replace(/\s+/g, " ").trim() })).filter(({ text, x, y }) => {
          const once = `${Math.round(x)} ${Math.round(y)} ${text}`;
          return text && !printed2.has(once) && printed2.add(once);
        });
      }
    };
  }

  // src/content/pdf/pageOrder.ts
  var FEWEST = 5;
  function gutter(pieces) {
    let best = null;
    let most = 0;
    const tried = /* @__PURE__ */ new Set();
    for (const { x } of pieces) {
      const at2 = Math.round(x);
      if (tried.has(at2)) continue;
      tried.add(at2);
      let left = 0;
      let across = 0;
      for (const p of pieces) {
        if (p.endX <= at2 + 1) left++;
        else if (p.x < at2 - 1) across++;
      }
      const least = Math.min(left, pieces.length - left - across);
      const score = least - 2 * across;
      if (least >= FEWEST && score > most) {
        most = score;
        best = at2;
      }
    }
    return best;
  }
  function rows(pieces) {
    const out = [];
    for (const p of [...pieces].sort((a, b) => b.y - a.y)) {
      const row = out[out.length - 1];
      if (row && row[0].y - p.y <= Math.min(row[0].size, p.size) * 0.4) row.push(p);
      else out.push([p]);
    }
    return out.map((row) => row.sort((a, b) => a.x - b.x));
  }
  function linesOf(pieces) {
    const at2 = gutter(pieces);
    if (at2 === null) return rows(pieces).map((row) => row.map((p) => p.text).join(" "));
    const lines = [];
    let left = [];
    let right = [];
    const columns = () => {
      lines.push(...linesOf(left), ...linesOf(right));
      left = [];
      right = [];
    };
    for (const p of [...pieces].sort((a, b) => b.y - a.y)) {
      if (p.endX <= at2 + 1) left.push(p);
      else if (p.x >= at2 - 1) right.push(p);
      else {
        columns();
        lines.push(p.text);
      }
    }
    columns();
    return lines;
  }
  var OFTEN = 4;
  var asPrinted = (text) => text.replace(/^[\s\d]+|[\s\d]+$/g, "");
  function bookText(pages) {
    const times2 = /* @__PURE__ */ new Map();
    const edges = pages.map((pieces) => {
      const top = pieces.reduce((y, p) => Math.max(y, p.y), -Infinity);
      const bottom = pieces.reduce((y, p) => Math.min(y, p.y), Infinity);
      const edge = new Set(pieces.filter((p) => (top - p.y < p.size / 2 || p.y - bottom < p.size / 2) && !sectionOf(p.text)));
      new Set([...edge].map((p) => asPrinted(p.text))).forEach((text) => {
        var _a;
        return times2.set(text, ((_a = times2.get(text)) != null ? _a : 0) + 1);
      });
      return edge;
    });
    const enough = Math.max(OFTEN, pages.length / 20);
    return pages.flatMap((pieces, i) => linesOf(pieces.filter((p) => !edges[i].has(p) || times2.get(asPrinted(p.text)) < enough))).map((line) => `${line}
`).join("");
  }
  return __toCommonJS(stdin_exports);
})();
