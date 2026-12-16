// Grimoire Desktop site: the ink shader behind the hero, the tour tabs, the copy button, and the latest release's link.
(function () {
  "use strict";

  // ── Ink: slow, domain-warped noise in the site palette. One frame only when motion is reduced; paused off screen. ──
  const canvas = document.getElementById("ink");
  const gl = canvas && canvas.getContext("webgl", { antialias: false, premultipliedAlpha: false });
  if (gl) {
    const vert = "attribute vec2 p; void main(){ gl_Position = vec4(p, 0.0, 1.0); }";
    const frag = `
      precision mediump float;
      uniform vec2 res; uniform float t; uniform float scroll; uniform vec3 base; uniform vec3 ink; uniform vec3 accent; uniform vec3 primary;
      float hash(vec2 p){ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
      float noise(vec2 p){ vec2 i = floor(p), f = fract(p); vec2 u = f*f*(3.0-2.0*f);
        return mix(mix(hash(i), hash(i+vec2(1,0)), u.x), mix(hash(i+vec2(0,1)), hash(i+vec2(1,1)), u.x), u.y); }
      float fbm(vec2 p){ float v = 0.0, a = 0.5; for (int k = 0; k < 5; k++){ v += a*noise(p); p = p*2.03 + 17.1; a *= 0.5; } return v; }
      void main(){
        vec2 uv = gl_FragCoord.xy / res.y + vec2(0.0, scroll);   // the smoke drifts a little as the page scrolls
        vec2 q = vec2(fbm(uv*1.6 + t*0.02), fbm(uv*1.6 - t*0.017 + 4.3));
        float f = fbm(uv*1.9 + 2.2*q + vec2(t*0.012, -t*0.008));
        float fade = 0.45 + 0.55 * smoothstep(0.1, 0.8, gl_FragCoord.x / res.x);   // lighter on the left, where the text column is
        vec3 c = base;
        c = mix(c, ink, smoothstep(0.48, 0.80, f) * 0.16 * fade);      // faint ink veins on the page
        c = mix(c, accent, smoothstep(0.70, 0.90, f) * 0.14 * fade);
        c = mix(c, primary, smoothstep(0.86, 0.98, f) * 0.12 * fade);
        gl_FragColor = vec4(c, 1.0);
      }`;
    const compile = (type, src) => { const s = gl.createShader(type); gl.shaderSource(s, src); gl.compileShader(s); return s; };
    const prog = gl.createProgram();
    gl.attachShader(prog, compile(gl.VERTEX_SHADER, vert));
    gl.attachShader(prog, compile(gl.FRAGMENT_SHADER, frag));
    gl.linkProgram(prog);
    if (gl.getProgramParameter(prog, gl.LINK_STATUS)) {
      gl.useProgram(prog);
      gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
      gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
      const loc = gl.getAttribLocation(prog, "p");
      gl.enableVertexAttribArray(loc);
      gl.vertexAttribPointer(loc, 2, gl.FLOAT, false, 0, 0);
      const uRes = gl.getUniformLocation(prog, "res"), uT = gl.getUniformLocation(prog, "t");
      const uBase = gl.getUniformLocation(prog, "base"), uInk = gl.getUniformLocation(prog, "ink");
      const uAccent = gl.getUniformLocation(prog, "accent"), uPrimary = gl.getUniformLocation(prog, "primary"), uScroll = gl.getUniformLocation(prog, "scroll");
      const rgb = (name) => { const hex = getComputedStyle(document.documentElement).getPropertyValue(name).trim().slice(1);
        return [0, 2, 4].map((i) => parseInt(hex.slice(i, i + 2), 16) / 255); };
      const still = window.matchMedia("(prefers-reduced-motion: reduce)");
      const scale = 0.5;   // drawn at half size and stretched: the ink is soft, and this keeps laptops cool
      let visible = true, frame = 0, start = performance.now();
      const size = () => {
        const w = Math.max(1, Math.round(canvas.clientWidth * scale)), h = Math.max(1, Math.round(canvas.clientHeight * scale));
        if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; gl.viewport(0, 0, w, h); }
      };
      const draw = (now) => {
        size();
        gl.uniform2f(uRes, canvas.width, canvas.height);
        gl.uniform3fv(uBase, rgb("--base"));
        gl.uniform3fv(uInk, rgb("--ink"));
        gl.uniform3fv(uAccent, rgb("--accent"));
        gl.uniform3fv(uPrimary, rgb("--primary"));
        gl.uniform1f(uScroll, window.scrollY / Math.max(1, window.innerHeight) * 0.12);
        gl.uniform1f(uT, still.matches ? 40.0 : 40.0 + (now - start) / 1000);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
      };
      const loop = (now) => { draw(now); frame = visible && !still.matches ? requestAnimationFrame(loop) : 0; };
      const kick = () => { if (!frame) frame = requestAnimationFrame(loop); };
      new IntersectionObserver((entries) => { visible = entries[0].isIntersecting; if (visible) kick(); }).observe(canvas);
      window.addEventListener("resize", () => draw(performance.now()));
      window.addEventListener("scroll", () => { if (still.matches) draw(performance.now()); }, { passive: true });
      window.addEventListener("palettechange", () => draw(performance.now()));
      // the light / dark button (theme.js) changes data-theme on <html>: redraw in the new colours
      new MutationObserver(() => draw(performance.now())).observe(document.documentElement, { attributes: true, attributeFilter: ["data-theme"] });
      still.addEventListener("change", kick);
      kick();
    }
  }

  // ── Tour tabs: arrow keys move between them, as tabs should ──
  const tabs = Array.from(document.querySelectorAll(".tour-list [role=tab]"));
  const img = document.getElementById("tour-img"), panel = document.getElementById("p-tour");
  const select = (tab, focus) => {
    tabs.forEach((t) => { const on = t === tab; t.setAttribute("aria-selected", on); t.tabIndex = on ? 0 : -1; });
    img.src = tab.dataset.shot;
    img.alt = tab.dataset.alt;
    panel.setAttribute("aria-labelledby", tab.id);
    if (focus) tab.focus();
  };
  tabs.forEach((tab, i) => {
    tab.tabIndex = i === 0 ? 0 : -1;
    tab.addEventListener("click", () => select(tab, false));
    tab.addEventListener("keydown", (e) => {
      const step = { ArrowDown: 1, ArrowRight: 1, ArrowUp: -1, ArrowLeft: -1 }[e.key];
      if (step) { e.preventDefault(); select(tabs[(i + step + tabs.length) % tabs.length], true); }
      if (e.key === "Home") { e.preventDefault(); select(tabs[0], true); }
      if (e.key === "End") { e.preventDefault(); select(tabs[tabs.length - 1], true); }
    });
  });
  tabs.forEach((t) => { const pre = new Image(); pre.src = t.dataset.shot; });

  // ── Copy the checksum ──
  document.querySelectorAll("[data-copy]").forEach((button) => {
    button.addEventListener("click", async () => {
      const text = document.getElementById(button.dataset.copy).textContent.trim();
      try { await navigator.clipboard.writeText(text); button.textContent = "Copied"; }
      catch { button.textContent = "Select and copy it"; }
      setTimeout(() => { button.textContent = "Copy"; }, 2000);
    });
  });

  // ── A visitor on Linux gets the Linux download in the hero ──
  const onLinux = /Linux/.test(navigator.userAgent) && !/Android/.test(navigator.userAgent);
  const hero = document.getElementById("dl-hero");
  if (!hero) return;   // only the home page has download buttons (a Linux visitor on another page hit a null here)
  if (onLinux) { hero.href = document.getElementById("dl-linux").href; hero.textContent = "Download for Linux"; }

  // ── The newest release: the page names 0.1.2; when a newer one is out, point the buttons at it ──
  const SHIPPED = "v0.1.2-alpha";
  fetch("https://api.github.com/repos/nkvanch/Grimoire-Desktop/releases/latest", { headers: { Accept: "application/vnd.github+json" } })
    .then((r) => (r.ok ? r.json() : Promise.reject(r.status)))
    .then((release) => {
      if (!release || release.tag_name === SHIPPED) return;
      const zip = (release.assets || []).find((a) => /windows-x64\.zip$/.test(a.name));
      const appImage = (release.assets || []).find((a) => /linux-x86_64\.AppImage$/.test(a.name));
      if (!zip) return;
      document.getElementById("dl-main").href = zip.browser_download_url;
      if (appImage) document.getElementById("dl-linux").href = appImage.browser_download_url;
      hero.href = (onLinux && appImage ? appImage : zip).browser_download_url;
      const version = release.tag_name.replace(/^v/, "").replace("-", " ");
      document.querySelectorAll("[data-version]").forEach((s) => { s.textContent = "Version " + version; });
      document.querySelectorAll("[data-size]").forEach((s) => { s.textContent = "about " + Math.round(zip.size / 1e6) + " MB"; });
      if (appImage) document.querySelectorAll("[data-size-linux]").forEach((s) => { s.textContent = "about " + Math.round(appImage.size / 1e6) + " MB"; });
      const note = document.getElementById("sum-text"), link = document.createElement("a");
      link.href = release.html_url;
      link.textContent = "release page";
      note.replaceChildren("The checksums of this version are in the .sha256 files on its ", link, ".");
      document.querySelectorAll(".sum").forEach((p) => { p.hidden = true; });
    })
    .catch(() => {});   // offline or rate-limited: the links written in the page still work
})();
