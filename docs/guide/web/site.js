// SPDX-License-Identifier: Apache-2.0
// The menu, the theme, the copy buttons, the marker in "On this page", and the search. The site still reads without it.
(() => {
  const one = (query, root = document) => root.querySelector(query);
  const all = (query, root = document) => [...root.querySelectorAll(query)];

  // The theme follows the system until the reader picks one.
  const root = document.documentElement, theme = one(".theme"), system = matchMedia("(prefers-color-scheme: dark)");
  const isDark = () => (root.dataset.theme ? root.dataset.theme === "dark" : system.matches);
  const nameTheme = () => {
    const other = isDark() ? "Light" : "Dark";
    theme.textContent = other;
    theme.setAttribute("aria-label", `${other} theme`);
  };
  theme.onclick = () => {
    const next = isDark() ? "light" : "dark";
    // Back at the color of the system, follow it again.
    if ((next === "dark") === system.matches) delete root.dataset.theme; else root.dataset.theme = next;
    try {
      if (root.dataset.theme) localStorage.setItem("mui-theme", next); else localStorage.removeItem("mui-theme");
    } catch { /* The choice lasts for this page. */ }
    nameTheme();
  };
  system.addEventListener("change", nameTheme);
  nameTheme();

  // The menu folds away on small screens.
  const menu = one("#site-menu"), openMenu = one(".open-menu");
  const showMenu = (on) => {
    menu.classList.toggle("open", on);
    document.body.classList.toggle("menu-open", on);
    openMenu.setAttribute("aria-expanded", on);
    openMenu.textContent = on ? "Close" : "Menu";
    if (on) toCurrent();
  };
  const toCurrent = () => {
    const current = one("[aria-current]", menu);
    if (current && current.offsetParent) menu.scrollTop = current.offsetTop - menu.clientHeight / 2;
  };
  openMenu.onclick = () => showMenu(!menu.classList.contains("open"));
  menu.addEventListener("click", (e) => { if (e.target.closest("a")) showMenu(false); });
  toCurrent();

  for (const block of all(".code")) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "copy";
    button.textContent = "Copy";
    button.onclick = async () => {
      try {
        await navigator.clipboard.writeText(one("code", block).textContent);
        button.textContent = "Copied";
      } catch { button.textContent = "Not copied"; }
      setTimeout(() => { button.textContent = "Copy"; }, 1500);
    };
    block.append(button);
  }

  // Marks the section that is on the screen.
  const links = all(".sections a"), heads = links.map((a) => document.getElementById(decodeURIComponent(a.hash.slice(1))));
  if (links.length) {
    let waiting = false;
    const follow = () => {
      waiting = false;
      let now = heads.findLastIndex((h) => h && h.getBoundingClientRect().top < 140);
      if (scrollY > 0 && innerHeight + scrollY >= document.body.scrollHeight - 2) now = links.length - 1;
      links.forEach((a, i) => a.classList.toggle("now", i === now));
      const list = one(".sections"), a = links[now];
      if (a && list.scrollHeight > list.clientHeight) list.scrollTop = a.offsetTop - list.clientHeight / 2;
    };
    addEventListener("scroll", () => { if (!waiting) { waiting = true; requestAnimationFrame(follow); } }, { passive: true });
    follow();
  }

  // The search. make.py writes the index into search.js, which loads when the reader first searches.
  const box = one("dialog.search"), input = one("input", box), count = one(".count", box), list = one(".results", box);
  const SHOWN = 30;
  let index = null, loading = false, chosen = 0;
  const load = () => {
    if (index || loading) return;
    loading = true;
    const script = document.createElement("script");
    script.src = "search.js";
    script.onload = () => {
      index = window.searchIndex.map(([title, place, url, text]) => ({ title, place, url, text, row: url.includes("#row-"), t: title.toLowerCase(), x: text.toLowerCase(), p: place.toLowerCase() }));
      search();
    };
    script.onerror = () => { loading = false; count.textContent = "The search didn't load. Reload the page to try again."; };
    document.head.append(script);
  };
  const letter = /[a-z0-9_]/;
  // 3: the whole word, 2: the start of a word, 1: inside a word, 0: not there
  const match = (text, word) => {
    let best = 0;
    for (let at = text.indexOf(word); at >= 0 && best < 3; at = text.indexOf(word, at + 1)) {
      const start = at === 0 || !letter.test(text[at - 1]) || !letter.test(word[0]);
      const end = at + word.length === text.length || !letter.test(text[at + word.length]);
      best = Math.max(best, start && end ? 3 : start ? 2 : 1);
    }
    return best;
  };
  const score = (entry, words, phrase) => {
    let sum = entry.t === phrase ? 200 : 0;
    if (words.length > 1) sum += entry.t.includes(phrase) ? 60 : entry.x.includes(phrase) ? 25 : 0;
    for (const word of words) {
      const title = match(entry.t, word), text = match(entry.x, word), place = match(entry.p, word);
      if (!title && !text && place < 2) return 0;
      sum += [0, 12, 45, 80][title] + [0, 1, 4, 10][text] + (place > 1 ? 4 : 0);
      // A section that uses the word often is about it. A row or a single mention often isn't.
      if (!title && text && !entry.row) sum += 2 * Math.min(entry.x.split(word).length - 1, 8);
    }
    return sum - Math.min(entry.t.length, 80) / 10;  // A short title fits better than a long one.
  };
  const safe = (text) => text.replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
  const mark = (text, words) => {
    const pattern = new RegExp(words.map((w) => w.replace(/[.*+?^${}()|[\]\\]/g, "\\$&")).sort((a, b) => b.length - a.length).join("|"), "gi");
    let out = "", at = 0;
    for (const m of text.matchAll(pattern)) { out += `${safe(text.slice(at, m.index))}<mark>${safe(m[0])}</mark>`; at = m.index + m[0].length; }
    return out + safe(text.slice(at));
  };
  const excerpt = (entry, words) => {
    const places = words.map((w) => entry.x.indexOf(w)).filter((at) => at >= 0);
    let from = Math.max(0, (places.length ? Math.min(...places) : 0) - 50);
    if (from) from = entry.text.indexOf(" ", from) + 1;
    let to = entry.text.length;
    if (to > from + 150) to = Math.max(entry.text.lastIndexOf(" ", from + 150), from + 100);
    return (from ? "… " : "") + entry.text.slice(from, to) + (to < entry.text.length ? " …" : "");
  };
  const choose = (n) => {
    const rows = all("a", list);
    if (!rows.length) return;
    chosen = (n + rows.length) % rows.length;
    rows.forEach((a, i) => a.classList.toggle("now", i === chosen));
    rows[chosen].scrollIntoView({ block: "nearest" });
  };
  const search = () => {
    const phrase = input.value.trim().toLowerCase().replace(/\s+/g, " "), words = [...new Set(phrase.split(" ").filter(Boolean))];
    list.textContent = "";
    count.textContent = "";
    if (!words.length || !index) return;
    const found = index.map((entry) => ({ entry, s: score(entry, words, phrase) })).filter((f) => f.s > 0).sort((a, b) => b.s - a.s);
    count.textContent = !found.length ? "Nothing found. Try fewer or shorter words."
      : found.length > SHOWN ? `The best ${SHOWN} of ${found.length} results` : `${found.length} ${found.length === 1 ? "result" : "results"}`;
    list.innerHTML = found.slice(0, SHOWN).map(({ entry }) => `<li><a href="${safe(entry.url)}"><b>${mark(entry.title, words)}</b><small>${safe(entry.place)}</small><p>${mark(excerpt(entry, words), words)}</p></a></li>`).join("");
    list.scrollTop = 0;
    choose(0);
  };
  const openSearch = () => { showMenu(false); load(); if (!box.open) box.showModal(); input.select(); };
  one(".open-search").onclick = openSearch;
  one(".close", box).onclick = () => box.close();
  input.oninput = search;
  box.addEventListener("click", (e) => { if (e.target === box || e.target.closest("a")) box.close(); });
  box.addEventListener("keydown", (e) => {
    if (e.key === "ArrowDown" || e.key === "ArrowUp") { e.preventDefault(); choose(chosen + (e.key === "ArrowDown" ? 1 : -1)); }
    if (e.key === "Enter" && e.target === input) { e.preventDefault(); one("a.now", list)?.click(); }
  });
  addEventListener("keydown", (e) => {
    const typing = /^(INPUT|TEXTAREA|SELECT)$/.test(document.activeElement?.tagName);
    const slash = e.key === "/" && !typing && !e.ctrlKey && !e.metaKey && !e.altKey;
    if (slash || (e.key.toLowerCase() === "k" && (e.ctrlKey || e.metaKey))) { e.preventDefault(); openSearch(); }
    if (e.key === "Escape" && menu.classList.contains("open")) { showMenu(false); openMenu.focus(); }
  });
})();
