// Palette trial: with ?palettes in the address, or on the testers' copy (window.GRIMOIRE_TRIAL, set by make_preview.py), a picker sets
// the page's colour roles (60-30-10) from one of the palettes in colour.js (loaded only then), and a wheel can turn the picked palette to
// another main colour. Otherwise this file does nothing, and the page keeps the colours in style.css. Remove both once a palette is chosen.
(function () {
  "use strict";
  const params = new URLSearchParams(location.search);
  if (!params.has("palettes") && !window.GRIMOIRE_TRIAL) return;
  const script = document.createElement("script");
  script.src = "colour.js";
  script.onload = () => trial(window.GrimoireColour);
  document.head.append(script);

  function trial({ palettes: P, start, turn }) {
    // the pick follows the tester from page to page (this browser only; nothing is sent anywhere)
    const KEY = "grimoire-palette-trial";
    let kept = {};
    try { kept = JSON.parse(localStorage.getItem(KEY) || "{}"); } catch (e) { kept = {}; }

    const ids = Object.keys(P);
    let pick = P[params.get("palette")] ? params.get("palette") : P[kept.pick] ? kept.pick : "v2";
    let theme = ["light", "dark"].includes(params.get("theme")) ? params.get("theme") : ["light", "dark"].includes(kept.theme) ? kept.theme : "auto";
    // the wheel: angle is the main colour's hue, distance from the middle its strength (OKLCH chroma, 0 to CMAX)
    const CMAX = 0.3;
    let wheel = kept.wheel && typeof kept.wheel.hue === "number" ? kept.wheel : { on: false, follow: false, ...start(P[pick]) };
    const system = window.matchMedia("(prefers-color-scheme: dark)");
    const mode = () => (theme === "auto" ? (system.matches ? "dark" : "light") : theme);
    const sets = () => (wheel.on ? turn(P[pick], wheel) : P[pick]);
    const label = () => "Palette " + (ids.indexOf(pick) + 1) + " (" + P[pick].name + ")" +
      (wheel.on ? ", main colour turned to " + Math.round(wheel.hue) + "°, strength " + wheel.chroma.toFixed(2) + ", " +
        (wheel.follow ? "everything follows" : "others keep their hue") : "") +
      ", " + (theme === "auto" ? "system light/dark" : theme);

    const apply = () => {
      const all = sets(), roles = all[mode()], root = document.documentElement.style;
      Object.entries(roles).forEach(([k, v]) => root.setProperty("--" + k, "#" + v));
      // the "How it works" stage is always the palette's dark set
      [["stage", "base"], ["stage-surface", "surface"], ["stage-line", "line"], ["stage-text", "text"], ["stage-muted", "muted"]].forEach(([k, from]) => root.setProperty("--" + k, "#" + all.dark[from]));
      root.setProperty("color-scheme", mode());
      if (params.has("palettes")) {
        params.set("palette", pick);
        if (theme === "auto") params.delete("theme"); else params.set("theme", theme);
        history.replaceState(null, "", "?" + params.toString().replace("palettes=&", "palettes&").replace(/palettes=$/, "palettes") + location.hash);
      }
      try { localStorage.setItem(KEY, JSON.stringify({ pick, theme, folded, wheel })); } catch (e) { /* not kept between pages, fine */ }
      panel.querySelectorAll("[data-p]").forEach((b) => b.setAttribute("aria-pressed", b.dataset.p === pick));
      panel.querySelectorAll("[data-t]").forEach((b) => b.setAttribute("aria-pressed", b.dataset.t === theme));
      panel.querySelectorAll("[data-f]").forEach((b) => b.setAttribute("aria-pressed", (b.dataset.f === "1") === wheel.follow));
      showWheel(roles.primary);
      panel.querySelector(".palettes-now").textContent = label();
      window.dispatchEvent(new Event("palettechange"));
    };
    // a drag asks for many changes a frame: draw once per frame
    let queued = false;
    const soon = () => { if (!queued) { queued = true; requestAnimationFrame(() => { queued = false; apply(); }); } };

    const panel = document.createElement("aside");
    panel.className = "palettes";
    panel.setAttribute("aria-label", "Palette trial");
    panel.innerHTML = '<div class="palettes-head"><p class="palettes-title">Palette trial</p><button type="button" class="palettes-fold" aria-expanded="true">Hide</button></div>' +
      '<div class="palettes-body"><div class="palettes-list"></div><div class="palettes-theme"></div>' +
      '<div class="wheel-head"><label class="wheel-on palettes-title"><input type="checkbox"> Main colour wheel</label></div>' +
      '<div class="wheel-body"><div class="wheel" role="slider" tabindex="0" aria-label="Main colour: the angle is the hue, the distance from the middle the strength; arrow keys move it" ' +
      'aria-valuemin="0" aria-valuemax="359"><i class="wheel-dot"></i></div>' +
      '<div class="wheel-side"><div class="wheel-mode"><button type="button" data-f="0">Others keep their hue</button><button type="button" data-f="1">Everything follows</button></div>' +
      '<button type="button" class="wheel-reset">Back to the palette\'s main colour</button></div></div>' +
      '<p class="palettes-now" aria-live="polite"></p><button type="button" class="palettes-copy">Copy my pick</button></div>';
    let folded = Boolean(kept.folded);
    const body = panel.querySelector(".palettes-body"), fold = panel.querySelector(".palettes-fold");
    const setFold = () => { body.hidden = folded; fold.textContent = folded ? "Show" : "Hide"; fold.setAttribute("aria-expanded", !folded); };
    fold.addEventListener("click", () => { folded = !folded; setFold(); apply(); });
    setFold();
    const copy = panel.querySelector(".palettes-copy");
    copy.addEventListener("click", async () => {
      // with the wheel on, the colours themselves too, so the pick can be rebuilt whatever colour.js becomes
      const all = sets(), roles = (m) => m + ": " + Object.entries(all[m]).map(([k, v]) => k + " #" + v).join(", ");
      const text = "Grimoire site: " + label() + (wheel.on ? "\n" + roles("light") + "\n" + roles("dark") : "");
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
    [["auto", "System"], ["light", "Light"], ["dark", "Dark"]].forEach(([id, text]) => {
      const b = document.createElement("button");
      b.type = "button";
      b.dataset.t = id;
      b.textContent = text;
      b.addEventListener("click", () => { theme = id; apply(); });
      themes.append(b);
    });

    // the wheel: every hue round the edge, grey in the middle, drawn with the same maths that turns the palette
    const ring = panel.querySelector(".wheel"), dot = panel.querySelector(".wheel-dot"), on = panel.querySelector(".wheel-on input");
    const { hex } = window.GrimoireColour;
    ring.style.background = "radial-gradient(closest-side, #" + hex(0.72, 0, 0) + ", transparent), conic-gradient(" +
      Array.from({ length: 13 }, (_, i) => "#" + hex(0.72, 0.14, i * 30) + " " + i * 30 + "deg").join(", ") + ")";
    const showWheel = (primary) => {
      on.checked = wheel.on;
      panel.querySelector(".wheel-body").hidden = !wheel.on;
      const a = (wheel.hue * Math.PI) / 180, r = Math.min(1, wheel.chroma / CMAX) * 50;
      dot.style.left = 50 + Math.sin(a) * r + "%";
      dot.style.top = 50 - Math.cos(a) * r + "%";
      dot.style.background = "#" + primary;
      ring.setAttribute("aria-valuenow", Math.round(wheel.hue));
      ring.setAttribute("aria-valuetext", "hue " + Math.round(wheel.hue) + " degrees, strength " + wheel.chroma.toFixed(2));
    };
    const aim = (e) => {
      const box = ring.getBoundingClientRect(), dx = e.clientX - (box.left + box.width / 2), dy = e.clientY - (box.top + box.height / 2);
      wheel.hue = Math.round(((Math.atan2(dx, -dy) * 180) / Math.PI + 360) % 360);
      wheel.chroma = Math.round(Math.min(1, Math.hypot(dx, dy) / (box.width / 2)) * CMAX * 100) / 100;
      soon();
    };
    ring.addEventListener("pointerdown", (e) => { ring.setPointerCapture(e.pointerId); aim(e); });
    ring.addEventListener("pointermove", (e) => { if (ring.hasPointerCapture(e.pointerId)) aim(e); });
    ring.addEventListener("keydown", (e) => {
      const step = { ArrowLeft: [-5, 0], ArrowRight: [5, 0], ArrowUp: [0, 0.01], ArrowDown: [0, -0.01] }[e.key];
      if (!step) return;
      e.preventDefault();
      wheel.hue = (wheel.hue + step[0] + 360) % 360;
      wheel.chroma = Math.min(CMAX, Math.max(0, Math.round((wheel.chroma + step[1]) * 100) / 100));
      soon();
    });
    on.addEventListener("change", () => { wheel.on = on.checked; apply(); });
    panel.querySelectorAll("[data-f]").forEach((b) => b.addEventListener("click", () => { wheel.follow = b.dataset.f === "1"; apply(); }));
    panel.querySelector(".wheel-reset").addEventListener("click", () => { wheel = { ...wheel, ...start(P[pick]) }; apply(); });

    const style = document.createElement("style");
    style.textContent = `
      .palettes { position: fixed; right: 12px; bottom: 12px; z-index: 20; width: min(300px, calc(100vw - 24px)); max-height: calc(100vh - 24px); overflow: auto;
        background: var(--surface); color: var(--text); border: 1px solid var(--line); border-radius: 8px; padding: 10px; font: 0.85rem/1.3 var(--sans);
        box-shadow: 0 10px 30px rgba(0,0,0,.25); }
      .palettes-head, .wheel-head { display: flex; justify-content: space-between; align-items: center; gap: 8px; }
      .palettes-title { margin: 0; font-weight: 700; }
      .palettes-fold { padding: 2px 8px; border-color: var(--line) !important; }
      .wheel-on { display: flex; align-items: center; gap: 4px; cursor: pointer; }
      .palettes-body { margin-top: 6px; }
      .palettes-now { margin: 8px 0 6px; color: var(--muted); }
      .palettes-copy { width: 100%; padding: 6px; background: var(--primary) !important; color: var(--on-primary) !important; font-weight: 700 !important; }
      .palettes button { font: inherit; color: inherit; background: none; border: 1px solid transparent; border-radius: 6px; cursor: pointer; }
      .palettes-list button { display: flex; align-items: center; gap: 8px; width: 100%; text-align: left; padding: 5px 6px; }
      .palettes-list button[aria-pressed="true"], .palettes-theme button[aria-pressed="true"] { border-color: var(--primary); background: var(--base); }
      .chips { display: inline-flex; flex: none; }
      .chips i { width: 14px; height: 14px; border: 1px solid rgba(127,127,127,.4); margin-right: -1px; }
      .palettes-theme { display: flex; gap: 4px; margin-top: 8px; }
      .palettes-theme button { flex: 1; padding: 4px; border-color: var(--line); }
      .wheel-head { margin-top: 12px; padding-top: 10px; border-top: 1px solid var(--line); }
      .wheel-body { display: flex; gap: 10px; align-items: center; margin-top: 8px; }
      .wheel-body[hidden] { display: none; }
      .wheel { position: relative; flex: none; width: 116px; height: 116px; border-radius: 50%; cursor: crosshair; touch-action: none; }
      .wheel:focus-visible { outline: 3px solid var(--focus); outline-offset: 3px; }
      .wheel-dot { position: absolute; width: 16px; height: 16px; margin: -8px 0 0 -8px; border-radius: 50%; border: 2px solid #fff; box-shadow: 0 0 0 1px #000; pointer-events: none; }
      .wheel-side { display: flex; flex-direction: column; gap: 6px; flex: 1; }
      .wheel-mode { display: flex; flex-direction: column; gap: 4px; }
      .palettes .wheel-side button { padding: 4px 6px; text-align: left; border-color: var(--line); }
      .palettes .wheel-mode button[aria-pressed="true"] { border-color: var(--primary); background: var(--base); }`;
    document.head.append(style);
    document.body.append(panel);
    system.addEventListener("change", () => { if (theme === "auto") apply(); });
    apply();
  }
})();
