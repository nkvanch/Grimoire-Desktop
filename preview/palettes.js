// Palette trial: with ?palettes in the address, or on the testers' copy (window.GRIMOIRE_TRIAL, set by make_preview.py), a picker sets
// the page's colour roles (60-30-10) from one of the palettes below. Otherwise this file does nothing, and the page keeps the colours in
// style.css. Remove it once a palette is chosen.
(function () {
  "use strict";
  const params = new URLSearchParams(location.search);
  const trial = Boolean(window.GRIMOIRE_TRIAL);
  if (!params.has("palettes") && !trial) return;
  // the pick follows the tester from page to page (this browser only; nothing is sent anywhere)
  const KEY = "grimoire-palette-trial";
  let kept = {};
  try { kept = JSON.parse(localStorage.getItem(KEY) || "{}"); } catch (e) { kept = {}; }

  // roles: base 60%, surface 25%, primary 10%, accent 5%, ink and text everywhere
  const P = {
    v1: { name: "Indigo, coral (live)", swatch: ["3b3561", "dd7373", "51a3a3", "d1d1d1", "ead94c"],
      light: { base: "f3f3f4", surface: "ffffff", line: "d1d1d1", primary: "dd7373", "primary-hover": "e88d8d", "primary-text": "a8474a", "on-primary": "221e3a", accent: "51a3a3", focus: "3d8a8a", ink: "3b3561", text: "2b2645", muted: "5a5576", select: "ead94c" },
      dark: { base: "1c1a24", surface: "262331", line: "3d394d", primary: "e58a8a", "primary-hover": "eda3a3", "primary-text": "eb9c9c", "on-primary": "1c1a24", accent: "6bb8b8", focus: "6bb8b8", ink: "ecebf3", text: "dcdae6", muted: "b5b1c8", select: "ead94c" } },
    p2: { name: "Porcelain, cinnabar", swatch: ["fffffa", "515052", "000103", "333138", "ff312e"],
      light: { base: "f3f3ee", surface: "fffffa", line: "d6d5d2", primary: "ff312e", "primary-hover": "ff5a57", "primary-text": "c8201d", "on-primary": "000103", accent: "515052", focus: "333138", ink: "000103", text: "1c1b1f", muted: "515052", select: "ffd0cf" },
      dark: { base: "0b0b0d", surface: "1a191d", line: "333138", primary: "ff4a47", "primary-hover": "ff6e6b", "primary-text": "ff6e6b", "on-primary": "000103", accent: "8a898c", focus: "fffffa", ink: "fffffa", text: "e8e8e3", muted: "a7a6a9", select: "5a1a19" } },
    p3: { name: "Prussian, watermelon, gold", swatch: ["011936", "465362", "ed254e", "f9dc5c", "f4fffd"],
      light: { base: "eef4f4", surface: "f4fffd", line: "cfd9dc", primary: "ed254e", "primary-hover": "f14d6e", "primary-text": "b5163a", "on-primary": "ffffff", accent: "f9dc5c", focus: "465362", ink: "011936", text: "0d2440", muted: "465362", select: "f9dc5c" },
      dark: { base: "011936", surface: "0a2647", line: "22405f", primary: "ff3d63", "primary-hover": "ff6584", "primary-text": "ff7a93", "on-primary": "011936", accent: "f9dc5c", focus: "f9dc5c", ink: "f4fffd", text: "dde8ea", muted: "a3b3c2", select: "465362" } },
    p4: { name: "Onyx, grape, ash", swatch: ["090c08", "474056", "757083", "8a95a5", "b9c6ae"],
      light: { base: "eff1ec", surface: "f9faf7", line: "cfd3ca", primary: "474056", "primary-hover": "5b536c", "primary-text": "474056", "on-primary": "f9faf7", accent: "8a95a5", focus: "474056", ink: "090c08", text: "1d1f1c", muted: "625d70", select: "b9c6ae" },
      dark: { base: "0d100c", surface: "1a1c1f", line: "33303d", primary: "b9c6ae", "primary-hover": "ccd6c3", "primary-text": "c7d3bc", "on-primary": "090c08", accent: "8a95a5", focus: "b9c6ae", ink: "eef1ea", text: "d9ddd5", muted: "a19caf", select: "474056" } },
    p5: { name: "Ink, sea green, amber", swatch: ["011627", "fdfffc", "2ec4b6", "e71d36", "ff9f1c"],
      light: { base: "f1f5f7", surface: "fdfffc", line: "cdd8de", primary: "ff9f1c", "primary-hover": "ffb24d", "primary-text": "a65c00", "on-primary": "011627", accent: "2ec4b6", focus: "1a8c82", ink: "011627", text: "0d2233", muted: "4a5d6b", select: "ffd3a0" },
      dark: { base: "011627", surface: "0a2435", line: "1f3a4d", primary: "ff9f1c", "primary-hover": "ffb24d", "primary-text": "ffb24d", "on-primary": "011627", accent: "2ec4b6", focus: "2ec4b6", ink: "fdfffc", text: "dfe7ea", muted: "9fb2bf", select: "7a1020" } },
    p6: { name: "Neon (no neutrals: base and ink derived)", swatch: ["04e762", "f5b700", "dc0073", "008bf8", "89fc00"],
      light: { base: "f4f5f7", surface: "ffffff", line: "d5d8de", primary: "008bf8", "primary-hover": "2a9ffa", "primary-text": "0063b8", "on-primary": "ffffff", accent: "dc0073", focus: "dc0073", ink: "10131a", text: "1b1f27", muted: "4f5663", select: "89fc00" },
      dark: { base: "0b0d12", surface: "161a22", line: "2a303b", primary: "f5b700", "primary-hover": "ffc933", "primary-text": "f5b700", "on-primary": "0b0d12", accent: "04e762", focus: "04e762", ink: "f4f6fa", text: "dfe3ea", muted: "9aa3b2", select: "dc0073" } },
    p7: { name: "Charcoal, sage, chartreuse", swatch: ["545454", "69747c", "6baa75", "84dd63", "cbff4d"],
      light: { base: "f0f2ee", surface: "fafbf8", line: "d2d6cf", primary: "6baa75", "primary-hover": "7fbb88", "primary-text": "3d7347", "on-primary": "1b1f1c", accent: "cbff4d", focus: "3d7347", ink: "2b2d2e", text: "2b2d2e", muted: "545454", select: "cbff4d" },
      dark: { base: "1d1f20", surface: "2a2d2f", line: "3d4245", primary: "84dd63", "primary-hover": "9be57f", "primary-text": "a6e88d", "on-primary": "1d1f20", accent: "cbff4d", focus: "cbff4d", ink: "eef1ec", text: "dadfd8", muted: "a2aab0", select: "545454" } },
  };

  const ids = Object.keys(P);
  let pick = P[params.get("palette")] ? params.get("palette") : P[kept.pick] ? kept.pick : "v1";
  let theme = ["light", "dark"].includes(params.get("theme")) ? params.get("theme") : ["light", "dark"].includes(kept.theme) ? kept.theme : "auto";
  const label = () => "Palette " + (ids.indexOf(pick) + 1) + " (" + P[pick].name + "), " + (theme === "auto" ? "system light/dark" : theme);
  const system = window.matchMedia("(prefers-color-scheme: dark)");

  const apply = () => {
    const mode = theme === "auto" ? (system.matches ? "dark" : "light") : theme;
    const roles = P[pick][mode], root = document.documentElement.style;
    Object.entries(roles).forEach(([k, v]) => root.setProperty("--" + k, "#" + v));
    // the "How it works" stage is always the palette's dark set
    const dark = P[pick].dark;
    [["stage", "base"], ["stage-surface", "surface"], ["stage-line", "line"], ["stage-text", "text"], ["stage-muted", "muted"]].forEach(([k, from]) => root.setProperty("--" + k, "#" + dark[from]));
    root.setProperty("color-scheme", mode);
    if (params.has("palettes")) {
      params.set("palette", pick);
      if (theme === "auto") params.delete("theme"); else params.set("theme", theme);
      history.replaceState(null, "", "?" + params.toString().replace("palettes=&", "palettes&").replace(/palettes=$/, "palettes") + location.hash);
    }
    try { localStorage.setItem(KEY, JSON.stringify({ pick, theme, folded })); } catch (e) { /* not kept between pages, fine */ }
    panel.querySelectorAll("[data-p]").forEach((b) => b.setAttribute("aria-pressed", b.dataset.p === pick));
    panel.querySelectorAll("[data-t]").forEach((b) => b.setAttribute("aria-pressed", b.dataset.t === theme));
    panel.querySelector(".palettes-now").textContent = label();
    window.dispatchEvent(new Event("palettechange"));
  };

  const panel = document.createElement("aside");
  panel.className = "palettes";
  panel.setAttribute("aria-label", "Palette trial");
  panel.innerHTML = '<div class="palettes-head"><p class="palettes-title">Palette trial</p><button type="button" class="palettes-fold" aria-expanded="true">Hide</button></div>' +
    '<div class="palettes-body"><div class="palettes-list"></div><div class="palettes-theme"></div>' +
    '<p class="palettes-now" aria-live="polite"></p><button type="button" class="palettes-copy">Copy my pick</button></div>';
  let folded = Boolean(kept.folded);
  const body = panel.querySelector(".palettes-body"), fold = panel.querySelector(".palettes-fold");
  const setFold = () => { body.hidden = folded; fold.textContent = folded ? "Show" : "Hide"; fold.setAttribute("aria-expanded", !folded); };
  fold.addEventListener("click", () => { folded = !folded; setFold(); apply(); });
  setFold();
  const copy = panel.querySelector(".palettes-copy");
  copy.addEventListener("click", async () => {
    const text = "Grimoire site: " + label();
    try { await navigator.clipboard.writeText(text); copy.textContent = "Copied: send it to the developer"; }
    catch (e) { copy.textContent = text; }
    setTimeout(() => { copy.textContent = "Copy my pick"; }, 2500);
  });
  const list = panel.querySelector(".palettes-list");
  Object.entries(P).forEach(([id, p], i) => {
    const b = document.createElement("button");
    b.type = "button";
    b.dataset.p = id;
    const chips = document.createElement("span");
    chips.className = "chips";
    p.swatch.forEach((hex) => { const c = document.createElement("i"); c.style.background = "#" + hex; chips.append(c); });
    b.append(chips, document.createTextNode(i + 1 + ". " + p.name));
    b.addEventListener("click", () => { pick = id; apply(); });
    list.append(b);
  });
  const themes = panel.querySelector(".palettes-theme");
  [["auto", "System"], ["light", "Light"], ["dark", "Dark"]].forEach(([id, label]) => {
    const b = document.createElement("button");
    b.type = "button";
    b.dataset.t = id;
    b.textContent = label;
    b.addEventListener("click", () => { theme = id; apply(); });
    themes.append(b);
  });
  const style = document.createElement("style");
  style.textContent = `
    .palettes { position: fixed; right: 12px; bottom: 12px; z-index: 20; width: min(300px, calc(100vw - 24px)); max-height: calc(100vh - 24px); overflow: auto;
      background: var(--surface); color: var(--text); border: 1px solid var(--line); border-radius: 8px; padding: 10px; font: 0.85rem/1.3 var(--sans);
      box-shadow: 0 10px 30px rgba(0,0,0,.25); }
    .palettes-head { display: flex; justify-content: space-between; align-items: center; gap: 8px; }
    .palettes-title { margin: 0; font-weight: 700; }
    .palettes-fold { padding: 2px 8px; border-color: var(--line) !important; }
    .palettes-body { margin-top: 6px; }
    .palettes-now { margin: 8px 0 6px; color: var(--muted); }
    .palettes-copy { width: 100%; padding: 6px; background: var(--primary) !important; color: var(--on-primary) !important; font-weight: 700 !important; }
    .palettes button { font: inherit; color: inherit; background: none; border: 1px solid transparent; border-radius: 6px; cursor: pointer; }
    .palettes-list button { display: flex; align-items: center; gap: 8px; width: 100%; text-align: left; padding: 5px 6px; }
    .palettes-list button[aria-pressed="true"], .palettes-theme button[aria-pressed="true"] { border-color: var(--primary); background: var(--base); }
    .chips { display: inline-flex; flex: none; }
    .chips i { width: 14px; height: 14px; border: 1px solid rgba(127,127,127,.4); margin-right: -1px; }
    .palettes-theme { display: flex; gap: 4px; margin-top: 8px; }
    .palettes-theme button { flex: 1; padding: 4px; border-color: var(--line); }`;
  document.head.append(style);
  document.body.append(panel);
  system.addEventListener("change", () => { if (theme === "auto") apply(); });
  apply();
})();
