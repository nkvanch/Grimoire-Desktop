// "How it works": the dissection follows the scroll (an anime.js timeline seeked by scroll progress), then three working demos with
// live code panels. Every excerpt comes from excerpts.js (generated from the released code); the numbers follow the app's rules for
// Bram Holt (checked against the app: chain mail 16 + shield 2 = 18, fixed hit points 10 + 2 then 6 + 2 a level = 44).
(function () {
  "use strict";
  const { animate, createTimeline, stagger } = window.anime;
  const X = window.EXCERPTS;
  const still = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  const $ = (s, root = document) => root.querySelector(s);
  const $$ = (s, root = document) => Array.from(root.querySelectorAll(s));
  const clamp = (v, a, b) => Math.min(b, Math.max(a, v));
  const signed = (n) => (n < 0 ? "−" + Math.abs(n) : "+" + n);

  // ── Code: a small highlighter (C++ and JSON) and a renderer with line numbers, marks and anchors ──
  const esc = (s) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
  const KEYWORDS = new Set("auto bool break case const continue double else false for if int long nullptr return static std struct true void null".split(" "));
  const TOKENS = /(\/\/.*$)|("(?:[^"\\]|\\.)*")|(\b\d+(?:\.\d+)?\b)|([A-Za-z_]\w*)/g;
  function highlight(line) {
    let out = "", last = 0, m;
    TOKENS.lastIndex = 0;
    while ((m = TOKENS.exec(line))) {
      out += esc(line.slice(last, m.index));
      const [t, comment, str, num, word] = m;
      if (comment) out += '<span class="c">' + esc(t) + "</span>";
      else if (str) out += '<span class="s">' + esc(t) + "</span>";
      else if (num) out += '<span class="n">' + t + "</span>";
      else if (word && KEYWORDS.has(word)) out += '<span class="k">' + t + "</span>";
      else out += esc(t);
      last = m.index + t.length;
    }
    return out + esc(line.slice(last));
  }
  // lines: array of strings; opts: { first: number of the first line, marks: [substring], anchors: {substring: id}, more: text }
  function renderCode(pre, lines, opts = {}) {
    const first = opts.first || 1, marks = opts.marks || [], anchors = opts.anchors || {};
    pre.innerHTML = lines.map((l, i) => {
      const mark = marks.some((m) => l.includes(m)) ? " hl" : "";
      const anchor = Object.keys(anchors).find((k) => l.includes(k));
      return '<span class="ln' + mark + '" data-n="' + (first + i) + '"' + (anchor ? ' data-anchor="' + anchors[anchor] + '"' : "") + ">" +
        (highlight(l) || " ") + "</span>";
    }).join("") + (opts.more ? '<span class="ln more" data-n="">' + esc(opts.more) + "</span>" : "");
    return $$(".ln", pre);
  }
  function showExcerpt(device, key, marks) {
    const x = X[key];
    const pre = $("[data-panel]", device);
    pre.classList.toggle("no-n", x.kind !== "code");   // a pack file is one long line: its records have no line numbers to show
    const lines = renderCode(pre, x.code.split("\n"), { first: x.start || 1, marks });
    $("[data-panel-path]", device).textContent = x.kind === "code" ? x.file + ":" + x.start + "-" + x.end : x.file + " → " + x.record;
    const link = $("[data-panel-link]", device);
    link.href = x.url;
    const marked = lines.find((l) => l.classList.contains("hl"));
    if (marked) pre.scrollTop = Math.max(0, marked.offsetTop - pre.clientHeight / 3);
    if (!still) animate(lines, { opacity: [0, 1], translateX: [-6, 0], duration: 260, delay: stagger(12, { start: 0 }), ease: "outQuad" });
  }
  $$("[data-link]").forEach((a) => {
    const x = X[a.dataset.link];
    a.href = x.url;
    a.textContent = x.kind === "code" ? x.file.split("/").pop() + ":" + x.start + "-" + x.end : x.file.split("/").pop();
  });

  // ── Sound: off by default; soft clicks for controls, a clatter for rolls (WebAudio, no files) ──
  let audio = null, soundOn = false;
  const soundButton = $(".sound");
  try { soundOn = localStorage.getItem("grimoire-sound") === "on"; } catch (e) { /* storage can be blocked */ }
  const setSound = (on) => {
    soundOn = on;
    soundButton.setAttribute("aria-pressed", on);
    soundButton.textContent = on ? "Sound on" : "Sound off";
    try { localStorage.setItem("grimoire-sound", on ? "on" : "off"); } catch (e) { /* not kept, fine */ }
  };
  setSound(soundOn);
  soundButton.addEventListener("click", () => { setSound(!soundOn); if (soundOn) click(660); });
  function ctx() { if (!audio) audio = new (window.AudioContext || window.webkitAudioContext)(); return audio; }
  function click(freq = 520) {
    if (!soundOn) return;
    const a = ctx(), o = a.createOscillator(), g = a.createGain();
    o.frequency.value = freq; o.type = "triangle";
    g.gain.setValueAtTime(0.0001, a.currentTime);
    g.gain.exponentialRampToValueAtTime(0.12, a.currentTime + 0.005);
    g.gain.exponentialRampToValueAtTime(0.0001, a.currentTime + 0.09);
    o.connect(g).connect(a.destination); o.start(); o.stop(a.currentTime + 0.1);
  }
  function rattle() {
    if (!soundOn) return;
    const a = ctx();
    for (let i = 0; i < 6; i++) {
      const t = a.currentTime + i * 0.055 + Math.random() * 0.02, len = 0.035;
      const buf = a.createBuffer(1, Math.floor(a.sampleRate * len), a.sampleRate), d = buf.getChannelData(0);
      for (let j = 0; j < d.length; j++) d[j] = (Math.random() * 2 - 1) * Math.pow(1 - j / d.length, 3);
      const src = a.createBufferSource(), f = a.createBiquadFilter(), g = a.createGain();
      src.buffer = buf; f.type = "bandpass"; f.frequency.value = 1800 + Math.random() * 1600; g.gain.value = 0.5 * (1 - i / 7);
      src.connect(f).connect(g).connect(a.destination); src.start(t);
    }
  }
  const roll = (n, sides) => { let s = 0; for (let i = 0; i < n; i++) s += 1 + Math.floor(Math.random() * sides); return s; };

  // ── The dissection ──
  const dissect = $("#dissect"), pin = $(".pin", dissect), scene = $(".scene", dissect), stack = $(".stack", dissect);
  const layers = $$(".layer", stack), caps = $$(".cap", dissect), svg = $(".leaders", dissect);

  const FILE = [
    "{",
    '  "entity": {',
    '    "identity": { "name": "Bram Holt", "level": 5,',
    '      "raceId": "human_2024", "classId": "fighter_2024",',
    '      "backgroundId": "soldier_2024" },',
    '    "inventory": { "equipped": [',
    '      { "itemId": "chain_mail", "quantity": 1 },',
    '      { "itemId": "shield", "quantity": 1 },',
    '      { "itemId": "longsword", "quantity": 1 } ] }',
    "  }",
    "}",
  ];
  renderCode($("[data-render='file']"), FILE, { anchors: { '"chain_mail"': "f-chain", '"shield"': "f-shield" } });

  // the two pack records, with only the members the armour class reads
  const brief = (key) => {
    const r = JSON.parse(X[key].code);
    return { id: r.id, features: r.features.map((f) => ({ name: f.name, effects: f.effects.map((e) => ({ type: e.type, operation: e.operation, value: e.value })) })) };
  };
  const packLines = [];
  ["chainMail", "shield"].forEach((key) => {   // each record in three lines, so both fit in view
    const r = brief(key), f = r.features[0], e = f.effects[0];
    packLines.push('{ "id": ' + JSON.stringify(r.id) + ",");
    packLines.push('  "features": [{ "name": ' + JSON.stringify(f.name) + ",");
    packLines.push('    "effects": [{ "type": ' + JSON.stringify(e.type) + ', "operation": ' + JSON.stringify(e.operation) + ', "value": ' + e.value + " }] }] }");
  });
  const packCode = renderCode($("[data-render='pack']"), packLines);
  // anchor the first "value" line of each record
  let seenValue = 0;
  packCode.forEach((ln) => { if (ln.textContent.includes('"value"')) { ln.dataset.anchor = seenValue === 0 ? "p-chain" : "p-shield"; seenValue++; } });

  const ac = X.armorClass, acLines = ac.code.split("\n");
  const cut = acLines.findIndex((l) => l.includes("const double ac = applyScale"));
  renderCode($("[data-render='engine']"), acLines.slice(0, cut + 1), {
    first: ac.start,
    anchors: { "selectBestAcFormula(all": "c-formula", 'resolveForTarget("ac", acEffects)': "c-bonus", "const double ac = applyScale": "c-sum" },
    more: "    … the rest explains the number: " + ac.file.split("/").pop() + ":" + ac.start + "-" + ac.end,
  });

  const LEADERS = [
    { id: "ac", label: "Armour Class 18", at: [0.16, 0.26] },
    { id: "f-chain", label: "what he wears", at: [0.36, 0.46] },
    { id: "f-shield", label: "and a shield", at: [0.4, 0.5] },
    { id: "p-chain", label: "base_ac_formula: 16", at: [0.56, 0.66] },
    { id: "p-shield", label: "stat_modifier: +2", at: [0.6, 0.7] },
    { id: "c-formula", label: "picks the best armour", at: [0.74, 0.82] },
    { id: "c-bonus", label: "adds every bonus", at: [0.77, 0.85] },
    { id: "c-sum", label: "16 + 2 = 18", at: [0.8, 0.88] },
  ];
  const NS = "http://www.w3.org/2000/svg";
  LEADERS.forEach((l) => {
    l.g = document.createElementNS(NS, "g");
    l.path = document.createElementNS(NS, "path");
    l.dot = document.createElementNS(NS, "circle");
    l.dot.setAttribute("r", "3");
    l.bg = document.createElementNS(NS, "rect");
    l.bg.setAttribute("class", "label-bg");
    l.text = document.createElementNS(NS, "text");
    l.text.textContent = l.label;
    l.g.append(l.path, l.dot, l.bg, l.text);
    svg.append(l.g);
  });

  // what the timeline moves: the tilt of the stack, how far each layer has come out, and the end's light drawing
  const S = { rx: 0, ry: 0, o1: 0, o2: 0, o3: 0, blue: 0 };
  const STEP = { x: 110, y: 150, z: 24 };   // each layer comes forward, lower and to the right, like a dealt card
  const tl = createTimeline({ autoplay: false, defaults: { ease: "inOutSine" } });
  const T = 1000;   // the timeline runs 0..1000, one unit per thousandth of the scroll
  tl.add(S, { rx: 16, ry: -26, duration: 160 }, 110)
    .add(S, { o1: 1, duration: 150 }, 200)
    .add($$(".ln", layers[1]), { opacity: [0, 1], translateX: [-8, 0], duration: 40, delay: stagger(7) }, 260)
    .add(S, { o2: 1, duration: 150 }, 400)
    .add($$(".ln", layers[2]), { opacity: [0, 1], translateX: [-8, 0], duration: 40, delay: stagger(4) }, 460)
    .add(S, { o3: 1, duration: 150 }, 600)
    .add($$(".ln", layers[3]), { opacity: [0, 1], translateX: [-8, 0], duration: 40, delay: stagger(4) }, 650)
    .add(S, { rx: 10, ry: -18, duration: 120 }, 800)
    .add(S, { blue: 1, duration: 80 }, 900)
    .add(S, { o1: 1, duration: T - 980 }, 980);   // pads the timeline to T

  // the view pulls back as the layers come out: the stack's real outline is measured collapsed and fully spread, and the scale and
  // centring follow the spread between the two
  let sceneW = 800, sceneH = 600, ends = null;
  function place(rx, ry, depths, fit, tx, ty) {
    // at rest the card is read: flat, sized by zoom (the text is laid out at that size, not stretched) and on whole pixels, so it is sharp;
    // zoom scales the offset too, as scale() does below
    const flat = !rx && !ry && depths.every((d) => !d);
    stack.style.transformStyle = flat ? "flat" : "";
    stack.style.zoom = flat ? fit : "";
    stack.style.transform = flat
      ? "translate(" + Math.round(tx * fit) / fit + "px," + Math.round(ty * fit) / fit + "px)"
      : "scale(" + fit + ") translate(" + tx + "px," + ty + "px) rotateX(" + rx + "deg) rotateY(" + ry + "deg)";
    layers.forEach((layer, i) => {
      layer.style.transform = flat ? "none" : "translate3d(" + depths[i] * STEP.x + "px," + depths[i] * STEP.y + "px," + (depths[i] * STEP.z + i) + "px)";
    });
  }
  function outline() {
    const s = scene.getBoundingClientRect();
    let l = Infinity, t = Infinity, r = -Infinity, b = -Infinity;
    layers.forEach((layer) => { const q = layer.getBoundingClientRect(); l = Math.min(l, q.left); t = Math.min(t, q.top); r = Math.max(r, q.right); b = Math.max(b, q.bottom); });
    return { w: r - l, h: b - t, dx: (l + r) / 2 - (s.left + s.width / 2), dy: (t + b) / 2 - (s.top + s.height / 2) };
  }
  function measure() {
    const r = scene.getBoundingClientRect();
    sceneW = r.width; sceneH = r.height;
    place(0, 0, [0, 0, 0, 0], 1, 0, 0);
    const closed = outline();
    place(16, -26, [0, 1, 2, 3], 1, 0, 0);
    const open = outline();
    ends = { closed, open };
  }
  function renderStack() {
    const span = S.o1 + S.o2 + S.o3, k = span / 3;
    const mix = (key) => ends.closed[key] + (ends.open[key] - ends.closed[key]) * k;
    const fit = clamp(Math.min(sceneW * 0.9 / mix("w"), sceneH * 0.86 / mix("h")), 0.3, 1.25);
    let depth = 0;
    const depths = layers.map((layer, i) => (depth += i === 0 ? 0 : [S.o1, S.o2, S.o3][i - 1]));
    place(S.rx, S.ry, depths, fit, -mix("dx"), -mix("dy"));
    const outs = [0, S.o1, S.o2 * S.o1, S.o3 * S.o2 * S.o1];
    layers.forEach((layer, i) => {
      layer.style.opacity = i === 0 ? 1 : clamp(outs[i] * 3, 0, 1);
      layer.style.zIndex = i;
    });
    dissect.style.setProperty("--blue", S.blue.toFixed(3));
  }
  function drawLeaders(p) {
    const box = pin.getBoundingClientRect(), sceneBox = scene.getBoundingClientRect();
    svg.setAttribute("viewBox", "0 0 " + box.width + " " + box.height);
    let lastRightY = -Infinity;
    LEADERS.forEach((l) => {
      const t = clamp((p - l.at[0]) / (l.at[1] - l.at[0]), 0, 1);
      const el = stack.querySelector("[data-anchor='" + l.id + "']");
      if (!el || t <= 0) { l.g.style.display = "none"; return; }
      l.g.style.display = "";
      const r = el.getBoundingClientRect();
      const ax = (l.side === "left" ? r.left : Math.min(r.left + 60, r.right)) - box.left, ay = r.top + r.height / 2 - box.top;
      let lx, ly = ay - 18;
      if (l.side === "left") { lx = Math.max(8, sceneBox.left - box.left - 4); }
      else { lx = sceneBox.right - box.left - 12; ly = Math.max(ly, lastRightY + 22); lastRightY = ly; }
      const kx = l.side === "left" ? lx + 150 : lx - 150;
      const d = "M" + ax + "," + ay + " L" + kx + "," + ly + " L" + lx + "," + ly;
      const len = Math.hypot(kx - ax, ly - ay) + Math.abs(lx - kx);
      l.path.setAttribute("d", d);
      l.path.style.strokeDasharray = len;
      l.path.style.strokeDashoffset = len * (1 - t);
      l.dot.setAttribute("cx", ax); l.dot.setAttribute("cy", ay);
      l.text.setAttribute("text-anchor", l.side === "left" ? "start" : "end");
      l.text.setAttribute("x", lx); l.text.setAttribute("y", ly - 6);
      const w = l.text.getComputedTextLength ? l.text.getComputedTextLength() : 100;
      l.bg.setAttribute("x", l.side === "left" ? lx - 3 : lx - w - 3); l.bg.setAttribute("y", ly - 18);
      l.bg.setAttribute("width", w + 6); l.bg.setAttribute("height", 16);
      l.text.style.opacity = l.bg.style.opacity = clamp(t * 2 - 1, 0, 1);
    });
  }
  let activeCap = -1;
  function showCaption(p) {
    let idx = 0;
    caps.forEach((c, i) => { if (p >= parseFloat(c.dataset.at)) idx = i; });
    if (idx === activeCap) return;
    caps.forEach((c, i) => {
      c.classList.toggle("on", i === idx);
      animate(c, { opacity: i === idx ? 1 : 0, translateY: i === idx ? 0 : (i < idx ? -14 : 14), duration: 420, ease: "outQuad" });
    });
    if (activeCap >= 0) click(300 + idx * 60);
    activeCap = idx;
  }
  function progress() {
    const r = dissect.getBoundingClientRect();
    return clamp(-r.top / Math.max(1, r.height - window.innerHeight), 0, 1);
  }
  function frame() {
    const p = still ? 0.89 : progress();
    tl.seek(p * T);
    renderStack();
    drawLeaders(p);
    if (!still) showCaption(p);
  }
  let queued = false;
  const onScroll = () => { if (!queued) { queued = true; requestAnimationFrame(() => { queued = false; frame(); ticks(); }); } };
  if (still) {
    dissect.classList.add("still");
    caps.forEach((c) => c.classList.add("on"));
  }
  measure();
  frame();
  window.addEventListener("scroll", onScroll, { passive: true });
  window.addEventListener("resize", () => { measure(); frame(); });
  // the d20 on the sheet turns over now and then, as dice do
  if (!still) {
    const die = $(".die", stack);
    setInterval(() => {
      if (progress() > 0.15) return;
      const n = 1 + Math.floor(Math.random() * 20);
      animate(die, { rotate: "+=360", duration: 700, ease: "outBack", onComplete: () => { die.textContent = n; } });
    }, 2600);
  }

  // ── Progress ticks ──
  const tickBox = $(".ticks");
  for (let i = 0; i < 40; i++) tickBox.append(document.createElement("i"));
  const tickEls = $$("i", tickBox);
  function ticks() {
    const p = window.scrollY / Math.max(1, document.documentElement.scrollHeight - window.innerHeight);
    tickEls.forEach((t, i) => t.classList.toggle("on", i / tickEls.length <= p));
  }
  ticks();

  // ── Shared state: Bram, as chapters 2 and 3 change him ──
  const bram = { str: 16, dex: 12, armour: "chain", shield: true, hp: 44, maxHp: 44, wind: 3, cap: 20, brew: null, brewLeft: 0 };
  const mod = (score) => Math.floor((score - 10) / 2);
  const PB = 3;   // proficiencyBonusForLevel(5) = ceil(1 + 5 / 4)
  const ARMOUR = { none: { label: "None" }, leather: { label: "Leather", key: "leather" }, chain: { label: "Chain mail", key: "chainMail" } };
  function derive() {
    const m = mod(bram.str), dexMod = mod(bram.dex);
    let ac, acWhy;
    if (bram.armour === "chain") { ac = 16; acWhy = "Chain mail 16"; }
    else if (bram.armour === "leather") { ac = 11 + dexMod; acWhy = "Leather Armor 11, Dexterity modifier " + signed(dexMod); }
    else { ac = 10 + dexMod; acWhy = "Base 10, Dexterity modifier " + signed(dexMod); }
    if (bram.shield) { ac += 2; acWhy += ", Shield +2"; }
    return {
      mod: { v: m, show: signed(m), why: "(" + bram.str + " − 10) / 2, rounded down" },
      skill: { v: m + PB, show: signed(m + PB), why: "Strength " + signed(m) + ", proficiency +" + PB },
      save: { v: m + PB, show: signed(m + PB), why: "Strength " + signed(m) + ", proficiency +" + PB },
      attack: { v: m + PB, show: signed(m + PB), why: "1d8 " + signed(m) + " slashing" },
      ac: { v: ac, show: String(ac), why: acWhy },
      hp: { v: bram.hp, show: bram.hp + " / " + bram.maxHp, why: "Max: 10 + 2 at level 1, then 6 + 2 for each of 4 levels" },
    };
  }

  // ── Chapter 2: the sheet's numbers ──
  const sheet = $("#sheet-demo");
  const TERM = { mod: "t-mod", skill: "t-skill", save: "t-save", attack: "t-attack", ac: "t-ac", hp: null };
  let last = derive();
  function paintSheet(changedBy) {
    const now = derive();
    Object.entries(now).forEach(([key, val]) => {
      const cell = $("[data-cell='" + key + "']", sheet), b = $("b", cell);
      $("small", cell).textContent = val.why;
      const before = last[key].v;
      if (key === "hp") {
        b.textContent = val.show;
        $(".bar > div", cell).style.width = (100 * bram.hp / bram.maxHp) + "%";
      } else if (before !== val.v && !still) {
        const o = { v: before };
        animate(o, { v: val.v, duration: 450, ease: "outExpo", modifier: Math.round, onUpdate: () => { b.textContent = key === "ac" ? String(o.v) : signed(o.v); } });
      } else {
        b.textContent = val.show;
      }
      if (changedBy && before !== val.v) light(cell, TERM[key]);
    });
    last = now;
    $("[data-out='str']", sheet).textContent = bram.str;
    $("[data-out='wind']", sheet).textContent = bram.wind;
    $("[data-act='wind']", sheet).disabled = bram.wind === 0 || bram.hp === bram.maxHp;
    paintBrewButton();
  }
  function light(cell, termClass) {
    const targets = [cell].concat(termClass ? $$("." + termClass) : []);
    targets.forEach((t) => t.classList.add("lit"));
    clearTimeout(cell._lit);
    cell._lit = setTimeout(() => targets.forEach((t) => t.classList.remove("lit")), 1400);
    if (!still) animate(cell, { scale: [1.04, 1], duration: 500, ease: "outElastic(1, .6)" });
  }
  const armourSeg = $("[data-group='armour']", sheet);
  Object.entries(ARMOUR).forEach(([id, a]) => {
    const b = document.createElement("button");
    b.type = "button"; b.textContent = a.label; b.dataset.id = id;
    b.setAttribute("aria-pressed", id === bram.armour);
    b.addEventListener("click", () => {
      bram.armour = id; click(560);
      $$("button", armourSeg).forEach((x) => x.setAttribute("aria-pressed", x === b));
      paintSheet(true);
      showExcerpt(sheet, a.key && id !== "none" ? a.key : "armorClass", a.key ? ['"value"', "formulaAbilities"] : ["10 + dexMod"]);
      $(".log", sheet).textContent = id === "none" ? "No armour: deriveArmorClass falls back to 10 + Dexterity." : "The pack record for " + a.label.toLowerCase() + ": its effect is what the engine reads.";
    });
    armourSeg.append(b);
  });
  $("[data-in='shield']", sheet).addEventListener("change", (e) => {
    bram.shield = e.target.checked; click(560);
    paintSheet(true);
    showExcerpt(sheet, "armorClass", ['resolveForTarget("ac", acEffects)', "const double ac = applyScale"]);
    $(".log", sheet).textContent = bram.shield ? "The shield's +2 is a bonus: resolveForTarget adds it after the armour." : "Without the shield, there is no bonus to add.";
  });
  const strIn = $("[data-in='str']", sheet);
  strIn.addEventListener("input", () => {
    bram.str = Number(strIn.value);
    paintSheet(true);
    click(380 + bram.str * 10);
  });
  strIn.addEventListener("change", () => {
    showExcerpt(sheet, "skillBonus", ["const double base ="]);
    $(".log", sheet).textContent = "abilityModifier(" + bram.str + ") = " + mod(bram.str) + "; skillBonus adds the proficiency bonus, " + PB + ".";
  });
  $("[data-act='hit']", sheet).addEventListener("click", () => {
    bram.hp = Math.max(0, bram.hp - 7); click(220);
    $(".log", sheet).textContent = bram.hp === 0 ? "Bram drops to 0 hit points." : "7 damage: " + bram.hp + " of " + bram.maxHp + " left.";
    paintSheet(true);
  });
  $("[data-act='wind']", sheet).addEventListener("click", () => {
    const r = roll(1, 10), heal = r + 5;
    bram.hp = Math.min(bram.maxHp, bram.hp + heal); bram.wind--; rattle();
    $(".log", sheet).textContent = "Second Wind: 1d10 rolled " + r + ", + 5 (fighter level) = " + heal + " back.";
    paintSheet(true);
  });
  $("[data-act='rest']", sheet).addEventListener("click", () => {
    bram.wind = Math.min(3, bram.wind + 1);
    if (bram.brew && bram.brew.recharge === "short_rest") bram.brewLeft = bram.brew.uses;
    click(440);
    $(".log", sheet).textContent = "Short rest: Second Wind gets one use back" + (bram.brew ? (bram.brew.recharge === "short_rest" ? ", " + bram.brew.name + " gets all of its." : "; " + bram.brew.name + " waits for a long rest.") : ".");
    showExcerpt(sheet, "hitPoints", ['rules.hpMode == "fixed"']);
    paintSheet(true);
  });
  // the homebrew ability from chapter 3, once built, is a button here
  const brewButton = document.createElement("button");
  brewButton.type = "button";
  brewButton.hidden = true;
  $(".actions-row", sheet).append(brewButton);
  brewButton.addEventListener("click", () => {
    const b = bram.brew;
    if (!b || bram.brewLeft <= 0) return;
    bram.brewLeft--;
    let text = b.name + ": used (" + bram.brewLeft + " left).";
    if (b.heal) {
      const [n, sides] = b.heal.split("d").map(Number), r = roll(n, sides);
      bram.hp = Math.min(bram.maxHp, bram.hp + r); rattle();
      text = b.name + ": " + b.heal + " rolled " + r + ", healed (" + bram.brewLeft + " left).";
    } else click(500);
    $(".log", sheet).textContent = text;
    paintSheet(true);
  });
  function paintBrewButton() {
    const b = bram.brew;
    brewButton.hidden = !b;
    if (!b) return;
    brewButton.textContent = b.name + " (" + bram.brewLeft + ")";
    brewButton.disabled = bram.brewLeft === 0;
  }
  paintSheet(false);
  showExcerpt(sheet, "armorClass", ["selectBestAcFormula(all", 'resolveForTarget("ac", acEffects)']);

  // ── Chapter 1: creating a character ──
  const builder = $("#builder-demo");
  const pick = { species: "human", class: "fighter", background: "soldier" };
  const OPTIONS = { species: ["human", "dwarf", "elf", "halfling"], class: ["fighter", "rogue", "wizard"], background: ["soldier", "criminal", "sage", "acolyte"] };
  const record = (key) => JSON.parse(X[key].code);
  const words = (id) => id.replace(/_2024$/, "").split("_").map((w) => w[0].toUpperCase() + w.slice(1)).join(" ");
  const ABIL = { str: "Strength", dex: "Dexterity", con: "Constitution", int: "Intelligence", wis: "Wisdom", cha: "Charisma" };
  function paintSummary() {
    const sp = record(pick.species), cl = record(pick.class), bg = record(pick.background);
    const rows = [
      ["Hit points at level 1", cl.hitDie + " + 2 = " + (cl.hitDie + 2)],
      ["Saving throws", (cl.savingThrows || []).map((a) => ABIL[a]).join(", ")],
      ["Armour training", (cl.armorProfs || []).length ? cl.armorProfs.join(", ") : "none"],
      [sp.name + " traits", sp.features.map((f) => f.name).join(", ")],
      [bg.name + " origin feat", bg.originFeat ? words(bg.originFeat) : "none"],
    ];
    const box = $(".summary", builder);
    box.innerHTML = "";
    rows.forEach(([k, v]) => {
      const d = document.createElement("div"), s = document.createElement("span"), b = document.createElement("b");
      s.textContent = k; b.textContent = v; d.append(s, b); box.append(d);
    });
    if (!still) animate($$("div", box), { opacity: [0.3, 1], translateY: [6, 0], duration: 360, delay: stagger(40), ease: "outQuad" });
  }
  Object.entries(OPTIONS).forEach(([group, ids]) => {
    const seg = $("[data-group='" + group + "']", builder);
    ids.forEach((id) => {
      const b = document.createElement("button");
      b.type = "button"; b.textContent = record(id).name; b.setAttribute("aria-pressed", pick[group] === id);
      b.addEventListener("click", () => {
        pick[group] = id; click(600);
        $$("button", seg).forEach((x) => x.setAttribute("aria-pressed", x === b));
        paintSummary();
        showExcerpt(builder, id, group === "class" ? ['"hitDie"', '"savingThrows"'] : group === "background" ? ['"originFeat"'] : ['"name"']);
      });
      seg.append(b);
    });
  });
  paintSummary();
  showExcerpt(builder, "fighter", ['"hitDie"', '"savingThrows"']);

  // ── Chapter 3: a homebrew build ──
  const brew = $("#brew-demo");
  const form = { name: "Iron Resolve", uses: 2, recharge: "short_rest", action: "bonus_action", heal: "1d6" };
  const FIELDS = {
    uses: [[1, "1"], [2, "2"], [3, "3"]],
    recharge: [["short_rest", "Short rest"], ["long_rest", "Long rest"]],
    action: [["action", "Action"], ["bonus_action", "Bonus action"], ["reaction", "Reaction"]],
    heal: [["", "Nothing"], ["1d6", "1d6"], ["2d6", "2d6"], ["1d10", "1d10"]],
  };
  const MARK = { name: ["const std::string resourceId"], uses: ['pool["maximum"]', "maxUses"], recharge: ['pool["recharge"]'], action: ['activation["actionType"]'], heal: ['base["abilityEffects"]', "healDice"] };
  const toId = (s) => s.toLowerCase().replace(/[^a-z0-9]+/g, "_").replace(/^_+|_+$/g, "") || "ability";
  function compile() {
    const fid = "my_feature_" + toId(form.name);
    const feature = {
      id: fid, name: form.name, passive: false, effects: [],
      activation: { actionType: form.action, resourceCost: { resourceId: fid + "_pool", quantity: 1 }, range: "self", target: "self", requiresSave: null },
      abilityEffects: form.heal ? [{ type: "heal", dice: form.heal }] : [],
    };
    const resource = { resourceId: fid + "_pool", name: form.name, maximum: form.uses, recharge: form.recharge };
    return { feature, resource };
  }
  function paintBrew(changed) {
    const out = compile();
    renderCode($("[data-panel-record]", brew), JSON.stringify(out, null, 2).split("\n"), {
      marks: changed === "heal" ? ['"heal"', '"dice"'] : changed === "uses" ? ['"maximum"'] : changed === "recharge" ? ['"recharge"'] : changed === "action" ? ['"actionType"'] : changed === "name" ? ['"name"', '"id"'] : [],
    });
    const card = $(".card-out", brew);
    const actionText = FIELDS.action.find(([v]) => v === form.action)[1];
    card.innerHTML = '<div class="card"><strong></strong><span class="meta"></span><span class="pips"></span></div><p class="note"></p>';
    $("strong", card).textContent = form.name || "Unnamed";
    $(".meta", card).textContent = actionText + (form.heal ? ", heals " + form.heal : "") + ", back on a " + (form.recharge === "short_rest" ? "short" : "long") + " rest";
    $(".pips", card).textContent = "●".repeat(form.uses);
    $(".note", card).textContent = "It is on Bram's sheet now: chapter 2 has a button for it.";
    bram.brew = { name: form.name || "Unnamed", uses: form.uses, recharge: form.recharge, heal: form.heal };
    bram.brewLeft = form.uses;
    paintBrewButton();
    if (changed) {
      showExcerpt(brew, "resourceAbility", MARK[changed] || []);
      if (!still) animate($(".card", card), { scale: [0.96, 1], duration: 450, ease: "outBack" });
    }
  }
  Object.entries(FIELDS).forEach(([key, opts]) => {
    const seg = $("[data-group='" + key + "']", brew);
    opts.forEach(([value, label]) => {
      const b = document.createElement("button");
      b.type = "button"; b.textContent = label; b.setAttribute("aria-pressed", form[key] === value);
      b.addEventListener("click", () => {
        form[key] = value; click(620);
        $$("button", seg).forEach((x) => x.setAttribute("aria-pressed", x === b));
        paintBrew(key);
      });
      seg.append(b);
    });
  });
  $("[data-in='name']", brew).addEventListener("input", (e) => { form.name = e.target.value.trim(); paintBrew("name"); });
  $("[data-in='cap30']", brew).addEventListener("change", (e) => {
    bram.cap = e.target.checked ? 30 : 20;
    strIn.max = String(bram.cap);
    if (bram.str > bram.cap) { bram.str = bram.cap; strIn.value = String(bram.cap); }
    click(500);
    paintSheet(true);
    $(".log", sheet).textContent = bram.cap === 30 ? "House rule on: Strength can go to 30. At 30, the modifier is +10." : "Back to the usual cap of 20.";
  });
  paintBrew(null);
  showExcerpt(brew, "resourceAbility", ['pool["maximum"]']);

  // ── Chapter 4: the parts, with where they live ──
  const PARTS = [
    ["armorClass", "Armour Class", "Picks the best armour formula, adds every bonus, and keeps the explanation the sheet shows."],
    ["bestFormula", "The best armour formula", "Works out each armour, natural armour or unarmoured defence the character has, and keeps the highest."],
    ["modifiers", "Modifiers and proficiency", "An ability modifier, and the proficiency bonus for a level."],
    ["skillBonus", "Skill bonus", "The ability modifier, the proficiency bonus when trained (twice with expertise), and any other bonus."],
    ["hitPoints", "Hit points per level", "The first level takes the whole die; later ones the table's choice: fixed, rolled or the maximum."],
    ["resourceAbility", "A homebrew ability with uses", "What the homebrew builder writes for an ability with its own pool of uses."],
    ["chainMail", "Chain mail, in the free rules pack", "A record with one effect: a base Armour Class of 16."],
    ["fighter", "The fighter, in the 2024 rules pack", "Hit die, saving throws and training, read by the Builder."],
  ];
  const list = $(".hood .parts");
  PARTS.forEach(([key, title, text]) => {
    const x = X[key], li = document.createElement("li"), s = document.createElement("strong"), p = document.createElement("span"), a = document.createElement("a");
    s.textContent = title; p.textContent = " " + text + " ";
    a.href = x.url; a.textContent = x.kind === "code" ? x.file + ":" + x.start + "-" + x.end : x.file + " (" + x.record + ")";
    li.append(s, p, document.createElement("br"), a);
    list.append(li);
  });
})();
