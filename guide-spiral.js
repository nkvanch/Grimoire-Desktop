// The Guide's action spiral (see guide-spiral.css). Each h2[data-line] inside #guide-full becomes a card: its title, the line, and the
// picture named by data-shot. Scrolling turns the helix so one card at a time comes to the front; tapping it opens that section's text.
{
  const full = document.getElementById('guide-full');
  const sec = document.querySelector('.spiral');
  const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
  if (full && sec && !reduce) start();

  function start() {
    const heads = [...full.querySelectorAll('h2[data-line]')];
    const n = heads.length;
    const STEP = 50;              // degrees between cards round the spine
    const world = sec.querySelector('.world'), count = sec.querySelector('.count'), spine = sec.querySelector('.spine');
    const dlg = document.querySelector('dialog.guide-detail'), body = dlg.querySelector('.body');
    document.documentElement.classList.add('spiral-on');
    sec.style.setProperty('--n', n);
    full.open = false;

    const cards = heads.map((h, i) => {
      const b = document.createElement('button');
      b.type = 'button'; b.className = 'card';
      if (h.dataset.pos) b.dataset.pos = h.dataset.pos;
      const img = document.createElement('img');
      img.src = h.dataset.shot; img.alt = ''; img.loading = i < 3 ? 'eager' : 'lazy'; img.decoding = 'async';
      const t = document.createElement('span'); t.className = 't'; t.textContent = h.textContent;
      const l = document.createElement('span'); l.className = 'l'; l.textContent = h.dataset.line;
      const hint = document.createElement('span'); hint.className = 'h'; hint.textContent = matchMedia('(hover: hover)').matches ? 'Click for details' : 'Tap for details';
      b.append(img, t, l, hint);
      b.setAttribute('aria-label', `${h.textContent}. ${h.dataset.line}`);
      b.addEventListener('click', () => (Math.abs(i - progress()) < 0.5 ? open(h) : goTo(i)));
      world.append(b);
      const s = document.createElement('div'); s.className = 'snap'; sec.append(s);
      return b;
    });
    // dust: scattered once round the spine at every depth; only its container moves, so a frame costs one transform
    const dust = sec.querySelector('.dust'), grid = sec.querySelector('.grid');
    let seed = 7;
    const rnd = () => ((seed = (seed * 16807) % 2147483647) / 2147483647);
    for (let k = 0; k < 70; k++) {
      const a = rnd() * Math.PI * 2, r = 260 + rnd() * 1100, y = -900 + rnd() * (1800 + n * 120), s = 1.5 + rnd() * 3;
      const d = document.createElement('i');
      if (rnd() < 0.3) d.className = 'r';
      d.style.cssText = `width:${s}px;height:${s}px;opacity:${(0.25 + rnd() * 0.55).toFixed(2)};` +
        `transform:translate3d(${(Math.cos(a) * r).toFixed(0)}px,${y.toFixed(0)}px,${(Math.sin(a) * r).toFixed(0)}px)`;
      dust.append(d);
    }
    const nodes = heads.map(() => { const d = document.createElement('div'); d.className = 'node'; world.append(d); return d; });

    const per = () => (sec.offsetHeight - innerHeight) / Math.max(1, n - 1);
    const radius = () => (innerWidth < 600 ? Math.min(150, innerWidth * 0.36) : 330);
    function progress() {
      const r = sec.getBoundingClientRect();
      return Math.min(1, Math.max(0, -r.top / Math.max(1, r.height - innerHeight))) * (n - 1);
    }
    function goTo(i) { scrollTo({ top: sec.offsetTop + i * per(), behavior: 'smooth' }); }
    function placeSnaps() { sec.querySelectorAll('.snap').forEach((s, i) => { s.style.top = i * per() + 'px'; }); }

    function draw() {
      const p = progress(), R = radius();
      const back = `translateZ(${-R}px)`;   // the helix sits behind the screen: the front card is at true size, the rest go back into depth
      spine.style.transform = back;
      dust.style.transform = `translateZ(${-R}px) translateY(${(-p * 120).toFixed(1)}px) rotateY(${(-p * STEP * 0.3).toFixed(2)}deg)`;
      grid.style.transform = `translateY(${((p * 160) % 100).toFixed(1)}px)`;   // the floor runs toward the viewer, one tile in a loop
      cards.forEach((c, i) => {
        const d = i - p, a = d * STEP, ad = Math.abs(d);
        const w = c.offsetWidth, h = c.offsetHeight, rise = h * 0.62;
        // round the spine, then turned half-way back toward the viewer so cards behind it still show their faces
        c.style.transform = `${back} translate(${-w / 2}px, ${-h / 2 + d * rise}px) rotateY(${a}deg) translateZ(${R}px) rotateY(${-a * 0.5}deg)`;
        c.style.zIndex = 100 - Math.round(ad * 10);
        c.style.opacity = Math.min(1, Math.max(0, 3.2 - ad)).toFixed(3);
        c.style.setProperty('--dim', Math.min(0.72, ad * 0.32).toFixed(3));
        c.style.setProperty('--hint', Math.max(0, 1 - ad * 2.5).toFixed(3));
        c.style.visibility = ad > 3.2 ? 'hidden' : 'visible';
        c.tabIndex = ad < 0.5 ? 0 : -1;
        nodes[i].style.transform = `${back} translateY(${d * rise}px) scale(${ad < 0.5 ? 1.3 : 0.8})`;
        nodes[i].style.opacity = Math.max(0.15, 1 - ad * 0.35).toFixed(3);
      });
      const cur = Math.round(p);
      count.innerHTML = '';
      const b = document.createElement('b'); b.textContent = `${cur + 1} of ${n}`;
      count.append(b, ` · ${heads[cur].textContent}`);
    }

    function open(h) {
      body.replaceChildren(h.cloneNode(true));
      for (let x = h.nextElementSibling; x && x.tagName !== 'H2'; x = x.nextElementSibling) body.append(x.cloneNode(true));
      body.querySelector('h2').removeAttribute('id');
      dlg.showModal();
      dlg.scrollTop = 0;
    }
    dlg.querySelector('.close').addEventListener('click', () => dlg.close());
    dlg.addEventListener('click', e => { if (e.target === dlg) dlg.close(); });

    // arrow keys move card by card, only while the spiral fills the screen
    addEventListener('keydown', e => {
      if (dlg.open) return;
      const r = sec.getBoundingClientRect();
      if (r.top > 1 || r.bottom < innerHeight - 1) return;
      const cur = Math.round(progress());
      if (e.key === 'ArrowDown' || e.key === 'ArrowRight') { e.preventDefault(); goTo(Math.min(n - 1, cur + 1)); }
      if (e.key === 'ArrowUp' || e.key === 'ArrowLeft') { e.preventDefault(); goTo(Math.max(0, cur - 1)); }
    });

    let raf = 0;
    const frame = () => { raf = 0; draw(); };
    addEventListener('scroll', () => { if (!raf) raf = requestAnimationFrame(frame); }, { passive: true });
    addEventListener('resize', () => { placeSnaps(); draw(); });
    addEventListener('load', () => { placeSnaps(); draw(); });
    placeSnaps(); draw();
  }
}
