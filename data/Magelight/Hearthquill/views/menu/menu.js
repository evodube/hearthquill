/* Hearthquill - the writing desk's menu (Magelight UI page). GPL-3.0.
   Hearthquill.dll calls window.hqBoot(state) with the save's state each time the menu opens, hqMeta(json) with what only
   the game can work out (each bound book's worth by its writing, the cover meshes, the material names, the hotkey, the
   sound levels, the last print run), hqLang(json) with the player's language, hqCraft(json) with the desk's writing judged,
   and hqOpen(tab) / hqOpen('') as the menu opens and closes. The page keeps the state and sends all of it back after every
   change with magelight.send('hq', json) (src/Sync.cpp applies it to the game), and asks for the rest with
   magelight.send('ui', json): {close}, {run}, {snd}, {q:'craft'}, {key}, {vol}, {read}. */
(function () {
	"use strict";

	// ------------------------------------------------------------ host
	const ML = window.magelight || null;
	const IN_GAME = !!ML;
	let LANG = {};
	const t = (s) => LANG[s] || s;
	const N = (s) => s;   // a text shown through t() later (a table's): tools/gen_po.py lists it
	// printf on the translated format, as the plugin's F(): %s %d %lld %.0f and %%
	const tf = (s, ...a) => { let i = 0; return t(s).replace(/%(%|[-+ 0#]*\d*(?:\.(\d+))?(?:ll|l)?([sdif]))/g, (m, all, prec, c) => {
		if (all === "%") return "%";
		const v = a[i++];
		if (v === undefined) return "";
		if (c === "f") return (+v).toFixed(prec === undefined ? 6 : +prec);
		if (c === "d" || c === "i") return String(Math.trunc(+v));
		return String(v);
	}); };
	const esc = (s) => String(s == null ? "" : s).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
	const $ = (id) => document.getElementById(id);
	function send(ch, obj) {
		const txt = typeof obj === "string" ? obj : JSON.stringify(obj || {});
		if (ML) ML.send(ch, txt); else if (window.hqMock) window.hqMock(ch, obj);
	}
	let escCaptured = false;
	function escCapture(on) { if (on === escCaptured) return; escCaptured = on; if (ML) ML.send("__escapecapture", on ? "1" : "0"); }

	// ------------------------------------------------------------ the game's numbers (src/Rules.h)
	const SLOTS = 250, LIMIT = 40000, MIN_CHARS = 500, PRESS_COST = 1000, TITLE_MAX = 25, TITLE_REP = 25, PW = 340, PH = 470;
	const LEVEL_XP = [0, 10, 30, 60, 100, 160, 240, 350, 500, 700];
	const LEVELS = [N("Unknown Scribbler"), N("Hopeful Writer"), N("Local Writer"), N("Published Author"), N("Known Author"), N("Respected Author"),
		N("Renowned Author"), N("Celebrated Author"), N("Famous Author"), N("Master of the Written Word")];
	const REPM = [1, 1.2, 1.4, 1.6, 1.8, 2, 2.25, 2.5, 2.75, 3];
	const GRADE = { Fine: 1.1, Good: 1, Smudged: .85 };
	const COVERS = [N("Knotwork Black"), N("Gilded Spine"), N("Weathered Tome"), N("Oxblood Corners"), N("Crimson Ledger"), N("Royal Plum"),
		N("Scholar's Crest"), N("Gilt Frame"), N("Arcane Star")];
	const DYES = [[N("Original"), "#6b4a29"], [N("Oxblood"), "#7a1e1a"], [N("Forest"), "#213620"], [N("Midnight"), "#1a2238"], [N("Ebony"), "#171412"], [N("Saddle"), "#6b462a"]];
	const ITEMS = [["paper", N("Roll of Paper"), 4], ["ink", N("Inkwell"), 1], ["charcoal", N("Charcoal"), 2], ["strips", N("Leather Strips"), 3], ["leather", N("Leather"), 10]];
	const TABS = [["desk", N("Writing desk")], ["prev", N("Preview")], ["bind", N("Bind cover")], ["lib", N("Library")], ["print", N("Print")], ["set", N("Settings")]];
	const DIK = { Escape: 1, Digit1: 2, Digit2: 3, Digit3: 4, Digit4: 5, Digit5: 6, Digit6: 7, Digit7: 8, Digit8: 9, Digit9: 10, Digit0: 11, Minus: 12, Equal: 13, Backspace: 14, Tab: 15, KeyQ: 16, KeyW: 17, KeyE: 18, KeyR: 19, KeyT: 20, KeyY: 21, KeyU: 22, KeyI: 23, KeyO: 24, KeyP: 25, BracketLeft: 26, BracketRight: 27, Enter: 28, ControlLeft: 29, KeyA: 30, KeyS: 31, KeyD: 32, KeyF: 33, KeyG: 34, KeyH: 35, KeyJ: 36, KeyK: 37, KeyL: 38, Semicolon: 39, Quote: 40, Backquote: 41, ShiftLeft: 42, Backslash: 43, KeyZ: 44, KeyX: 45, KeyC: 46, KeyV: 47, KeyB: 48, KeyN: 49, KeyM: 50, Comma: 51, Period: 52, Slash: 53, ShiftRight: 54, NumpadMultiply: 55, AltLeft: 56, Space: 57, CapsLock: 58, F1: 59, F2: 60, F3: 61, F4: 62, F5: 63, F6: 64, F7: 65, F8: 66, F9: 67, F10: 68, NumLock: 69, ScrollLock: 70, Numpad7: 71, Numpad8: 72, Numpad9: 73, NumpadSubtract: 74, Numpad4: 75, Numpad5: 76, Numpad6: 77, NumpadAdd: 78, Numpad1: 79, Numpad2: 80, Numpad3: 81, Numpad0: 82, NumpadDecimal: 83, F11: 87, F12: 88, NumpadEnter: 156, ControlRight: 157, NumpadDivide: 181, AltRight: 184, Home: 199, ArrowUp: 200, PageUp: 201, ArrowLeft: 203, ArrowRight: 205, End: 207, ArrowDown: 208, PageDown: 209, Insert: 210, Delete: 211 };
	const VKDIK = { 27: 1, 8: 14, 9: 15, 13: 28, 32: 57, 20: 58, 112: 59, 113: 60, 114: 61, 115: 62, 116: 63, 117: 64, 118: 65, 119: 66, 120: 67, 121: 68, 122: 87, 123: 88,
		36: 199, 38: 200, 33: 201, 37: 203, 39: 205, 35: 207, 40: 208, 34: 209, 45: 210, 46: 211, 192: 41, 189: 12, 187: 13, 219: 26, 221: 27, 186: 39, 222: 40, 220: 43, 188: 51, 190: 52, 191: 53,
		96: 82, 97: 79, 98: 80, 99: 81, 100: 75, 101: 76, 102: 77, 103: 71, 104: 72, 105: 73, 106: 55, 107: 78, 109: 74, 110: 83, 111: 181 };
	(function () { const row = (s, a) => [...s].forEach((c, i) => VKDIK[c.charCodeAt(0)] = a + i); row("1234567890", 2); row("QWERTYUIOP", 16); row("ASDFGHJKL", 30); row("ZXCVBNM", 44); })();
	const dikOf = (e) => DIK[e.code] || VKDIK[e.keyCode] || 0;

	// ------------------------------------------------------------ state
	let S = null;          // the save's state (the preview's `state`)
	let M = { lib: [], meshes: [], items: {}, key: { dik: 64, name: "F6" }, vols: [.5, .7, .8, .8], defs: [.5, .7, .8, .8], lang: "english", ntr: 0, result: "", ui: .8, fs: .9 };
	const SIZE_DEF = { ui: .8, fs: .9 };   // (Interface 80%, Text 90%: the sizes it comes with)
	let tab = "desk", open = false;
	const P = { book: 0, n: 5 };
	const U = { pop: null, armed: null, armedAt: 0, capture: false, pressWarn: "", pWarn: "", craft: null, craftFor: "", srcMode: false };

	const visible = (s) => String(s || "").replace(TAG, "");
	const num = (n) => Math.round(n).toLocaleString("en-US");
	const level = () => { const xp = S ? S.xp | 0 : 0; let l = 0; LEVEL_XP.forEach((v, i) => { if (xp >= v) l = i; }); return l; };
	const craftName = (c) => c >= .8 ? N("Fine") : c >= .5 ? N("Fair") : c >= .2 ? N("Thin") : N("Gibberish");
	const effOf = (k) => (M.lib[k] && M.lib[k].eff !== undefined) ? M.lib[k].eff : visible(S.lib[k].text).length * .6;
	const bookValue = (k, g) => Math.round((10 + .6 * Math.sqrt(Math.max(0, effOf(k)))) * REPM[level()] * GRADE[g || "Good"]);
	const saleFactor = (title) => { const n = (S.sold && S.sold[title]) | 0, L = 3 + level(); return n < L ? 1 : Math.max(.3, 1 - .2 * (n - L + 1)); };
	const coverSrc = (k, d, big) => "covers/" + (big ? "big/" : "") + "c" + (k | 0) + "_d" + (d | 0) + ".png";
	const coverLabel = (b) => ((b.dye | 0) > 0 ? t(DYES[b.dye | 0][0]) + " " : "") + t(COVERS[Math.min(8, b.cover | 0)]);
	const itemName = (k) => M.items[k] || t(ITEMS.find((i) => i[0] === k)[1]);
	const untitled = (s) => s ? s : t("Untitled");
	const cap = (s) => String(s || "").charAt(0).toUpperCase() + String(s || "").slice(1);

	let saveTimer = 0;
	function save() { clearTimeout(saveTimer); saveTimer = 0; if (S) send("hq", JSON.stringify(S)); }
	function saveSoon() { clearTimeout(saveTimer); saveTimer = setTimeout(save, 900); }
	function sound(n) { send("ui", { snd: n }); }

	let toastT = 0;
	function toast(m) { const el = $("toast"); el.textContent = m; el.classList.add("on"); clearTimeout(toastT); toastT = setTimeout(() => el.classList.remove("on"), 3200); }

	// ------------------------------------------------------------ Skyrim's book text: tags, tokens, pages (the preview's)
	const TAG = /<\/?(b|i|u)>|<p\s+align\s*=\s*['"]?(center|left|right)['"]?\s*>|<\/p>|<font\s+size\s*=\s*['"]?(\d+)['"]?\s*>|<\/font>|<br\s*\/?>|\[pagebreak\]/gi;
	function tokenize(txt, title, author) {
		const out = []; const st = { b: 0, i: 0, u: 0, size: 20, align: "justify" };
		const push = (w, o) => out.push(Object.assign({ t: "w", s: w, b: st.b, i: st.i, u: st.u, size: st.size, align: st.align }, o || {}));
		if (title !== undefined) {
			out.push({ t: "w", s: "", size: 20, align: "center", sp: 1 });
			title.split(/\s+/).filter(Boolean).forEach((w) => out.push({ t: "w", s: w, size: 38, align: "center", b: 0, i: 0 }));
			out.push({ t: "para" }); out.push({ t: "para" });
			(t("by") + " " + (author || t("Anonymous"))).split(/\s+/).forEach((w) => out.push({ t: "w", s: w, size: 20, align: "center", i: 1 }));
			out.push({ t: "brk" });
		}
		let last = 0; TAG.lastIndex = 0; let m;
		const text = (s) => { s.split("\n").forEach((line, k) => { if (k > 0) { out.push({ t: "para" }); if (st.align !== "justify" && !st.pEl) st.align = "justify"; } line.split(/[ \t]+/).filter(Boolean).forEach((w) => push(w)); }); };
		while ((m = TAG.exec(txt))) {
			text(txt.slice(last, m.index)); last = TAG.lastIndex; const g = m[0].toLowerCase();
			if (m[1]) st[m[1].toLowerCase()] = g[1] === "/" ? 0 : 1;
			else if (m[2]) { st.align = m[2].toLowerCase(); st.pEl = 1; out.push({ t: "para" }); }
			else if (g === "</p>") { st.align = "justify"; st.pEl = 0; }
			else if (m[3]) st.size = +m[3];
			else if (g === "</font>") st.size = 20;
			else if (g.startsWith("<br")) out.push({ t: "para" });
			else out.push({ t: "brk" });
		}
		text(txt.slice(last)); TAG.lastIndex = 0; return out;
	}
	function build(el, tok, a, b) {
		el.textContent = ""; let p = null, span = null, key = "";
		for (let k = a; k < b; k++) {
			const x = tok[k];
			if (x.t === "para") { if (p && !p.childNodes.length) p.appendChild(document.createElement("br")); p = null; continue; }
			if (x.t !== "w") continue;
			if (!p) { p = document.createElement("p"); p.style.textAlign = x.align === "justify" ? "justify" : x.align; el.appendChild(p); span = null; key = ""; }
			if (x.sp) { p.style.marginTop = "150px"; continue; }
			const kk = [x.b, x.i, x.u, x.size].join();
			if (kk !== key || !span) {
				span = document.createElement("span"); key = kk;
				if (x.b) span.style.fontWeight = "bold"; if (x.i) span.style.fontStyle = "italic"; if (x.u) span.style.textDecoration = "underline";
				if (x.size !== 20) { span.style.fontSize = (x.size * .75) + "px"; span.style.lineHeight = "1.15"; }
				p.appendChild(span);
			}
			span.appendChild(document.createTextNode(x.s + " "));
		}
	}
	function paginate(tok) {
		const meas = $("meas"); const pages = []; let s = 0; const n = tok.length;
		while (s < n) {
			while (s < n && (tok[s].t === "para" || tok[s].t === "brk")) s++;
			if (s >= n) break;
			let lim = s; while (lim < n && tok[lim].t !== "brk") lim++;
			let lo = s + 1, hi = lim, best = s + 1;
			const fits = (e) => { build(meas, tok, s, e); return meas.scrollHeight <= meas.clientHeight; };
			if (fits(hi)) best = hi; else { while (lo <= hi) { const m = (lo + hi) >> 1; if (fits(m)) { best = m; lo = m + 1; } else hi = m - 1; } }
			pages.push([s, best]); s = best;
		}
		return pages.length ? pages : [[0, 0]];
	}
	const pageCache = {};
	function pagesOf(b) {
		const k = (b.title || "") + "|" + (b.author || "") + "|" + (b.text || "").length + "|" + (b.text || "").slice(0, 64);
		if (!pageCache[k]) pageCache[k] = paginate(tokenize(b.text || "", untitled(b.title), b.author)).length;
		return pageCache[k];
	}

	// a two-page spread and its pager (the preview's Book)
	function Book(stage, pager) {
		const self = { tok: [], pages: [], i: 0, busy: 0, scale: 1.25 };
		const spread = document.createElement("div"); spread.className = "spread"; stage.appendChild(spread);
		pager.innerHTML = '<button class="btn" data-ml-sound="uiselecton">‹</button><span></span><button class="btn" data-ml-sound="uiselecton">›</button>';
		const [bp, lab, bn] = pager.children;
		const mk = (k, side) => {
			const d = document.createElement("div"); d.className = "page " + side;
			if (k < 0 || k >= self.pages.length) { d.classList.add("blank"); return d; }
			build(d, self.tok, ...self.pages[k]);
			if (k > 0) { const pn = document.createElement("div"); pn.className = "pn"; pn.textContent = k + 1; d.appendChild(pn); }
			return d;
		};
		function draw() {
			spread.textContent = "";
			spread.append(mk(self.i, "l"), mk(self.i + 1, "r"));
			spread.style.transform = "scale(" + self.scale + ")";
			stage.style.height = (PH * self.scale + 6) + "px";
			const last = Math.min(self.pages.length, self.i + 2);
			lab.textContent = last > self.i + 1 ? tf("Pages %d-%d of %d", self.i + 1, last, self.pages.length) : tf("Page %d of %d", self.i + 1, self.pages.length);
			bp.disabled = self.i <= 0; bn.disabled = self.i + 2 >= self.pages.length;
		}
		function turn(dir) {
			if (self.busy) return; const ni = self.i + dir * 2;
			if (ni < 0 || ni >= self.pages.length) return;
			if (!spread.animate) { self.i = ni; draw(); sound("page"); return; }
			self.busy = 1; sound("page");
			const f = dir > 0 ? mk(self.i + 1, "r") : mk(self.i, "l"), bk = dir > 0 ? mk(ni, "l") : mk(ni + 1, "r");
			f.classList.add("leaf"); bk.classList.add("leaf");
			f.style.left = dir > 0 ? PW + "px" : "0"; bk.style.left = dir > 0 ? "0" : PW + "px";
			f.style.transformOrigin = dir > 0 ? "left center" : "right center"; bk.style.transformOrigin = dir > 0 ? "right center" : "left center";
			if (dir > 0) spread.children[1].replaceWith(mk(ni + 1, "r")); else spread.children[0].replaceWith(mk(ni, "l"));
			spread.append(f, bk);
			const Pp = "perspective(1600px) ", H = 320, s1 = dir > 0 ? -90 : 90;
			f.animate([{ transform: Pp + "rotateY(0deg)" }, { transform: Pp + "rotateY(" + s1 + "deg)" }], { duration: H, easing: "ease-in", fill: "forwards" });
			const a = bk.animate([{ transform: Pp + "rotateY(" + (-s1) + "deg)" }, { transform: Pp + "rotateY(0deg)" }], { duration: H, delay: H, easing: "ease-out", fill: "both" });
			let done = false; const fin = () => { if (done) return; done = true; self.i = ni; self.busy = 0; draw(); };
			a.onfinish = fin; setTimeout(fin, H * 2 + 120);
		}
		bp.onclick = (e) => { e.stopPropagation(); turn(-1); }; bn.onclick = (e) => { e.stopPropagation(); turn(1); };
		spread.onclick = (e) => { const r = spread.getBoundingClientRect(); turn(e.clientX > r.left + r.width / 2 ? 1 : -1); };
		self.set = (tok, pages, keep) => { self.tok = tok; self.pages = pages; if (!keep) self.i = 0; self.i = Math.min(self.i - (self.i % 2), Math.max(0, pages.length - 1 - ((pages.length - 1) % 2))); draw(); };
		self.turn = turn; self.draw = draw;
		return self;
	}

	// ------------------------------------------------------------ the frame: header and tabs
	function renderTop() {
		const l = level(), xp = S ? S.xp | 0 : 0, top = l >= 9, lo = LEVEL_XP[l], hi = top ? lo : LEVEL_XP[l + 1];
		const f = top ? 1 : Math.max(0, Math.min(1, (xp - lo) / Math.max(1, hi - lo)));
		$("top").innerHTML = '<div class="brand">Hearthquill</div><div class="tag">' + esc(t("Write, bind, print and sell your own books")) + "</div>" +
			(S ? '<div class="purse"><div class="gold">' + num(S.gold | 0) + "<small>" + esc(t("gold")) + '</small></div><div class="rank" title="' +
			esc(top ? t("The highest reputation there is.") : tf("%d / %d reputation to %s", xp, hi, t(LEVELS[l + 1]))) + '"><div class="n">' + esc(t(LEVELS[l])) +
			" <i>· " + esc(tf("level %d", l + 1)) + '</i></div><div class="bar"><i style="width:' + (f * 100).toFixed(1) + '%"></i></div></div></div>' : '<div class="purse"></div>') +
			'<button class="x" data-act="close" data-ml-sound="cancel" title="' + esc(t("Close")) + '"><svg width="16" height="16" viewBox="0 0 16 16"><path d="M3 3 L13 13 M13 3 L3 13" stroke="currentColor" stroke-width="1.6"/></svg></button>';
	}
	function renderTabs() {
		$("tabs").innerHTML = TABS.map(([k, n]) => '<button class="tab' + (k === tab ? " on" : "") + '" data-act="tab" data-v="' + k + '" data-ml-sound="uiselecton">' + esc(t(n)) +
			(k === "lib" && S ? '<span class="c">(' + S.lib.length + ")</span>" : "") + "</button>").join("");
	}

	// ------------------------------------------------------------ views
	const V = {};
	function view(k) {
		if (!V[k]) { const d = document.createElement("div"); d.className = "view"; d.id = "v-" + k; $("content").appendChild(d); V[k] = d; }
		return V[k];
	}
	function show(k) {
		if (k === "sound") k = "set";
		if (!TABS.some((x) => x[0] === k)) k = "desk";
		if (tab === "desk" && k !== "desk") syncDesk();
		tab = k; closePop();
		Object.keys(V).forEach((x) => { V[x].hidden = x !== k; });
		render();
	}
	function render() {
		if (!S) return;
		renderTop(); renderTabs();
		view(tab).hidden = false;
		({ desk: renderDesk, prev: renderPrev, bind: renderBind, lib: renderLib, print: renderPrint, set: renderSet })[tab]();
		escCapture(open);
	}

	// ---------------------------------------------------------------- writing desk
	let ed = null, deskBuilt = false, lastKey = 0, effTick = 0;
	const curDraft = () => S.drafts.find((d) => d.id === S.cur);
	const isEmpty = () => !visible(S.text).trim();
	function isDirty() { if (isEmpty()) return false; const d = curDraft(); return !d || d.title !== S.title || d.author !== S.author || d.text !== S.text; }
	function freshEffort(text) { const n = visible(text).length * .6; return { typed: n, pasted: 0, secs: n / 5 }; }
	function saveDraft(quiet) {
		if (isEmpty()) return false;
		let d = curDraft();
		if (!d) { d = { id: "d" + Date.now() }; S.drafts.unshift(d); S.cur = d.id; }
		Object.assign(d, { title: S.title, author: S.author, text: S.text, saved: Date.now(), eff: S.eff });
		save(); updDeskMeta();
		if (!quiet) toast(tf("Saved \"%s\" to your drafts", untitled(S.title)));
		return true;
	}
	function loadDesk(ti, a, x, id, eff) {
		S.cur = id || null; S.title = ti; S.author = a; S.text = x; S.eff = eff && typeof eff === "object" ? eff : freshEffort(x);
		if (deskBuilt) { $("dTitle").value = ti; $("dAuthor").value = a; loadEditor(x); updDeskMeta(); }
	}
	function leaveCurrent() { if (isDirty() && saveDraft(true)) toast(tf("Saved \"%s\" to your drafts", untitled(S.title))); }

	// markup -> editor blocks (the preview's load) and back (serialize)
	function inline(el, str) {
		const re = /<(\/?)(b|i)>|<[^>]*>/gi; let last = 0, m, cur = el; const stack = [el];
		const txt = (s) => { if (s) cur.appendChild(document.createTextNode(s)); };
		while ((m = re.exec(str))) {
			txt(str.slice(last, m.index)); last = re.lastIndex;
			if (m[2]) { const tg = m[2].toLowerCase(); if (!m[1]) { const n = document.createElement(tg); cur.appendChild(n); stack.push(n); cur = n; } else if (stack.length > 1 && cur.tagName.toLowerCase() === tg) { stack.pop(); cur = stack[stack.length - 1]; } }
		}
		txt(str.slice(last));
	}
	function pbBlock() { const d = document.createElement("div"); d.className = "pb"; d.contentEditable = "false"; d.textContent = t("Page break"); return d; }
	function loadEditor(markup) {
		if (U.srcMode) { ed.textContent = markup; return; }
		ed.textContent = "";
		const lines = markup.replace(/\r/g, "").replace(/\s*\[pagebreak\]\s*/gi, "\n[pagebreak]\n").split("\n");
		let center = false;
		for (const line of lines) {
			if (/^\[pagebreak\]$/i.test(line.trim())) { ed.appendChild(pbBlock()); continue; }
			const d = document.createElement("div");
			const o = /<p\s+align\s*=\s*['"]?center['"]?\s*>/i.test(line), c = /<\/p>/i.test(line);
			if (o) center = true;
			if (center) d.classList.add("c");
			const fm = line.match(/<font\s+size\s*=\s*['"]?(\d+)['"]?\s*>/i); if (fm && +fm[1] >= 28) d.classList.add("h");
			if (c) center = false;
			inline(d, line); if (!d.textContent) d.appendChild(document.createElement("br")); ed.appendChild(d);
		}
		if (!ed.firstChild) { const d = document.createElement("div"); d.appendChild(document.createElement("br")); ed.appendChild(d); }
	}
	function inl(n) {
		let o = "";
		n.childNodes.forEach((c) => {
			if (c.nodeType === 3) { o += c.nodeValue.replace(/ /g, " "); return; }
			if (c.nodeType !== 1) return; const tg = c.tagName, st = c.style || {};
			if (tg === "BR") return;
			let inner = inl(c);
			const b = tg === "B" || tg === "STRONG" || +st.fontWeight >= 600 || st.fontWeight === "bold", i = tg === "I" || tg === "EM" || st.fontStyle === "italic";
			if (i) inner = "<i>" + inner + "</i>"; if (b) inner = "<b>" + inner + "</b>";
			if (tg === "DIV" || tg === "P") inner += "\n"; o += inner;
		});
		return o;
	}
	function serialize() {
		if (U.srcMode) return ed.innerText.replace(/\n$/, "");
		const out = []; let loose = null;
		const flush = () => { if (loose !== null) { out.push(loose); loose = null; } };
		ed.childNodes.forEach((n) => {
			if (n.nodeType === 1 && (n.tagName === "DIV" || n.tagName === "P")) {
				flush();
				if (n.classList.contains("pb")) { out.push("[pagebreak]"); return; }
				inl(n).replace(/\n$/, "").split("\n").forEach((x) => {
					if (n.classList.contains("h")) x = x ? "<font size='32'>" + x + "</font>" : x;
					if (n.classList.contains("c")) x = "<p align='center'>" + x + "</p>";
					out.push(x);
				});
			} else { const x = n.nodeType === 3 ? n.nodeValue : (n.tagName === "BR" ? "" : inl({ childNodes: [n] })); loose = (loose || "") + x; }
		});
		flush(); return out.join("\n");
	}
	function syncDesk() {
		if (!deskBuilt || !S) return;
		S.title = $("dTitle").value.slice(0, TITLE_MAX); S.author = $("dAuthor").value;
		S.text = serialize();
	}
	const room = () => LIMIT - visible(S.text).length;
	function flashWarn(m) { const w = $("dWarn"); if (w) { w.textContent = m; setTimeout(() => { if (w.textContent === m) w.textContent = ""; }, 3200); } }
	function curBlock() { const sel = getSelection(); if (!sel.rangeCount) return null; let n = sel.getRangeAt(0).startContainer; if (!ed.contains(n)) return null; while (n && n.parentNode !== ed) n = n.parentNode; return n && n.nodeType === 1 ? n : null; }
	function selBlocks() { const sel = getSelection(); if (!sel.rangeCount) return []; const r = sel.getRangeAt(0); return [...ed.children].filter((b) => !b.classList.contains("pb") && r.intersectsNode(b)); }
	function updateTools() {
		if (!deskBuilt) return;
		const inEd = ed.contains(getSelection().anchorNode) && !U.srcMode; const b = inEd ? curBlock() : null;
		let qb = false, qi = false; try { qb = inEd && document.queryCommandState("bold"); qi = inEd && document.queryCommandState("italic"); } catch (e) { }
		const st = { b: qb, i: qi, h: !!(b && b.classList.contains("h")), c: !!(b && b.classList.contains("c")), src: U.srcMode };
		document.querySelectorAll("#v-desk .tool").forEach((x) => { const k = x.dataset.t; x.classList.toggle("on", !!st[k]); if (k !== "src") x.disabled = U.srcMode; });
	}
	function updDeskMeta() {
		if (!deskBuilt) return;
		const v = visible(S.text), n = v.length, w = (v.match(/\S+/g) || []).length;
		const m = $("dMeter"); m.classList.toggle("full", n >= LIMIT);
		m.innerHTML = tf("%s / %s characters  ·  %s words", "<b>" + num(n) + "</b>", num(LIMIT), "<b>" + num(w) + "</b>");
		const st = $("dState"), d = curDraft();
		if (isDirty()) { st.textContent = t("Unsaved changes"); st.className = "state dirty"; }
		else if (d && d.saved) { const tm = new Date(d.saved); st.textContent = tf("Saved %s", tm.getHours() + ":" + String(tm.getMinutes()).padStart(2, "0")); st.className = "state"; }
		else { st.textContent = ""; st.className = "state"; }
	}
	function onEdited() { S.text = serialize(); updDeskMeta(); saveSoon(); escCapture(true); }
	function buildDesk() {
		const v = view("desk");
		v.innerHTML = '<div class="desk"><div class="meta"><div class="field"><label>' + esc(t("Title")) + '</label><input class="input" id="dTitle" style="width:400px" maxlength="' + TITLE_MAX + '"></div>' +
			'<div class="field"><label>' + esc(t("Author")) + '</label><input class="input" id="dAuthor" style="width:300px"></div><div class="meter" id="dMeter"></div></div>' +
			'<div class="tools"><button class="btn sm tool" data-t="h">' + esc(t("Heading")) + '</button><button class="btn sm tool" data-t="c">' + esc(t("Centre")) + '</button>' +
			'<button class="btn sm tool" data-t="b">' + esc(t("Bold")) + '</button><button class="btn sm tool" data-t="i">' + esc(t("Italic")) + '</button><span class="sep"></span>' +
			'<button class="btn sm tool" data-t="pb">' + esc(t("Page break")) + '</button><button class="btn sm tool" data-t="src">' + esc(t("Show tags")) + '</button>' +
			'<div class="state" id="dState"></div></div>' +
			'<div class="sheet"><div class="ed" id="dEd" contenteditable="true" spellcheck="false"></div></div>' +
			'<div class="acts"><button class="btn" data-act="saveDraft" data-ml-sound="uiselecton">' + esc(t("Save book")) + '</button><button class="btn" data-act="newBook" data-ml-sound="uiselecton">' + esc(t("New book")) + '</button>' +
			'<span class="warn" id="dWarn"></span><span class="grow"></span><button class="btn" data-act="tab" data-v="prev" data-ml-sound="uiselecton">' + esc(t("Preview")) + '</button>' +
			'<button class="btn main" data-act="tab" data-v="bind" data-ml-sound="uiselecton">' + esc(t("Bind cover")) + "</button></div></div>";
		ed = $("dEd");
		try { document.execCommand("defaultParagraphSeparator", false, "div"); } catch (e) { }
		const ti = $("dTitle"), au = $("dAuthor");
		ti.addEventListener("input", () => { if (ti.value.length > TITLE_MAX) ti.value = ti.value.slice(0, TITLE_MAX); S.title = ti.value; updDeskMeta(); saveSoon(); });
		au.addEventListener("input", () => { S.author = au.value; updDeskMeta(); saveSoon(); });
		ed.addEventListener("keydown", () => { lastKey = performance.now(); });
		ed.addEventListener("beforeinput", (e) => {
			if (!/^insert/.test(e.inputType) || e.inputType === "insertParagraph" || e.inputType === "insertFromPaste") return;
			const add = (e.data || "").length;
			if (add > room()) { e.preventDefault(); flashWarn(t("That would go past the 40,000-character limit.")); return; }
			if (S.eff) S.eff.typed = (S.eff.typed || 0) + add;
		});
		ed.addEventListener("paste", (e) => {
			e.preventDefault(); let x = ((e.clipboardData && e.clipboardData.getData("text/plain")) || "").replace(/\r/g, "");
			const r = room(); if (x.length > r) { x = x.slice(0, Math.max(0, r)); flashWarn(t("Pasted text was cut at the 40,000-character limit.")); }
			if (x) { if (S.eff) S.eff.pasted = (S.eff.pasted || 0) + x.length; document.execCommand("insertText", false, x); }
		});
		ed.addEventListener("input", (e) => {
			if (!U.srcMode && e.inputType === "insertParagraph") { const b = curBlock(); if (b) { b.classList.remove("h"); if (b.classList.contains("pb")) { b.className = ""; b.removeAttribute("contenteditable"); } } }
			onEdited(); updateTools();
		});
		document.addEventListener("selectionchange", updateTools);
		v.querySelectorAll(".tool").forEach((btn) => {
			btn.addEventListener("mousedown", (e) => e.preventDefault());
			btn.onclick = () => {
				const k = btn.dataset.t;
				if (k === "src") { S.text = serialize(); U.srcMode = !U.srcMode; ed.classList.toggle("src", U.srcMode); loadEditor(S.text); updateTools(); ed.focus(); return; }
				if (!ed.contains(getSelection().anchorNode)) ed.focus();
				if (k === "b" || k === "i") document.execCommand(k === "b" ? "bold" : "italic");
				else if (k === "h" || k === "c") { const bs = selBlocks(); if (!bs.length) { const c = curBlock(); if (c) bs.push(c); } const on = !bs.every((b) => b.classList.contains(k)); bs.forEach((b) => b.classList.toggle(k, on)); }
				else if (k === "pb") {
					const c = curBlock() || ed.lastElementChild; const pb = pbBlock();
					const nx = document.createElement("div"); nx.appendChild(document.createElement("br"));
					c.after(pb, nx); const r = document.createRange(); r.setStart(nx, 0); r.collapse(true); const s = getSelection(); s.removeAllRanges(); s.addRange(r);
				}
				onEdited(); updateTools();
			};
		});
		deskBuilt = true;
		// the time spent writing: while keys are going (a key in the last 5 s)
		clearInterval(effTick);
		effTick = setInterval(() => { if (open && S && tab === "desk" && performance.now() - lastKey < 5000) { if (!S.eff) S.eff = freshEffort(S.text); S.eff.secs = (S.eff.secs || 0) + 1; } }, 1000);
	}
	function renderDesk() {
		if (!deskBuilt) buildDesk();
		const ti = $("dTitle"), au = $("dAuthor");
		if (document.activeElement !== ti) ti.value = S.title || "";
		if (document.activeElement !== au) au.value = S.author || "";
		if (ed.dataset.loaded !== "1") { loadEditor(S.text || ""); ed.dataset.loaded = "1"; }
		updDeskMeta(); updateTools();
	}

	// ---------------------------------------------------------------- preview
	let prevBook = null;
	function renderPrev() {
		const v = view("prev");
		if (!prevBook) { v.innerHTML = '<div class="stagebox"><div class="bookstage" id="pStage"></div><div class="pager" id="pPager"></div></div>'; prevBook = Book($("pStage"), $("pPager")); }
		const tok = tokenize(S.text || "", untitled(S.title), S.author);
		prevBook.set(tok, paginate(tok), true);
	}

	// ---------------------------------------------------------------- read (a bound book, over the menu)
	let readBook = null;
	function openReader(b) {
		const r = $("reader"); r.hidden = false;
		r.innerHTML = '<div class="rtitle">' + esc(b.title) + '</div><button class="btn rclose" data-act="closeReader" data-ml-sound="cancel">' + esc(t("Close")) + '</button><div class="stagebox"><div class="bookstage" id="rStage"></div><div class="pager" id="rPager"></div></div>';
		readBook = Book($("rStage"), $("rPager")); readBook.scale = 1.45;
		const tok = tokenize(b.text || "", b.title, b.author); readBook.set(tok, paginate(tok));
		sound("bookopen");
	}
	function closeReader() { $("reader").hidden = true; $("reader").innerHTML = ""; readBook = null; }

	// ---------------------------------------------------------------- bind
	function askCraft() {
		const key = (S.text || "").length + "|" + JSON.stringify(S.eff || {}) + "|" + (S.text || "").slice(-64);
		if (U.craftFor === key) return;
		U.craftFor = key; U.craft = null;
		send("ui", { q: "craft", text: S.text || "", eff: S.eff || freshEffort(S.text || "") });
	}
	function renderBind() {
		const cover = Math.max(0, Math.min(8, S.cover | 0)), dye = Math.max(0, Math.min(5, S.dye | 0));
		const v = visible(S.text), full = S.lib.length >= SLOTS, empty = isEmpty(), short = v.length < MIN_CHARS;
		askCraft();
		const mesh = (M.meshes[cover] && M.meshes[cover][dye]) || "";
		let h = '<div class="bind"><div class="panel left"><div class="cover"><img src="' + coverSrc(cover, dye, true) + '"></div>' +
			'<div class="cname"><button class="btn" data-act="cover" data-v="-1" data-ml-sound="uiselecton">‹</button><div class="t">' + esc(t(COVERS[cover])) +
			'</div><button class="btn" data-act="cover" data-v="1" data-ml-sound="uiselecton">›</button></div><div class="csub">' + esc(tf("Cover %d of 9  ·  %s", cover + 1, t(DYES[dye][0]))) + "</div>" +
			'<div class="dyes">' + DYES.map((d, k) => '<button class="dye' + (k === dye ? " on" : "") + '" style="background:' + d[1] + '" data-act="dye" data-v="' + k + '" title="' + esc(t(d[0])) + '" data-ml-sound="uiselecton"></button>').join("") + "</div>" +
			'<div class="thumbs">' + COVERS.map((c, k) => '<button class="thumb' + (k === cover ? " on" : "") + '" data-act="coverTo" data-v="' + k + '" title="' + esc(t(c)) + '" data-ml-sound="uiselecton"><img src="' + coverSrc(k, dye) + '"></button>').join("") + "</div></div>";
		const craft = U.craft;
		h += '<div class="panel"><div class="head">' + esc(t("Bind your book")) + '</div><div class="kv">' +
			'<div class="k">' + esc(t("Title")) + '</div><div class="v t">' + esc(untitled(S.title)) + "</div>" +
			'<div class="k">' + esc(t("Author")) + '</div><div class="v t">' + esc(S.author || t("Anonymous")) + "</div>" +
			'<div class="k">' + esc(t("Length")) + '</div><div class="v">' + esc(tf("%s characters, %d pages", num(v.length), pagesOf({ title: S.title, author: S.author, text: S.text }))) + "</div>" +
			'<div class="k">' + esc(t("Craft")) + '</div><div class="v">' + (craft ? esc(tf("%s: %s of its characters count toward its worth and its readers", t(craftName(craft.craft)), num(craft.eff))) : '<span style="color:var(--dd-faint)">' + esc(t("Reading it over...")) + "</span>") + "</div>" +
			'<div class="k">' + esc(t("Cover")) + '</div><div class="v">' + esc(t(COVERS[cover]) + ", " + t(DYES[dye][0])) + "</div>" +
			'<div class="k">' + esc(t("Game mesh")) + '</div><div class="v" style="color:var(--dd-muted)">' + esc(mesh) + "</div></div>" +
			'<p class="hint">' + esc(t("Once it's bound, the cover is locked, so every copy you print looks the same. There are 9 vanilla covers, each in its own colour or one of 5 recolours.")) + "</p>" +
			'<div class="row" style="margin-top:18px"><button class="btn main" data-act="bind"' + (full || empty ? " disabled" : "") + ' data-ml-sound="uiselecton">' + esc(t("Bind book")) + '</button>' +
			'<button class="btn" data-act="tab" data-v="desk" data-ml-sound="uiselecton">' + esc(t("Back to writing")) + "</button></div>" +
			(full ? '<p class="hint bad" style="margin-top:12px">' + esc(t("All 250 book slots are used.")) + "</p>" : empty ? '<p class="hint bad" style="margin-top:12px">' + esc(t("Write something first.")) + "</p>" :
				short ? '<p class="hint" style="margin-top:12px">' + esc(tf("A book needs at least %d characters before it's worth printing.", MIN_CHARS)) + "</p>" : "") +
			"</div></div>";
		view("bind").innerHTML = h;
	}
	function pickCover(c, d) { S.cover = c; S.dye = d; save(); renderBind(); }
	function bindBook() {
		syncDesk();
		if (S.lib.length >= SLOTS || isEmpty()) return;
		const cover = S.cover | 0, dye = S.dye | 0;
		S.lib.push({ title: S.title || "Untitled", author: S.author || "Anonymous", cover, dye, text: S.text, eff: S.eff || freshEffort(S.text) });
		toast(tf("Bound \"%s\" in %s: slot %d of %d", untitled(S.title), (dye ? t(DYES[dye][0]) + " " : "") + t(COVERS[cover]), S.lib.length, SLOTS));
		S.drafts = S.drafts.filter((d) => d.id !== S.cur);
		loadDesk("", S.author || "Dragonborn", "", null);
		save(); show("lib");
	}

	// ---------------------------------------------------------------- library
	function armed(id) { return U.armed === id && performance.now() - U.armedAt < 3000; }
	function arm(id) { U.armed = id; U.armedAt = performance.now(); setTimeout(() => { if (U.armed === id) { U.armed = null; render(); } }, 3100); }
	function renderLib() {
		let h = '<div class="lib scroll">';
		h += '<div class="head">' + esc(t("Drafts")) + '<span class="side">' + esc(tf("Book slots  %d / %d", S.lib.length, SLOTS)) + "</span></div>";
		h += '<p class="hint">' + esc(t("Saved books you're still writing. Drafts don't use a book slot until you bind them.")) + "</p>";
		if (!S.drafts.length) h += '<div class="empty">' + esc(t("No saved drafts. Use Save book on the writing desk.")) + "</div>";
		else {
			h += '<div class="cards drafts">';
			S.drafts.forEach((d, k) => {
				const v = visible(d.text), ex = v.replace(/\s+/g, " ").trim().slice(0, 140), onDesk = d.id === S.cur, id = "d" + k;
				h += '<div class="card"><div class="t">' + esc(untitled(d.title)) + '</div><div class="ex">' + esc(ex || t("(no text yet)")) + '</div><div class="s">' +
					esc(tf("%s characters", num(v.length))) + (onDesk ? ' <span class="on">' + esc(t("· on the desk")) + "</span>" : "") + "</div>" +
					'<div class="foot"><button class="btn sm" data-act="openDraft" data-v="' + k + '" data-ml-sound="uiselecton">' + esc(t("Open")) + "</button>" +
					'<button class="btn sm r" data-act="askDelDraft" data-v="' + k + '" data-ml-sound="uiselecton">' + esc(t("Delete")) + "</button></div></div>";
			});
			h += "</div>";
		}
		h += '<div class="head mt">' + esc(t("Bound books")) + "</div>";
		if (!S.lib.length) h += '<div class="empty">' + esc(t("No bound books yet. Write one on the desk, then bind its cover.")) + "</div>";
		else {
			h += '<div class="cards books">';
			S.lib.forEach((b, k) => {
				const id = "b" + k, got = (S.titleRep && S.titleRep[b.title]) || 0, c = M.lib[k] ? M.lib[k].craft : null;
				h += '<div class="card"><div class="cv"><img src="' + coverSrc(b.cover, b.dye) + '"></div><div class="t">' + esc(b.title) + '</div><div class="s">' + esc(t("by") + " " + b.author) + "</div>" +
					'<div class="s">' + esc(coverLabel(b)) + "  ·  " + esc(tf("%s characters", num(visible(b.text).length))) + "</div>" +
					'<div class="worth">' + esc(tf("Worth %sg a copy", num(bookValue(k, "Good")))) + "</div>" +
					(c !== null && c !== undefined ? '<div class="s"' + (c < .5 ? ' style="color:#e8907c"' : "") + ' title="' + esc(t("What a book is worth, and the reputation its readers bring, comes from the writing in it:\nwhat you typed (pasted text counts half), the time spent, and whether it reads as real writing.")) + '">' + esc(tf("Craft: %s", t(craftName(c)))) + "</div>" : "") +
					'<div class="rep' + (got >= TITLE_REP ? " full" : "") + '">' + esc(tf("Reputation %d / %d", Math.floor(got), TITLE_REP)) + '</div><div class="bar"><i style="width:' + Math.min(100, got / TITLE_REP * 100).toFixed(1) + '%"></i></div>' +
					'<div class="foot"><button class="btn sm" data-act="read" data-v="' + k + '">' + esc(t("Read")) + '</button><button class="btn sm" data-act="printBook" data-v="' + k + '" data-ml-sound="uiselecton">' + esc(t("Print")) + "</button>" +
					'<button class="btn sm r" data-act="askDelBook" data-v="' + k + '" title="' + esc(t("Delete this book: its copies in your pack go too")) + '" data-ml-sound="uiselecton">' + esc(t("Delete")) + "</button></div></div>";
			});
			h += "</div>";
		}
		if (S.press) {
			h += '<div class="head mt">' + esc(t("Printed copies in your pack")) + "</div>";
			h += '<p class="hint">' + esc(t("Sell them to any merchant who buys books: general goods traders, court wizards, the College's librarian, Khajiit caravans. A day after you sell them, townsfolk have bought and read them: that's where reputation comes from, more for well-written books and Fine copies, little for Smudged ones, and at most 25 from any one title. Each title sells at full price for the first few copies a week, then for less, so writing new books pays better than flooding one.")) + "</p>";
			let waiting = 0; (S.readers || []).forEach((r) => { waiting += r.n | 0; });
			if (waiting > 0) h += '<div class="waiting">' + esc(tf("On merchants' shelves: %d %s, waiting for readers", waiting, waiting === 1 ? t("copy") : t("copies"))) + "</div>";
			if (!S.stock.length) h += '<div class="empty">' + esc(t("None in your pack.")) + "</div>";
			else {
				h += '<table class="tbl"><tr><th>' + esc(t("Book")) + "</th><th>" + esc(t("Grade")) + '</th><th class="num">' + esc(t("Worth a copy")) + '</th><th class="num">' + esc(t("In your pack")) + "</th></tr>";
				S.stock.forEach((s2) => {
					const b = S.lib[s2.book | 0]; if (!b) return;
					const g = s2.grade || "Good", f = saleFactor(b.title), val = Math.round(bookValue(s2.book | 0, g) * f);
					h += '<tr><td class="t">' + esc(b.title) + '</td><td class="' + (g === "Fine" ? "fine" : g === "Smudged" ? "smudged" : "") + '">' + esc(t(g)) + '</td><td class="num">' + num(val) + "g" +
						(f < 1 ? ' <span style="color:var(--dd-muted)">' + esc(tf("(market %d%%)", Math.round(f * 100))) + "</span>" : "") + '</td><td class="num">' + (s2.n | 0) + "</td></tr>";
				});
				h += "</table>";
			}
		}
		h += "</div>";
		const v = view("lib"), sc = v.firstChild ? v.firstChild.scrollTop : 0;
		v.innerHTML = h; if (v.firstChild) v.firstChild.scrollTop = sc;
	}
	function deleteBook(k) {
		const ti = S.lib[k].title;
		S.lib.splice(k, 1);
		S.stock = S.stock.filter((s2) => (s2.book | 0) !== k).map((s2) => ((s2.book | 0) > k ? Object.assign({}, s2, { book: (s2.book | 0) - 1 }) : s2));
		M.lib.splice(k, 1);
		if (P.book === k) P.book = 0; else if (P.book > k) P.book--;
		S.libDeleted = [k]; save(); delete S.libDeleted;
		toast(tf("Deleted \"%s\"", ti));
	}

	// ---------------------------------------------------------------- print
	function renderPrint() {
		const v = view("print");
		if (!S.press) {
			v.innerHTML = '<div class="panel" style="width:700px"><div class="head">' + esc(t("No press yet")) + '</div><p class="hint text">' +
				esc(t("Printing copies takes a printing press. Buy one and print from here, any time the menu is open.")) + '</p><div class="row" style="margin-top:14px"><button class="btn main" data-act="buyPress">' +
				esc(t("Buy a printing press, 1,000g")) + "</button></div>" + (U.pressWarn ? '<p class="hint bad" style="margin-top:12px">' + esc(U.pressWarn) + "</p>" : "") + "</div>";
			return;
		}
		if (!S.lib.length) { v.innerHTML = '<div class="panel" style="width:700px"><div class="head">' + esc(t("Print run")) + '</div><p class="hint">' + esc(t("Bind a book first: only bound books can be printed.")) + "</p></div>"; return; }
		if (P.book >= S.lib.length) P.book = 0;
		const b = S.lib[P.book], pages = pagesOf(b), vis = visible(b.text), n = P.n;
		let ok = true, per = 0;
		let rows = "";
		ITEMS.forEach(([key, , val]) => {
			const have = (S.inv && S.inv[key]) | 0, short = have < n; ok = ok && !short; per += n * val;
			rows += '<tr><td class="t">' + esc(itemName(key)) + '</td><td class="num">' + n + '</td><td class="num"' + (short ? ' style="color:#e8907c"' : "") + ">" + have + "</td><td>" +
				(short ? '<button class="btn sm" data-act="buy" data-v="' + key + '">' + esc(tf("Buy %d (%dg)", n - have, (n - have) * val)) + "</button>" : "") + "</td></tr>";
		});
		per /= n;
		const good = bookValue(P.book, "Good"), long = vis.length >= MIN_CHARS;
		let h = '<div class="print"><div class="panel"><div class="head">' + esc(t("Print run")) + "</div>" +
			'<div class="field" style="margin-bottom:6px"><label style="width:90px">' + esc(t("Book")) + '</label><button class="pick" data-act="pickBook" id="pickBook">' + esc(b.title) + "</button></div>" +
			'<p class="hint" style="margin-left:100px">' + esc(tf("%s characters  ·  %d pages  ·  %s", num(vis.length), pages, coverLabel(b))) + "</p>" +
			'<div class="field" style="margin:8px 0 14px"><label style="width:90px">' + esc(t("Copies")) + '</label><div class="stepper"><button class="btn" data-act="copies" data-v="-1">−</button><div class="n">' + n +
			'</div><button class="btn" data-act="copies" data-v="1">+</button></div><span class="hint" style="margin:0 0 0 10px">' + esc(t("one sheet and one of each material a copy")) + "</span></div>" +
			'<table class="tbl"><tr><th>' + esc(t("Material")) + '</th><th class="num">' + esc(t("Need")) + '</th><th class="num">' + esc(t("Have")) + '</th><th style="width:170px"></th></tr>' + rows + "</table>" +
			'<div class="grades">' + [["Fine", N("Fine  +10%"), "fine"], ["Good", N("Good"), ""], ["Smudged", N("Smudged  -15%"), "smudged"]].map(([g, nm, cl]) =>
				'<div class="grade ' + cl + '"><div class="g">' + esc(tf("%s gold", num(bookValue(P.book, g)))) + '</div><div class="n">' + esc(t(nm)) + "</div></div>").join("") + "</div>" +
			'<p class="hint">' + esc(tf("A copy's worth by its grade. Materials come to about %.0fg a copy (%d%% of a Good copy).", per, Math.round(per / Math.max(1, good) * 100))) + "</p>" +
			'<div class="row" style="margin-top:12px"><button class="btn main" data-act="start"' + (ok && long ? "" : " disabled") + ">" + esc(t("Start printing")) + "</button></div>";
		const warn = !long ? tf("A book needs at least %d characters before it's worth printing.", MIN_CHARS) : ok ? U.pWarn : t("You need more materials. Buy what's missing above (at vanilla item value).");
		if (warn) h += '<p class="hint bad" style="margin-top:10px">' + esc(warn) + "</p>";
		h += '</div><div class="panel">';
		if (M.result) {
			const lines = M.result.split("\n");
			h += '<div class="head">' + esc(lines[0]) + '</div><div class="result">' + lines.slice(1).filter(Boolean).map((l) => '<p class="hint text">' + esc(l) + "</p>").join("") + "</div>";
		} else {
			h += '<div class="head">' + esc(t("The press is ready")) + '</div><p class="hint text">' + esc(t("Pick a book and how many copies, then start printing. A run is four steps at the press, and how well you do each sets the copies' grade.")) + '</p><div class="steps">';
			[[N("Ink the type"), N("Roll ink over the raised type. Even it out, don't flood it: badly inked type smudges every copy.")],
			[N("Lay the paper"), N("Set a sheet on the inked type, square to it. Each copy is a sheet of its own.")],
			[N("Pull the press"), N("Haul the bar round and let go in the gold band, twice.")],
			[N("Bind the book"), N("Punch the holes, sew them, cut the cover along the scored line, paste it, set the book on and fold the leather over.")]].forEach(([a, s], i) => {
				h += '<div class="step"><div class="num"><span>' + (i + 1) + '</span></div><div><div class="t">' + esc(t(a)) + '</div><div class="s">' + esc(t(s)) + "</div></div></div>";
			});
			h += "</div>";
		}
		h += '<div class="credit">' + esc(t("Press model: \"Colonial Printing Press\" by morzenmebs, CC BY 4.0, reduced, split into working parts and retextured. Ink roller, binding tools and hide made for this mod. Book covers and leather texture are vanilla Skyrim.")) + "</div></div></div>";
		v.innerHTML = h;
	}
	function openPicker(btn) {
		const r = btn.getBoundingClientRect(), k = parseFloat(getComputedStyle($("stage")).getPropertyValue("--k")) || 1;
		const pop = $("pop");
		pop.innerHTML = '<div class="menu" style="left:' + (r.left / k - parseFloat($("stage").style.left || 0) / k) + "px;top:" + ((r.bottom - parseFloat($("stage").style.top || 0)) / k + 4) + "px;width:" + (r.width / k) + 'px">' +
			S.lib.map((b, i) => '<button class="' + (i === P.book ? "on" : "") + '" data-act="setBook" data-v="' + i + '">' + esc(b.title) + "</button>").join("") + "</div>";
		U.pop = "book";
	}
	function closePop() { if (U.pop) { $("pop").innerHTML = ""; U.pop = null; } }
	// a question before something that can't be undone: its own dialog, Delete in red
	function confirmBox(title, text, act, v) {
		$("pop").innerHTML = '<div class="scrim" data-act="cancelPop"></div><div class="dialog"><div class="dtitle">' + esc(title) + '</div><p class="hint text">' + esc(text) + '</p><div class="row end">' +
			'<button class="btn" data-act="cancelPop" data-ml-sound="cancel">' + esc(t("Cancel")) + '</button><button class="btn main" data-act="' + act + '" data-v="' + v + '" data-ml-sound="uiselecton">' + esc(t("Delete")) + "</button></div></div>";
		U.pop = "confirm";
	}

	// ---------------------------------------------------------------- settings
	const VOL = [[N("Master"), N("Everything below")], [N("Printing press"), N("The press's creaks and thud, the carriage, the paper, the ink roller")],
	[N("Binding bench"), N("The awl, needle and thread, the shears, the paste brush, the leather")], [N("Shop and reader"), N("Coins when buying and selling, opening a book, turning its pages")]];
	function renderSet() {
		let h = '<div class="settings scroll" style="height:100%"><div class="head">' + esc(t("Hotkey")) + "</div>" +
			'<div class="set"><div class="main"><div class="t">' + esc(t("Menu key")) + '</div><div class="s">' + esc(t("The key that opens and closes this menu.")) + "</div></div>" +
			(U.capture ? '<span class="chip red">' + esc(t("Press a key...  (Esc cancels)")) + "</span>" : '<span class="key">' + esc(M.key.name) + "</span>") +
			'<button class="btn sm' + (U.capture ? " on" : "") + '" data-act="bindKey" data-ml-sound="uiselecton">' + esc(U.capture ? t("Cancel") : t("Change")) + "</button>" +
			'<button class="btn sm" data-act="resetKey"' + (M.key.dik === 64 ? " disabled" : "") + ">" + esc(t("Reset")) + "</button>" +
			'<button class="btn sm" data-act="unbindKey"' + (M.key.dik === 0 ? " disabled" : "") + ">" + esc(t("Unbind")) + "</button></div>" +
			(M.key.dik === 0 ? '<p class="hint" style="margin:4px 14px 0">' + esc(t("No key: open the menu from Hearthhub, SKSE Menu Framework or the press.")) + "</p>" : "");
		h += '<div class="head mt">' + esc(t("Books")) + "</div>" +
			'<div class="set"><div class="main"><div class="t">' + esc(t("Judge the writing")) + '</div><div class="s">' +
			esc(t("On: a book's worth and its readers' reputation count what you typed (pasted text half), the time spent and real words. Off: every book counts in full, pasted or not.")) + "</div></div>" +
			'<button class="check' + (M.judge !== false ? " on" : "") + '" data-act="judge" data-ml-sound="uiselecton"></button></div>';
		h += '<div class="head mt">' + esc(t("Size")) + "</div>";
		[["ui", N("Interface size"), N("The whole menu, larger or smaller on your screen"), .7, 1.2], ["fs", N("Text size"), N("The menu's words, larger or smaller (the book's own pages keep the game's size)"), .8, 1.4]].forEach(([k, n, s2, lo, hi]) => {
			const val = M[k] || SIZE_DEF[k], f = (val - lo) / (hi - lo);
			h += '<div class="set"><div class="main"><div class="t">' + esc(t(n)) + '</div><div class="s">' + esc(t(s2)) + '</div></div><div class="slider" data-s="' + k + '" data-lo="' + lo + '" data-hi="' + hi + '"><div class="rail"></div><div class="fill" style="width:' + (f * 100) + '%"></div><div class="knob" style="left:' + (f * 100) + '%"></div></div>' +
				'<div class="val" id="sc' + k + '">' + Math.round(val * 100) + '%</div><button class="btn sm" data-act="resetScale" data-v="' + k + '"' + (Math.abs(val - SIZE_DEF[k]) < .005 ? " disabled" : "") + ">" + esc(t("Reset")) + "</button></div>";
		});
		h += '<div class="head mt">' + esc(t("Sound")) + '</div><p class="hint">' + esc(t("How loud Hearthquill's own sounds are. The game's volume settings don't touch these.")) + "</p>";
		VOL.forEach(([n, s], g) => {
			const val = M.vols[g] === undefined ? 1 : M.vols[g];
			h += '<div class="set"><div class="main"><div class="t">' + esc(t(n)) + '</div><div class="s">' + esc(t(s)) + '</div></div><div class="slider" data-g="' + g + '"><div class="rail"></div><div class="fill" style="width:' + (val * 100) + '%"></div><div class="knob" style="left:' + (val * 100) + '%"></div></div>' +
				'<div class="val" id="vol' + g + '">' + Math.round(val * 100) + '%</div><button class="btn sm" data-act="resetVol" data-v="' + g + '"' + (Math.abs(val - M.defs[g]) < .005 ? " disabled" : "") + ">" + esc(t("Reset")) + "</button></div>";
		});
		h += '<div class="head mt">' + esc(t("Language")) + "</div>" +
			'<p class="hint">' + esc(M.ntr ? tf("%s: %d texts translated", cap(M.lang), M.ntr) : tf("%s: no translation file, Hearthquill is in English", cap(M.lang))) + "</p>" +
			'<p class="hint">' + esc(t("Translations go in Data\\SKSE\\Plugins\\Hearthquill\\Translations as Hearthquill_<language>.po (Hearthquill_english.po there is the template).")) + "</p></div>";
		view("set").innerHTML = h;
	}
	let dragVol = null;
	function volAt(el, x) { const r = el.getBoundingClientRect(); return Math.max(0, Math.min(1, (x - r.left) / r.width)); }
	function setVol(g, v, final) {
		M.vols[g] = Math.round(v * 100) / 100;
		const el = document.querySelector('.slider[data-g="' + g + '"]');
		if (el) { el.querySelector(".fill").style.width = (M.vols[g] * 100) + "%"; el.querySelector(".knob").style.left = (M.vols[g] * 100) + "%"; }
		const lab = $("vol" + g); if (lab) lab.textContent = Math.round(M.vols[g] * 100) + "%";
		send("ui", { vol: [g, M.vols[g], final ? 1 : 0] });
	}

	// ------------------------------------------------------------ actions
	const A = {
		close: () => closeMenu(),
		tab: (el) => show(el.dataset.v),
		saveDraft: () => { syncDesk(); if (!saveDraft(false)) flashWarn(t("Nothing to save yet.")); },
		newBook: () => { syncDesk(); leaveCurrent(); loadDesk("", S.author || "Dragonborn", "", null); save(); $("dTitle").focus(); },
		cover: (el) => pickCover(((S.cover | 0) + (+el.dataset.v) + 9) % 9, S.dye | 0),
		coverTo: (el) => pickCover(+el.dataset.v, S.dye | 0),
		dye: (el) => pickCover(S.cover | 0, +el.dataset.v),
		bind: () => bindBook(),
		openDraft: (el) => {
			const d = S.drafts[+el.dataset.v]; if (!d) return;
			if (d.id !== S.cur) { syncDesk(); leaveCurrent(); loadDesk(d.title || "", d.author || "", d.text || "", d.id, d.eff); if (deskBuilt) ed.dataset.loaded = "1"; save(); }
			show("desk");
		},
		askDelDraft: (el) => {
			const k = +el.dataset.v, d = S.drafts[k]; if (!d) return;
			confirmBox(tf("Delete the draft \"%s\"?", untitled(d.title)), t("Its writing is gone for good."), "delDraft", k);
		},
		delDraft: (el) => {
			const k = +el.dataset.v, d = S.drafts[k]; closePop(); if (!d) return;
			S.drafts.splice(k, 1); if (S.cur === d.id) S.cur = null; save();
			toast(tf("Deleted the draft \"%s\"", untitled(d.title))); renderLib();
		},
		read: (el) => openReader(S.lib[+el.dataset.v]),
		closeReader: () => closeReader(),
		printBook: (el) => { P.book = +el.dataset.v; M.result = ""; show("print"); },
		askDelBook: (el) => {
			const k = +el.dataset.v, b = S.lib[k]; if (!b) return;
			confirmBox(tf("Delete \"%s\"?", b.title), t("The bound book and its printed copies in your pack go too. Copies already sold stay in the world."), "delBook", k);
		},
		delBook: (el) => { const k = +el.dataset.v; closePop(); if (!S.lib[k]) return; deleteBook(k); render(); },
		cancelPop: () => closePop(),
		buyPress: () => {
			if ((S.gold | 0) < PRESS_COST) { U.pressWarn = t("You need 1,000 gold."); renderPrint(); return; }
			S.gold -= PRESS_COST; S.press = true; U.pressWarn = ""; save(); sound("gold_down"); toast(t("You bought a printing press")); render();
		},
		pickBook: (el) => { if (U.pop) closePop(); else openPicker(el); },
		setBook: (el) => { P.book = +el.dataset.v; M.result = ""; closePop(); renderPrint(); },
		copies: (el) => { P.n = Math.max(1, Math.min(20, P.n + (+el.dataset.v))); renderPrint(); },
		buy: (el) => {
			const key = el.dataset.v, it = ITEMS.find((i) => i[0] === key), have = (S.inv[key] | 0), miss = P.n - have, cost = miss * it[2];
			if (miss <= 0) return;
			if ((S.gold | 0) < cost) { U.pWarn = t("Not enough gold."); renderPrint(); return; }
			S.gold -= cost; S.inv[key] = have + miss; U.pWarn = ""; save(); sound("gold_down"); render();
		},
		start: () => {
			const b = S.lib[P.book]; if (!b) return;
			M.result = ""; save();
			send("ui", { run: { book: P.book, n: P.n, pages: pagesOf(b) } });
		},
		bindKey: () => { U.capture = !U.capture; renderSet(); },
		resetKey: () => { send("ui", { key: 64 }); M.key = { dik: 64, name: "F6" }; renderSet(); },
		judge: () => { M.judge = M.judge === false; U.craftFor = ""; send("ui", { judge: M.judge }); renderSet(); },
		unbindKey: () => { send("ui", { key: 0 }); M.key = { dik: 0, name: "None" }; renderSet(); },
		resetScale: (el) => { M[el.dataset.v] = SIZE_DEF[el.dataset.v]; applyScale(); sendScale(); renderSet(); },
		resetVol: (el) => { const g = +el.dataset.v; setVol(g, M.defs[g], true); renderSet(); },
	};
	document.addEventListener("click", (e) => {
		const el = e.target.closest("[data-act]");
		if (U.pop === "book" && !(el && (el.dataset.act === "setBook" || el.dataset.act === "pickBook"))) closePop();
		if (!el || el.disabled) return;
		const f = A[el.dataset.act]; if (f) f(el);
	});
	// a slider: a sound level (data-g) or a size (data-s, between data-lo and data-hi)
	function slide(s, x, final) {
		if (s.dataset.s) {
			const lo = +s.dataset.lo, hi = +s.dataset.hi, f = volAt(s, x), k = s.dataset.s;
			M[k] = Math.round((lo + f * (hi - lo)) * 20) / 20;   // (5% steps)
			const g = (M[k] - lo) / (hi - lo);
			s.querySelector(".fill").style.width = (g * 100) + "%"; s.querySelector(".knob").style.left = (g * 100) + "%";
			const lab = $("sc" + k); if (lab) lab.textContent = Math.round(M[k] * 100) + "%";
			if (final) { applyScale(); sendScale(); }
		} else setVol(+s.dataset.g, volAt(s, x), final);
	}
	document.addEventListener("mousedown", (e) => { const s = e.target.closest(".slider"); if (!s) return; dragVol = s; slide(s, e.clientX, false); e.preventDefault(); });
	document.addEventListener("mousemove", (e) => { if (dragVol) slide(dragVol, e.clientX, false); });
	document.addEventListener("mouseup", (e) => { if (dragVol) { const s = dragVol; dragVol = null; slide(s, e.clientX, true); renderSet(); } });
	function sendScale() { send("ui", { scale: [M.ui || SIZE_DEF.ui, M.fs || SIZE_DEF.fs] }); }
	function applyScale() { document.documentElement.style.setProperty("--fs", M.fs || SIZE_DEF.fs); fit(); if (prevBook) prevBook.draw(); }

	// ------------------------------------------------------------ keys: Esc, the hotkey, Ctrl+S
	let hotArmed = false, openedAt = 0;
	const typing = () => { const a = document.activeElement; return !!a && (a.tagName === "INPUT" || a.isContentEditable); };
	document.addEventListener("keyup", (e) => { if (M.key.dik && dikOf(e) === M.key.dik) hotArmed = true; });
	document.addEventListener("keydown", (e) => {
		if (!open) return;
		if (U.capture) {
			e.preventDefault();
			const d = dikOf(e);
			if (e.key !== "Escape" && d) { M.key = { dik: d, name: e.key.length === 1 ? e.key.toUpperCase() : (e.code || e.key).replace(/^Key|^Digit/, "") }; send("ui", { key: d }); toast(tf("The menu now opens with %s", M.key.name)); hotArmed = false; }
			U.capture = false; renderSet(); return;
		}
		if (e.key === "Escape") {
			e.preventDefault();
			if (U.pop) closePop(); else if (!$("reader").hidden) closeReader(); else closeMenu();
			return;
		}
		if ((e.ctrlKey || e.metaKey) && (e.key || "").toLowerCase() === "s") { e.preventDefault(); if (tab === "desk") A.saveDraft(); return; }
		if (!$("reader").hidden && (e.key === "ArrowRight" || e.key === "ArrowLeft")) { readBook && readBook.turn(e.key === "ArrowRight" ? 1 : -1); return; }
		if (tab === "prev" && prevBook && (e.key === "ArrowRight" || e.key === "ArrowLeft")) { prevBook.turn(e.key === "ArrowRight" ? 1 : -1); return; }
		// the hotkey closes it, unless typing (and only once it's been open a moment: a quick double press shut it again)
		if (!e.repeat && M.key.dik && dikOf(e) === M.key.dik && !typing() && hotArmed && performance.now() - openedAt > 600) { e.preventDefault(); closeMenu(); }
	});
	function closeMenu() { syncDesk(); save(); closeReader(); closePop(); U.capture = false; send("ui", { close: 1 }); }

	// ------------------------------------------------------------ the stage, scaled to the window
	function fit() {
		const k = (Math.min(window.innerWidth / 1920, window.innerHeight / 1080) || 1) * (M.ui || SIZE_DEF.ui);
		const st = $("stage"); st.style.setProperty("--k", k);
		st.style.left = (window.innerWidth - 1920 * k) / 2 + "px";   // (centred; larger than the window past 100%)
		st.style.top = (window.innerHeight - 1080 * k) / 2 + "px";
	}
	window.addEventListener("resize", fit);
	fit();

	// ------------------------------------------------------------ from the plugin
	window.hqBoot = function (json) {
		const s = typeof json === "string" ? JSON.parse(json) : json;
		if (!s || typeof s !== "object") return;
		["drafts", "lib", "stock"].forEach((k) => { if (!Array.isArray(s[k])) s[k] = []; });
		["sold", "everSold", "inv"].forEach((k) => { if (!s[k] || typeof s[k] !== "object") s[k] = {}; });
		if (typeof s.title !== "string") s.title = ""; if (typeof s.author !== "string") s.author = ""; if (typeof s.text !== "string") s.text = "";
		if (!s.eff || typeof s.eff !== "object") s.eff = freshEffort(s.text);
		S = s; U.craftFor = "";
		if (deskBuilt) { ed.dataset.loaded = ""; }
		render();
	};
	window.hqMeta = function (json) {
		const m = typeof json === "string" ? JSON.parse(json) : json;
		Object.assign(M, m || {});
		if (!dragVol) applyScale();
		if (S) render();
	};
	window.hqLang = function (json) {
		LANG = (typeof json === "string" ? JSON.parse(json) : json) || {};
		// the desk's own words are built once: build them again in the new language
		if (deskBuilt) { syncDesk(); deskBuilt = false; view("desk").innerHTML = ""; }
		prevBook = null; if (V.prev) V.prev.innerHTML = "";
		if (S) render();
	};
	window.hqCraft = function (json) { U.craft = typeof json === "string" ? JSON.parse(json) : json; if (tab === "bind" && S) renderBind(); };
	window.hqOpen = function (tb) {
		open = !!tb;
		document.body.classList.toggle("open", open);
		if (open) { hotArmed = false; openedAt = performance.now(); show(tb); fit(); }
		else { escCapture(false); closeReader(); closePop(); }
	};
	if (ML) send("ui", { ready: 1 });
})();
