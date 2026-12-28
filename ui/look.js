// Nabbit's look for this window: the parts CSS can't draw by itself, on one grid of 2 px cells with one dither pattern.
// The same as Nabbit's own (its src/look.js): the light main button whose end breaks up into dots, titles that drift,
// the grunge and the big faint name behind the page, points tied to the mouse, and the light under it. look.css has the rest.
(() => {
	'use strict';
	const PICS = {"Nabbed": [326, "iVBORw0KGgoAAAANSUhEUgAAAUYAAABYCAQAAAAjdZYkAAAE+klEQVR42u2dWZIjIQxEZUffSD4TnAnOBGeq+RjPuL2xCgF2ZsXMR0dHZUG/gkJiOR0EQWvojCqAACMEAUYIMEIQYIQAIwQBRggwQhBghAAjBAFGCDB+hwyFj/DYQUyO+PcPflAn/xEx91WzqcceGBpiYiLygBEYzsfwhX6AITCcj+G3wxgUEAnAsOaFPH/xm/oZHnvUNbeMph0dby/T2Uq8uy8EVbeMrhNHCBLspoEjtFDQGyNDaBkYn6LmEDQvHQgcoYVy00wOFQetMlGCkeqH1pm1AxyhhaaQobOGFprPaIAjJKmfzgQ4kaUVJhnE///H+zly1DvP5DHD/M9JxmeEB1+vXG48Xv/5q5+cU7w+fay880Oi2B21MgcVXeHtHV7/frvC4Q7OPs+RfB6TeN6bcj4aHvdX2T1f1RhVXqVPn6bqrmz9MJbiWAcjH71yHTA6IR8Nj991FrpeYVMMYo1T0IUxFL272jDmqjf1p5cqv4bHraU6hr/Aba1vSPy+OIxlONbBKFG16VZbUu/Kr+HR83d73Y6Nh/4NjOcx67yWkc48I43ypzyMWClz8eOhEZRz5XhVK+rIgjiyEo6zPGS9U3cbXMpyGH0Wx1VzMk5tFfAcDzdgxcqUmqxpGa0ijrwZJlpzPZ89RrT8Zk4fc64KLPtNU4T8QW2wUygbv8SR10oH+my+ReoDlxUqd9oqOEGPUa2xmdHu146mfbZ1lMBRq+PZfwGsUSuHWXGihM3mG82Cy7ZYbbm6rgerlYTXnLVzyeLYG92LdGq6vBCOkS4Jl0vzxAJpD072Yfn6ssUlaXWqq6viSD4X5lNe/379RIm2yxTnYnqyEJyZAqHlYToTe+V34I6ShNEZGFvQOrLQ0MNRSOxHcbsCuUQ0lCvKlm/VetvG0R5R+Pe44w529OTamLXoT5ExBQrk8rtX/QI3CHShkcZ/nY72cIVdiUaiovi1OndY2KFRR9e0hxdjGe2CiuOXHfiCIHhonudtsPMXYQ1M1ZfPGByxTQBgHDKQqcfRYHspwNimSwGObslsCfSBR2+U5GQcumhIA8ZYhCNjAAJp7OktuVaZEy1wX0Lwm+QbE6q/U4XbnpDlhR6eOwJJ9HjIDS0cUxvswd99XJsfDEJcaPCjP29x9hNGDewlj96wAq0Cd2BmOkLlNdWbig5EVY+4wECwJFbCGnvt0FOYZ9wxPKx2SEfYxiMOW5H0+NkVNeLC0ocSXVS+mVYeOOh66NV23PGIX6sy9Yn2nhIg5uHVyuF3hLEvzBM3RzEqe/hBjrF63fyih5/3hHni1jjaCR4f1FGfB33V+C9sGxXajhcedohrHBQtmXKqqm3G0W/bRdtJHl6tDbR7wtj+HsUtcZyH4vh0g1opR5433RrmkeoOoiqKcaKHFcYxzsmznQd/bMdp0cpYfJfY6VeC4mgPqzaxwXa9eOl6aFw3Lbn7c/1q2/INlMPblcSPPw8Dth7W8JDa07tml/ZWJ/dEWeM2yiy+rD63iF9m536XgPF+a+L6Kg4Fpx2M9pCos5YjA2qd3EM9uGeqTkfpxiTt3Uxus5MTpSflcjbZfjs35VWc8u9ZK48f3+8W/Occa85o0fCg5nNg+j+Tck7pcjCZ+/o5ac0+gKC5AxgIAowQYIQgwAgBRggCjBBghCDACAFGCAKMEGCEIMAIQYARAowQBBghwAhBgBHaSH8AxhyrKkl7otEAAAAASUVORK5CYII="], "Your clips": [407, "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"], "Trim": [182, "iVBORw0KGgoAAAANSUhEUgAAALYAAABYCAQAAADyt8V9AAABxUlEQVR42u3dXXKDIBiF4WOmO8I1fa4J1gRrshc1E6tiMOMfk/c4uRKEPEFBetGmFzkrDwjABpuADTYBG2ywCdhgE7DBBpuAnUtUnzkc2ARssL8E22WfhHsdHmwCNtgE7DryU2WvW0Y2ARtssAnYYOu4bdLn5oEflYmK8rKNW6yWLWejMjHbzjwm/6/8q4ardenn5Cedd5Kcws7t2AzJDR9TUjc5Y4s/wrOGlBTe9HDjXpL1ufiNV4rZK7nsOV9Qt6y3tnr2L3F0NVtpM1dndtzxme2zt2TadVT74vvLr/RpXsdqmiDzXyvt2IYV0pWWLeCu83V9j3H96exRdm+mpYFR19IvXfKzuI8ehZWvs1NFfXVL3LzUnHhHMLJPnBcY2WBLCmrVqFWnMIzpVDv3XZd+3fDi+1xC2aa17k3fGB43HdVhYZyHnWeATs3kaN/cPUntpjqVYB8/2XYLraRVuuWz0w0r1bWfnU54On/SRth8LVcD9pVtpOP69WA9ra/+sxjYBGywCdhgg03ABpuADTbYBGywCdhgE7DBBpuADTYBG+yvTcN/82Bkg03ABpuADTbYBGywCdhgg03ABpuADTYB+6L8Ak2X2DtbIhd9AAAAAElFTkSuQmCC"], "Settings": [348, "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"], "Add a source": [557, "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"]}; // the titles, drawn (name: width, picture)
	const PANELS = 'aside, #menu, #options button, .settings > div, #docks > section, #held', NAME = 'Nabbed';
	const BAYER = [0, 32, 8, 40, 2, 34, 10, 42, 48, 16, 56, 24, 50, 18, 58, 26, 12, 44, 4, 36, 14, 46, 6, 38, 60, 28, 52, 20, 62, 30, 54, 22, 3, 35, 11, 43, 1, 33, 9, 41, 51, 19, 59, 27, 49, 17, 57, 25, 15, 47, 7, 39, 13, 45, 5, 37, 63, 31, 55, 23, 61, 29, 53, 21];
	const at = (x, y) => (BAYER[(y & 7) * 8 + (x & 7)] + .5) / 64, calm = matchMedia('(prefers-reduced-motion: reduce)'), root = document.documentElement;
	const canvas = (w, h) => Object.assign(document.createElement('canvas'), { width: w, height: h }), INK = [235, 235, 230], ink = `rgb(${INK})`;
	const add = (tag, cls, to = document.body) => { const e = document.createElement(tag); e.className = cls; e.setAttribute('aria-hidden', 'true'); to.append(e); return e; };

	// ---------- The stroke under what's picked, and the fading end of a picked row ----------
	function stroke(w, h) { const c = canvas(w, h), g = c.getContext('2d'); g.fillStyle = ink; for (let y = 0; y < h; y++) { const wob = .78 + .5 * Math.abs(Math.sin((y + 1) * 12.9898) % 1); for (let x = 0; x < w; x++) if (at(x, y) < Math.min(1, (1 - x / w) * 1.7) * wob) g.fillRect(x, y, 1, 1); } return `url(${c.toDataURL()})`; }
	function fade() { const c = canvas(24, 8), g = c.getContext('2d'); g.fillStyle = `rgba(${INK},.1)`; for (let y = 0; y < 8; y++) for (let x = 0; x < 24; x++) if (at(x, y) < 1 - (x + .5) / 24) g.fillRect(x, y, 1, 1); return `url(${c.toDataURL()})`; }
	root.style.setProperty('--stroke', stroke(24, 4)); root.style.setProperty('--stroke-s', stroke(12, 3)); root.style.setProperty('--pick', fade());

	// ---------- The main button ----------
	const FRAMES = 16, END = 28, made = new Map();
	function raise(b) { const w = b.offsetWidth, h = b.offsetHeight, key = `${w},${h}`; if (w < 8 || h < 8 || b.kKey === key) return; b.kKey = key; if (!made.has(key)) made.set(key, block(w, h, INK)); b.style.setProperty('--rs', made.get(key)); }
	function block(w, h, c) {
		const lum = c[0] + c[1] + c[2] > 384, mix = (k, to) => c.map((v) => Math.round(v + (to - v) * k)), tiny = w < 40;
		const T = lum ? [mix(1, 255), mix(0.5, 255), mix(0.04, 0), mix(0.19, 0), mix(0.36, 0)] : [mix(0.32, 255), mix(0.15, 255), mix(0.03, 255), mix(0.18, 0), mix(0.5, 0)];
		const cv = canvas(w, h * FRAMES), g = cv.getContext('2d'), im = g.createImageData(w, h * FRAMES), fall = (d) => Math.max(0, Math.min(1, 1.3 - (d + 0.5) / 4));
		for (let f = 0; f < FRAMES; f++) for (let y = 0; y < h; y++) {
			const row = y >> 1, ph = row * 0.55, ebb = tiny ? 0 : (Math.sin(f / FRAMES * Math.PI * 2 + ph) - Math.sin(ph)) * 5;
			for (let x = 0; x < w; x++) {
				const e = (x & ~1) - (w - END) - ebb; if (!tiny && e >= 0 && at((x >> 1) - f, row) >= 1.06 - (e + 1) / (END - ebb)) continue;
				const v = (fall(Math.min(x, y)) - fall(h - 1 - y)) * 2, n = Math.sign(v) * Math.min(2, Math.floor(Math.abs(v) + at(x - f, y) * 0.98));
				im.data.set([...T[2 - n], 255], ((f * h + y) * w + x) * 4);
			}
		}
		g.putImageData(im, 0, 0); return `url(${cv.toDataURL()})`;
	}
	const sized = new ResizeObserver((l) => l.forEach((e) => raise(e.target)));

	// ---------- Titles ----------
	const heads = new Map(), FONT = "'Sui Generis', Michroma, sans-serif";
	function written(words) { const g = canvas(1, 1).getContext('2d'), f = `700 68px ${FONT}`; g.font = f; const c = canvas(Math.ceil(g.measureText(words).width) + 12, 88), k = c.getContext('2d'); k.font = f; k.textBaseline = 'middle'; k.fillStyle = k.strokeStyle = '#fff'; k.lineWidth = 7; k.fillText(words, 4, 44); if (!document.fonts.check("20px 'Sui Generis'")) k.lineJoin = 'round', k.strokeText(words, 4, 44); return c; }
	function heading(el) {
		const words = [...el.childNodes].filter((n) => n.nodeType === 3).map((n) => n.data).join('').trim(), p = PICS[words], had = heads.get(el);
		if (!words || (had && had.words === words && had.cv.isConnected)) return; if (had) had.cv.remove();
		const me = { words, el, cv: add('canvas', 'k-head', el), last: -1e9 }; heads.set(el, me); el.classList.add('k-titled');
		if (p) { const i = new Image(); i.src = `data:image/png;base64,${p[1]}`; i.decode().then(() => { me.pic = i; run(); }, () => el.classList.remove('k-titled')); } else document.fonts.load(`20px ${FONT}`).then(() => { me.pic = written(words); run(); }, () => el.classList.remove('k-titled')); // (a name you gave it)
	}
	function fitHead(me) {
		if (!me.pic || !me.el.offsetWidth) return false; const cells = Math.round(parseFloat(getComputedStyle(me.el).fontSize) / 2), S = 4, w = me.pic.width * cells * S / 68, h = me.pic.height * cells * S / 68, W = Math.ceil(w / S) + 8, H = Math.round(cells * 1.6) + 4, big = canvas(W * S, H * S);
		big.getContext('2d').drawImage(me.pic, 4 * S, (H * S - h) / 2, w, h); Object.assign(me, { src: big, W, H, mid: canvas(W, H) }); me.cv.width = W; me.cv.height = H; Object.assign(me.cv.style, { width: `${W * 2}px`, height: `${H * 2}px` }); me.el.style.width = `${Math.ceil(w / S) * 2}px`; return true;
	}
	function drawHead(me, ms) {
		const { W, H, src, mid, cv } = me, t = ms / 1000, wave = (s) => Math.sin(t * 2 * Math.PI / s), m = mid.getContext('2d', { willReadFrequently: true });
		m.setTransform(1, 0, 0, 1, 0, 0); m.clearRect(0, 0, W, H); m.imageSmoothingQuality = 'high';
		m.translate(W / 2 + wave(11.3) * 1.2, H / 2 + wave(8.1) * 0.7); m.rotate(wave(13.7) * (W > 220 ? 0.35 : 0.6) * Math.PI / 180); m.drawImage(src, -W / 2, -H / 2, W, H);
		const a = m.getImageData(0, 0, W, H), d = a.data, c = INK;
		for (let y = 0, i = 0; y < H; y++) for (let x = 0; x < W; x++, i += 4) { if (d[i + 3] / 255 < 0.42 + at(x, y) * 0.2) { d[i + 3] = 0; continue; } d[i] = c[0]; d[i + 1] = c[1]; d[i + 2] = c[2]; d[i + 3] = 255; }
		cv.getContext('2d').putImageData(a, 0, 0);
	}

	// ---------- Behind the page ----------
	const back = add('canvas', 'k-back'), dust = new Image(); document.body.prepend(back);
	// The grunge picture has edges. Each piece runs into the next through a band of scattered dots, and every other row starts elsewhere.
	function grime(W, H) {
		const w = dust.width, h = dust.height, B = 88, X = w - B, Y = h - B, t = canvas(w, h).getContext('2d', { willReadFrequently: true }), out = new Uint8Array(W * H); t.drawImage(dust, 0, 0); const a = t.getImageData(0, 0, w, h).data;
		const chance = (x, y) => { const n = Math.sin(x * 12.9898 + y * 78.233) * 43758.5453; return n - Math.floor(n); };
		for (let y = 0, i = 0; y < H; y++) for (let x = 0; x < W; x++, i++) {
		  const c = chance(x, y); let r = Math.floor(y / Y), v = y - r * Y; if (r && v < B && c > v / B) { r--; v += Y; }
		  let u = x + (r % 3) * 184, k = Math.floor(u / X); u -= k * X; if (k && u < B && chance(y, x) > u / B) u += X;
		  out[i] = a[(v * w + u) * 4 + 3];
		}
		return out;
	}
	async function paintBack() {
		const W = Math.ceil(innerWidth / 2), H = Math.ceil(innerHeight / 2), p = PICS[NAME], big = new Image(); big.src = `data:image/png;base64,${p[1]}`; dust.src ||= getComputedStyle(root).getPropertyValue('--grunge').trim().slice(5, -2);
		try { await dust.decode(); await big.decode(); } catch { return; }
		const g = canvas(W, H).getContext('2d'), n = canvas(W, H).getContext('2d'), S = 1.44; g.drawImage(big, 8, H - big.height * S - 4, big.width * S, big.height * S); n.filter = 'blur(9px)'; n.drawImage(g.canvas, 0, 0); n.drawImage(g.canvas, 0, 0);
		const word = g.getImageData(0, 0, W, H).data, near = n.getImageData(0, 0, W, H).data, dirt = grime(W, H), im = g.createImageData(W, H), o = im.data;
		for (let y = 0, i = 0; y < H; y++) for (let x = 0; x < W; x++, i += 4) { const a = word[i + 3] > 128 ? (at(x, y) < .55 ? 23 : 0) : dirt[i >> 2] && near[i + 3] / 255 * .9 < at(x, y) ? 26 : 0; o[i] = INK[0]; o[i + 1] = INK[1]; o[i + 2] = INK[2]; o[i + 3] = a; }
		back.width = W; back.height = H; back.getContext('2d').putImageData(im, 0, 0);
	}
	let later = 0; addEventListener('resize', () => { clearTimeout(later); later = setTimeout(paintBack, 120); }); paintBack();

	// ---------- Points tied to the mouse, and the light under it ----------
	const net = add('canvas', 'k-net'), lamp = add('canvas', 'k-lamp'), R = 44, REACH = 92, dots = []; back.after(net); lamp.width = lamp.height = R * 2;
	let mouse = null, moved = 0;
	function points(dt) {
		const W = Math.ceil(innerWidth / 2), H = Math.ceil(innerHeight / 2), g = net.getContext('2d'); if (net.width !== W || net.height !== H) { net.width = W; net.height = H; }
		const want = Math.round(W * H / 3500); while (dots.length < want) dots.push({ x: Math.random() * W, y: Math.random() * H, vx: (Math.random() - .5) * 5, vy: (Math.random() - .5) * 5, big: Math.random() < .25 }); dots.length = want; g.clearRect(0, 0, W, H);
		const mx = mouse ? mouse.clientX / 2 : 0, my = mouse ? mouse.clientY / 2 : 0;
		for (const p of dots) {
			p.x = (p.x + p.vx * dt + W) % W; p.y = (p.y + p.vy * dt + H) % H; const x = Math.round(p.x), y = Math.round(p.y), d = mouse ? Math.hypot(mx - x, my - y) : 1e9;
			if (d < REACH) { const near = 1 - d / REACH, k = Math.ceil(Math.max(Math.abs(mx - x), Math.abs(my - y))) || 1; g.fillStyle = `rgba(${INK},.62)`; for (let i = 0; i <= k; i++) { const f = i / k, a = Math.round(mx + (x - mx) * f), b = Math.round(my + (y - my) * f); if (at(a, b) < Math.min(1, near * 1.15 + .12) * (1 - f * .35)) g.fillRect(a, b, 1, 1); } const s = near > .5 ? 3 : 2; g.fillRect(x - (s >> 1), y - (s >> 1), s, s); }
			else { g.fillStyle = `rgba(${INK},.3)`; const s = p.big ? 2 : 1; g.fillRect(x, y, s, s); }
		}
	}
	function shine() {
		const p = mouse && !calm.matches && mouse.target.closest?.(PANELS); lamp.style.visibility = p ? 'visible' : 'hidden'; if (!p) return;
		const q = p.getBoundingClientRect(), cx = mouse.clientX >> 1, cy = mouse.clientY >> 1, g = lamp.getContext('2d'), D = R * 2; lamp.style.transform = `translate(${(cx - R) * 2}px, ${(cy - R) * 2}px)`; g.clearRect(0, 0, D, D); g.fillStyle = ink;
		for (let y = Math.max(0, Math.ceil(q.top / 2) - cy + R); y < Math.min(D, Math.floor(q.bottom / 2) - cy + R); y++) for (let x = Math.max(0, Math.ceil(q.left / 2) - cx + R); x < Math.min(D, Math.floor(q.right / 2) - cx + R); x++) { const f = 1 - Math.hypot(x - R, y - R) / R; if (f > 0 && at(x + cx - R, y + cy - R) < f * f * (3 - 2 * f) * .8) g.fillRect(x, y, 1, 1); }
	}
	addEventListener('mousemove', (e) => { mouse = e; moved = performance.now(); shine(); run(); }, { passive: true }); root.addEventListener('mouseleave', () => { mouse = null; shine(); });

	// ---------- One clock (16 pictures a second for titles, 30 for the points, every frame while the mouse moves; none in the background) ----------
	let raf = 0, lastNet = 0;
	function frame(ms) {
		raf = 0; if (document.hidden) return; const quiet = calm.matches;
		for (const [el, h] of heads) { if (!el.isConnected) { heads.delete(el); continue; } if (!el.offsetWidth || (!h.src && !fitHead(h))) continue; if (quiet ? h.last === -1e9 : ms - h.last > 60) { drawHead(h, quiet ? 0 : ms); h.last = ms; } }
		if (!quiet && (ms - lastNet > 31 || performance.now() - moved < 400)) { points(Math.min(.1, (ms - lastNet) / 1000)); lastNet = ms; }
		if (!quiet) { if (document.hasFocus()) raf = requestAnimationFrame(frame); else setTimeout(run, 500); }
	}
	function run() { if (!raf) raf = requestAnimationFrame(frame); }
	addEventListener('focus', run); document.addEventListener('visibilitychange', run);

	// ---------- Sliders' filled part (--a to --b), and what's new on the page ----------
	const fill = (r) => { const lo = +r.min || 0, hi = +(r.max || 100), p = (v) => `${(v - lo) / (hi - lo || 1) * 100}%`, z = lo < 0 && hi > 0 ? 0 : lo; r.style.setProperty('--a', p(Math.min(z, r.value))); r.style.setProperty('--b', p(Math.max(z, r.value))); };
	const value = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value'); Object.defineProperty(HTMLInputElement.prototype, 'value', { ...value, set(v) { value.set.call(this, v); if (this.type === 'range') fill(this); } });
	addEventListener('input', (e) => { if (e.target.type === 'range') fill(e.target); }, true);
	let soon = false;
	function scan() { soon = false; document.querySelectorAll('button.red').forEach((b) => { if (!b.kSized) { b.kSized = true; sized.observe(b); } }); document.querySelectorAll('h1').forEach(heading); document.querySelectorAll('input[type=range]').forEach(fill); run(); }
	new MutationObserver(() => { if (!soon) { soon = true; setTimeout(scan, 30); } }).observe(document.body, { childList: true, subtree: true, attributes: true, attributeFilter: ['class', 'hidden', 'max', 'min'], characterData: true }); scan();
})();
