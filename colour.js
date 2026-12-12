// The palette trial's colours (palettes.js shows them): the palettes, and the wheel that turns one of them to another main colour.
// Loaded only while the trial is on. Colours are worked in OKLCH (lightness, chroma, hue), where equal steps look equal, so turning a
// colour's hue keeps it as light as it was. Also a Node module, for colour.test.js.
(function (root) {
  "use strict";

  // roles: base 60%, surface 25%, primary 10%, accent 5%, ink and text everywhere
  const palettes = {
    v1: { name: "Indigo, coral (first site)", swatch: ["3b3561", "dd7373", "51a3a3", "d1d1d1", "ead94c"],
      light: { base: "f3f3f4", surface: "ffffff", line: "d1d1d1", primary: "dd7373", "primary-hover": "e88d8d", "primary-text": "a8474a", "on-primary": "221e3a", accent: "51a3a3", focus: "3d8a8a", ink: "3b3561", text: "2b2645", muted: "5a5576", select: "ead94c" },
      dark: { base: "1c1a24", surface: "262331", line: "3d394d", primary: "e58a8a", "primary-hover": "eda3a3", "primary-text": "eb9c9c", "on-primary": "1c1a24", accent: "6bb8b8", focus: "6bb8b8", ink: "ecebf3", text: "dcdae6", muted: "b5b1c8", select: "ead94c" } },
    p2: { name: "Porcelain, cinnabar (live)", swatch: ["fffffa", "515052", "000103", "333138", "ff312e"],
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
    v2: { name: "Red (second site)", swatch: ["5e2b26", "fa584d", "51a3a3", "d1d1d1", "ead94c"],
      light: { base: "f4f3f3", surface: "ffffff", line: "d1d1d1", primary: "fa584d", "primary-hover": "ff7e73", "primary-text": "c12323", "on-primary": "381814", accent: "51a3a3", focus: "3d8a8a", ink: "5e2b26", text: "431f1b", muted: "754f4a", select: "ead94c" },
      dark: { base: "241817", surface: "31211e", line: "4d3632", primary: "ff786d", "primary-hover": "ff9990", "primary-text": "ff9187", "on-primary": "241817", accent: "6bb8b8", focus: "6bb8b8", ink: "f3eae8", text: "e7d8d6", muted: "c9ada9", select: "ead94c" } },
  };

  // ── sRGB hex <-> OKLCH (Björn Ottosson's OKLab, in polar form) ──
  const toLinear = (c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
  const toGamma = (c) => (c <= 0.0031308 ? 12.92 * c : 1.055 * c ** (1 / 2.4) - 0.055);
  const channels = (hex) => [0, 2, 4].map((i) => toLinear(parseInt(hex.slice(i, i + 2), 16) / 255));

  function oklch(hex) {
    const [r, g, b] = channels(hex);
    const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    const A = 1.9779984951 * l - 2.428592205 * m + 0.4505937099 * s;
    const B = 0.0259040371 * l + 0.7827717662 * m - 0.808675766 * s;
    return { L: 0.2104542553 * l + 0.793617785 * m - 0.0040720468 * s, C: Math.hypot(A, B), h: ((Math.atan2(B, A) * 180) / Math.PI + 360) % 360 };
  }

  // linear sRGB of an OKLCH colour: below 0 or above 1 where sRGB cannot show it
  function linearRgb(L, C, h) {
    const A = C * Math.cos((h * Math.PI) / 180), B = C * Math.sin((h * Math.PI) / 180);
    const l = (L + 0.3963377774 * A + 0.2158037573 * B) ** 3;
    const m = (L - 0.1055613458 * A - 0.0638541728 * B) ** 3;
    const s = (L - 0.0894841775 * A - 1.291485548 * B) ** 3;
    return [4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
      -0.0041960863 * l - 0.7034186147 * m + 1.707614701 * s];
  }
  const showable = (rgb) => rgb.every((c) => c >= -1e-4 && c <= 1 + 1e-4);

  // the hex of an OKLCH colour; one sRGB cannot show gives up chroma, never lightness or hue, until it can
  function hex(L, C, h) {
    L = Math.min(1, Math.max(0, L));
    let rgb = linearRgb(L, C, h);
    if (!showable(rgb)) {
      let lo = 0, hi = C;
      for (let i = 0; i < 24; i++) { const mid = (lo + hi) / 2; if (showable(linearRgb(L, mid, h))) lo = mid; else hi = mid; }
      rgb = linearRgb(L, lo, h);
    }
    return rgb.map((c) => Math.round(toGamma(Math.min(1, Math.max(0, c))) * 255).toString(16).padStart(2, "0")).join("");
  }

  // WCAG 2 contrast of two hex colours, 1 to 21
  function contrast(a, b) {
    const [x, y] = [a, b].map((c) => { const [r, g, bl] = channels(c); return 0.2126 * r + 0.7152 * g + 0.0722 * bl; }).sort((p, q) => q - p);
    return (x + 0.05) / (y + 0.05);
  }

  // what must stay readable where the site uses it (style.css, how.css): [role, against these roles or "#hex" colours, WCAG contrast]
  const RULES = [
    ["text", ["base", "surface"], 4.5],
    ["ink", ["base", "surface"], 4.5],
    ["muted", ["base", "surface"], 4.5],
    ["primary-text", ["base", "surface"], 4.5],   // links and step numbers
    ["on-primary", ["primary"], 3],               // the button's large text (style.css .button)
    ["focus", ["base"], 3],                       // the focus ring
    ["select", ["#221e3a"], 4.5],                 // style.css ::selection writes this colour on the highlight
  ];
  const colourIn = (set, name) => (name.startsWith("#") ? name.slice(1) : set[name]);
  const failing = (set, [role, against, ratio]) => against.filter((a) => contrast(set[role], colourIn(set, a)) < ratio);

  // moves a role's lightness away from what it is read against until its rule holds, keeping its hue and chroma
  function fit(set, rule) {
    const role = rule[0], { C, h } = oklch(set[role]);
    let { L } = oklch(set[role]);
    for (let i = 0; i < 200 && failing(set, rule).length; i++) {
      const against = colourIn(set, failing(set, rule)[0]);
      L += oklch(set[role]).L >= oklch(against).L ? 0.005 : -0.005;
      if (L < 0 || L > 1) break;
      set[role] = hex(L, C, h);
    }
  }

  // the roles that turn with the main colour, and the neutrals that take its hue as their tint; the rest are the supporting colours
  const MAIN = ["primary", "primary-hover", "primary-text"];
  const NEUTRAL = ["base", "surface", "line", "ink", "text", "muted", "on-primary"];

  // where the wheel starts for a palette: its light set's main colour, exactly, so turning to it gives the palette back
  function start(palette) {
    const { C, h } = oklch(palette.light.primary);
    return { hue: h, chroma: C };
  }

  // a palette with its main colour (the light set's primary, as start() reads it) turned to `hue` at `chroma`. Both sets turn by the same
  // angle, so the main colours keep their places beside each other, and so do the supporting colours (accent, focus, select) when
  // `follow`, else they keep their own hue; the neutrals are tinted with the main colour's hue (the person's choice, 2026-12-05), as light
  // and as strong as they were. The main colours (and, when following, the supporting ones) take the new strength in proportion. Then
  // each rule is made to hold.
  function turn(palette, { hue, chroma, follow }) {
    const main = oklch(palette.light.primary);
    const angle = hue - main.h, strength = chroma / Math.max(main.C, 0.02);
    const out = {};
    for (const mode of ["light", "dark"]) {
      const from = palette[mode], set = {};
      for (const [role, value] of Object.entries(from)) {
        const strong = MAIN.includes(role) || (follow && !NEUTRAL.includes(role));
        if (!strong && !NEUTRAL.includes(role)) { set[role] = value; continue; }
        const c = oklch(value);
        set[role] = strong ? hex(c.L, c.C * strength, c.h + angle) : hex(c.L, c.C, hue);
      }
      RULES.forEach((rule) => fit(set, rule));
      out[mode] = set;
    }
    return out;
  }

  const api = { palettes, oklch, hex, contrast, RULES, NEUTRAL, failing, start, turn };
  if (typeof module === "object" && module.exports) module.exports = api;
  else root.GrimoireColour = api;
})(typeof window === "object" ? window : globalThis);
