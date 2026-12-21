# SPDX-License-Identifier: Apache-2.0
"""Build the mUI Studio guide: the Markdown files in this folder become a PDF and a website.

    python3 docs/guide/build.py           # writes mUI-Studio-Guide.html, mUI-Studio-Guide.pdf, and the website
    python3 docs/guide/build.py --html    # only mUI-Studio-Guide.html
    python3 docs/guide/build.py --web     # only the website, in out/site

On Windows, use py in place of python3.

Needs Microsoft Edge or Google Chrome to print the PDF, and the pypdfium2 package to
find the page numbers of the contents. The website needs only Python. README.md describes the Markdown that it reads.
"""

from __future__ import annotations

import html
import itertools
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree

from web import make

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
NAME = "mUI-Studio-Guide"
SITE = ROOT / "out" / "site"
REPOSITORY = "https://github.com/TannerHollis/mUI-Studio/blob/HEAD/"
problems: list[str] = []


def problem(where: str, text: str) -> None:
    problems.append(f"{where}: {text}")


# --- Code ---------------------------------------------------------------------------

C_WORDS = set("""auto bool break case char class const continue default delete do double else enum
 extern false float for if inline int long namespace new nullptr private public return short signed
 sizeof static struct switch template this true typedef union unsigned using virtual void volatile
 while board event persist bind NULL""".split())
C_TOKENS = re.compile(
    r"(?P<c>//[^\n]*|/\*.*?\*/)"
    r"|(?P<s>\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])+')"
    r"|(?P<d>^[ \t]*#\w+)"
    r"|(?P<n>\b\d[\w.]*)"
    r"|(?P<w>[A-Za-z_]\w*)", re.S | re.M)
XML_TOKENS = re.compile(
    r"(?P<c><!--.*?-->)"
    r"|(?P<d><!\[CDATA\[|\]\]>)"
    r"|(?P<k></?\??[A-Za-z][\w-]*|\??/?>)"
    r"|(?P<t>[A-Za-z][\w-]*(?==\"))"
    r"|(?P<s>\"[^\"\n]*\")", re.S)
TOKENS = {"c": C_TOKENS, "cpp": C_TOKENS, "screen": XML_TOKENS, "xml": XML_TOKENS}


def highlight(code: str, language: str, where: str) -> str:
    if language in ("", "text", "powershell", "sh", "bat"):
        return html.escape(code)
    if language not in TOKENS:
        problem(where, f"no colors for the language {language!r}")
        return html.escape(code)
    out, at = [], 0
    for m in TOKENS[language].finditer(code):
        out.append(html.escape(code[at:m.start()], quote=False))
        at, text, kind = m.end(), html.escape(m.group(), quote=False), m.lastgroup
        if kind == "w":
            called = code[m.end():m.end() + 1] == "("
            is_type = m.group().endswith("_t")
            kind = "k" if m.group() in C_WORDS else "t" if is_type else "f" if called else None
        out.append(f'<i class="{kind}">{text}</i>' if kind else text)
    out.append(html.escape(code[at:], quote=False))
    return "".join(out)


# --- Markdown -----------------------------------------------------------------------

NOTES = {"Note": "note", "Tip": "tip", "Important": "important", "Try it": "try",
         "Key idea": "key", "Limitation": "limit", "In this chapter": "goals"}
ITEM = r"(\s*)([-*]|\d+\.)(\s+)"
BLOCK = r"`{3}|#{1,6}\s|>|\||!\[|" + ITEM


def slug(text: str) -> str:
    """The anchor that GitHub gives a heading. tests/check_links.cmake has the same rule."""
    return re.sub(r"[^\w\- ]", "", text.lower()).strip().replace(" ", "-")


class Chapter:
    def __init__(self, path: Path, label: str, part: str, web: bool = False) -> None:
        self.web = web
        self.path, self.label, self.part, self.key = path, label, part, path.stem
        self.headings: list[tuple[int, str, str, str]] = []  # level, number, HTML, anchor
        self.count = dict.fromkeys(range(1, 7), 0)
        self.figures = 0
        self.slugs: list[str] = []
        self.links: list[tuple[str, str]] = []
        self.outside: set[str] = set()
        self.title = ""
        self.body = self.blocks(path.read_text(encoding="utf-8").split("\n"))
        if not self.title:
            problem(path.name, "there is no title")

    def inline(self, text: str) -> str:
        kept: list[str] = []

        def keep(value: str) -> str:
            kept.append(value)
            return f"\x00{len(kept) - 1}\x00"

        text = re.sub(r"(`+)(.+?)\1",
                      lambda m: keep(f"<code>{html.escape(m.group(2).strip(), quote=False)}</code>"), text)
        text = re.sub(r"<br\s*/?>", lambda m: keep("<br>"), text)
        text = html.escape(text, quote=False)
        text = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", lambda m: self.link(m.group(1), m.group(2), keep), text)
        text = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", text)
        text = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"<em>\1</em>", text)
        for _ in range(3):
            text = re.sub("\x00(\\d+)\x00", lambda m: kept[int(m.group(1))], text)
        return text

    def link(self, text: str, link: str, keep) -> str:
        if re.match(r"https?:", link):
            return keep(f'<a href="{html.escape(link)}">') + text + keep("</a>")
        file, _, anchor = link.partition("#")
        path = (HERE / file).resolve() if file else self.path
        if path.parent == HERE and path.suffix == ".md" and path.name != "README.md":
            to = f"{path.stem}--{anchor}" if anchor else path.stem
            self.links.append((to, link))
            return keep(f'<a href="#{to}">') + text + keep("</a>")
        if not path.exists():
            problem(self.path.name, f"the link {link} goes nowhere")
            return text
        name = path.relative_to(ROOT).as_posix()
        if self.web:
            to = REPOSITORY + name + (f"#{anchor}" if anchor else "")
            return keep(f'<a href="{html.escape(to)}">') + text + keep("</a>")
        # The PDF travels without the repository, so a link to another file can't work there.
        # Name the file instead, the first time that a chapter mentions it.
        if name in self.outside or name in re.sub("\x00", "", text):
            return text
        self.outside.add(name)
        return text + keep(f' <span class="file">({name})</span>')

    def heading(self, level: int, text: str) -> str:
        shown = self.inline(text)
        if level == 1:
            self.title = shown
            return ""
        anchor = slug(text)
        repeats = self.slugs.count(anchor)
        self.slugs.append(anchor)
        if repeats:
            anchor += f"-{repeats}"
        self.count[level] += 1
        for deeper in range(level + 1, 7):
            self.count[deeper] = 0
        number = ".".join([self.label, *(str(self.count[i]) for i in range(2, level + 1))]) if level <= 3 else ""
        self.headings.append((level, number, shown, f"{self.key}--{anchor}"))
        shown_number = f'<span class="num">{number}</span> ' if number else ""
        return f'<h{level} id="{self.key}--{anchor}">{shown_number}{shown}</h{level}>'

    def blocks(self, lines: list[str]) -> str:
        out: list[str] = []
        i = example = 0
        while i < len(lines):
            line = lines[i]
            if not line.strip():
                i += 1
            elif m := re.match(r"(\s*)```(\w*)\s*$", line):
                indent, j = len(m.group(1)), i + 1
                while j < len(lines) and not re.match(r"\s*```\s*$", lines[j]):
                    j += 1
                if j == len(lines):
                    problem(self.path.name, "a code block does not end")
                code = "\n".join(l[min(indent, len(l) - len(l.lstrip())):] for l in lines[i + 1:j])
                out.append(self.code(code, m.group(2)))
                i = j + 1
            elif m := re.match(r"(#{1,6})\s+(.*)$", line):
                level = len(m.group(1))
                if example and level <= example:
                    out.append("</section>")
                    example = 0
                if m.group(2).startswith("Worked example"):
                    out.append('<section class="example">')
                    example = level
                out.append(self.heading(level, m.group(2)))
                i += 1
            elif line.startswith(">"):
                j = i
                while j < len(lines) and lines[j].startswith(">"):
                    j += 1
                out.append(self.notice([re.sub(r"^> ?", "", l) for l in lines[i:j]]))
                i = j
            elif line.startswith("|") and i + 1 < len(lines) and re.match(r"\|[\s:|-]+\|\s*$", lines[i + 1]):
                j = i
                while j < len(lines) and lines[j].startswith("|"):
                    j += 1
                out.append(self.table(lines[i:j]))
                i = j
            elif m := re.match(r"!\[([^\]]*)\]\(([^)\s]+)(?:\s+\"(.*)\")?\)\s*$", line):
                out.append(self.figure(*m.groups()))
                i += 1
            elif re.match(ITEM, line):
                i = self.list(lines, i, out)
            else:
                j = i + 1
                while j < len(lines) and lines[j].strip() and not re.match(BLOCK, lines[j]):
                    j += 1
                out.append(f"<p>{self.inline(' '.join(l.strip() for l in lines[i:j]))}</p>")
                i = j
        if example:
            out.append("</section>")
        return "\n".join(out)

    def code(self, code: str, language: str) -> str:
        kind = {"text": "diagram", "powershell": "shell", "sh": "shell", "bat": "shell"}.get(language, "source")
        keep = " keep" if code.count("\n") < 18 else ""
        return (f'<div class="code {kind}{keep}"><pre><code>'
                f"{highlight(code, language, self.path.name)}</code></pre></div>")

    def notice(self, inner: list[str]) -> str:
        m = re.match(r"\*\*([^*:]+):\*\*\s*(.*)$", inner[0])
        if not m or m.group(1) not in NOTES:
            problem(self.path.name, f"a notice has no known name: {inner[0][:50]}")
            return f"<blockquote>{self.blocks(inner)}</blockquote>"
        name = m.group(1)
        return (f'<aside class="{NOTES[name]}"><div class="name">{name}</div>'
                f"<div>{self.blocks([m.group(2), *inner[1:]])}</div></aside>")

    def list(self, lines: list[str], i: int, out: list[str]) -> int:
        first = re.match(ITEM, lines[i])
        assert first
        indent, ordered, loose = len(first.group(1)), first.group(2)[0].isdigit(), False
        start = int(first.group(2)[:-1]) if ordered else 1
        items: list[list[str]] = []

        def starts(text: str):
            m = re.match(ITEM, text)
            return m if m and len(m.group(1)) == indent and m.group(2)[0].isdigit() == ordered else None

        while i < len(lines):
            m = starts(lines[i])
            if not m:
                if not lines[i].strip() and i + 1 < len(lines) and starts(lines[i + 1]):
                    i += 1
                    continue
                break
            width, item = m.end(), [lines[i][m.end():]]
            i += 1
            while i < len(lines):
                here = len(lines[i]) - len(lines[i].lstrip())
                if not lines[i].strip():
                    following = next((l for l in lines[i:] if l.strip()), "")
                    if len(following) - len(following.lstrip()) <= indent:
                        break
                    loose = True
                elif here <= indent and re.match(BLOCK, lines[i]):
                    break
                item.append(lines[i][min(here, width):])
                i += 1
            items.append(item)
        shown = []
        for item in items:
            body = self.blocks(item)
            if not loose:
                body = re.sub(r"^<p>(.*?)</p>", r"\1", body, count=1, flags=re.S)
            shown.append(f"<li>{body}</li>")
        begin = f' start="{start}"' if start != 1 else ""
        out.append(f"<ol{begin}>{''.join(shown)}</ol>" if ordered else f"<ul>{''.join(shown)}</ul>")
        return i

    def table(self, lines: list[str]) -> str:
        def cells(line: str) -> list[str]:
            line = line.strip().removeprefix("|").removesuffix("|").replace(r"\|", "\x02")
            return [c.strip().replace("\x02", "|") for c in line.split("|")]

        head, rule, *rows = (cells(l) for l in lines)
        right = [r.endswith(":") and not r.startswith(":") for r in rule]

        def cell(text: str) -> str:
            # A long path or name in a narrow column breaks after a slash or an underscore.
            return re.sub(r"<code>(.*?)</code>", lambda m: "<code>" + re.sub(r"([/_])(?=\w)", r"\1<wbr>", m.group(1)) + "</code>",
                          self.inline(text))

        def make(tag: str, row: list[str]) -> str:
            return "".join(f"<{tag}{' class=r' if right[n] else ''}>{cell(c)}</{tag}>" for n, c in enumerate(row))

        for row in rows:
            if len(row) != len(head):
                problem(self.path.name, f"a table row has {len(row)} cells, the heading has {len(head)}: {row[0]}")
                return ""
        body = "".join(f"<tr>{make('td', r)}</tr>" for r in rows)
        keep = " keep" if len(rows) < 12 else ""
        return f'<table class="data{keep}"><thead><tr>{make("th", head)}</tr></thead><tbody>{body}</tbody></table>'

    def figure(self, alt: str, source: str, caption: str | None) -> str:
        path = HERE / source
        if not path.exists():
            problem(self.path.name, f"there is no {source}")
            return ""
        if not alt:
            problem(self.path.name, f"{source} has no alternative text")
        if path.suffix == ".svg":
            text = re.sub(r"<\?xml.*?\?>", "", path.read_text(encoding="utf-8"), flags=re.S)
            try:  # A browser draws a broken picture up to the mistake, without a word.
                ElementTree.fromstring(path.read_bytes())
            except ElementTree.ParseError as error:
                problem(source, f"is not well-formed XML: {error}")
            own = path.stem  # All pictures are in one page, so their ids must differ.
            text = re.sub(r'\bid="([^"]+)"', rf'id="{own}-\1"', text)
            text = re.sub(r"url\(#([^)]+)\)", rf"url(#{own}-\1)", text)
            if "<style" in text:
                problem(source, "use attributes instead of <style>, which would apply to every picture")
            inner = text[text.index("<svg"):].replace("<svg", f'<svg role="img" aria-label="{html.escape(alt)}"', 1)
        else:
            inner = f'<img src="{source}" alt="{html.escape(alt)}">'
        label = ""
        if caption:
            self.figures += 1
            label = f"<figcaption><b>Figure {self.label}-{self.figures}.</b> {self.inline(caption)}</figcaption>"
        return f"<figure>{inner}{label}</figure>"


# --- The whole guide ----------------------------------------------------------------

def read_chapters(web: bool = False) -> list[Chapter]:
    """The chapters, in the order of order.txt. The file name starts with the label."""
    chapters, part = [], ""
    for line in (HERE / "order.txt").read_text(encoding="utf-8").split("\n"):
        if line.startswith("# "):
            part = line[2:].strip()
        elif line.strip():
            label = line.partition("-")[0].lstrip("0")
            chapters.append(Chapter(HERE / line.strip(), label, part, web))
    listed = {c.path.name for c in chapters} | {"README.md"}
    for path in HERE.glob("*.md"):
        if path.name not in listed:
            problem("order.txt", f"{path.name} is missing")
    known = {c.key for c in chapters} | {a for c in chapters for *_, a in c.headings}
    for c in chapters:
        for to, link in c.links:
            if to not in known:
                problem(c.path.name, f"the link {link} goes nowhere")
    return chapters


def assemble(chapters: list[Chapter], pages: dict[str, int]) -> str:
    def page(anchor: str) -> str:
        return f'<span class="dots"></span><span class="page">{pages.get(anchor, "")}</span>'

    toc, body, rules, part, part_number = [], [], [], "", 0
    for c in chapters:
        if c.part != part:
            part, part_number = c.part, part_number + 1
            anchor = f"part-{part_number}"
            toc.append(f'<div class="toc-part"><a href="#{anchor}">{part}</a></div>')
            name, _, about = part.partition(": ")
            inside = "".join(f'<li><a href="#{d.key}"><span class="num">{d.label}</span> {d.title}</a></li>'
                             for d in chapters if d.part == part)
            kicker = f'<div class="kicker">{name}</div>' if about else ""
            body.append(f'<section class="part">{kicker}<h1 id="{anchor}">{about or name}</h1><ul>{inside}</ul></section>')
        name = f"Chapter {c.label}" if c.label.isdigit() else f"Appendix {c.label}"
        toc.append(f'<div class="toc-1"><a href="#{c.key}"><span class="num">{c.label}</span> {c.title}{page(c.key)}</a></div>')
        toc += [f'<div class="toc-2"><a href="#{a}"><span class="num">{n}</span> <span>{t}</span>{page(a)}</a></div>'
                for level, n, t, a in c.headings if level == 2]
        plain = html.unescape(re.sub(r"<[^>]+>", "", c.title)).replace('"', "'")
        css = "p" + re.sub(r"\W", "", c.key)
        rules.append(f'@page {css} {{ @top-left {{ content: "{name}"; }} @top-right {{ content: "{plain}"; }} }}\n'
                     f".{css} {{ page: {css}; }}")
        body.append(f'<article class="{css}"><header><div class="kicker">{name}</div>'
                    f'<h1 id="{c.key}">{c.title}</h1></header>{c.body}</article>')
    style = (HERE / "style.css").read_text(encoding="utf-8")
    cover = (HERE / "cover.html").read_text(encoding="utf-8")
    return ('<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>The mUI Studio Guide</title>'
            f"<style>{style}\n{chr(10).join(rules)}</style></head><body>{cover}"
            f'<nav class="toc"><h1 id="contents">Contents</h1>{"".join(toc)}</nav>{"".join(body)}</body></html>')


def browser() -> str:
    for base in filter(None, map(os.environ.get, ("ProgramFiles(x86)", "ProgramFiles", "LOCALAPPDATA"))):
        for name in ("Microsoft/Edge/Application/msedge.exe", "Google/Chrome/Application/chrome.exe"):
            if (Path(base) / name).exists():
                return str(Path(base) / name)
    found = next(filter(None, map(shutil.which, ("google-chrome", "chromium", "chromium-browser", "msedge"))), None)
    if not found:
        raise SystemExit("Install Microsoft Edge or Google Chrome to make the PDF.")
    return found


def print_pdf(page: Path, pdf: Path) -> None:
    # A profile of its own lets the browser print while the reader's browser is open.
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        fresh = Path(folder) / "guide.pdf"
        subprocess.run([browser(), "--headless=new", "--disable-gpu", f"--user-data-dir={folder}/profile",
                        "--no-first-run", "--disable-extensions", "--no-pdf-header-footer",
                        "--generate-pdf-document-outline", f"--print-to-pdf={fresh}", page.as_uri()],
                       check=True, capture_output=True, timeout=600)
        if not fresh.exists():
            raise SystemExit("The browser did not write the PDF.")
        shutil.copyfile(fresh, pdf)


def plain(text: str) -> str:
    return " ".join(html.unescape(re.sub(r"<[^>]+>", "", text)).split())


def repair_bookmarks(pdf: Path, headings: list[str]) -> None:
    """Removes doubled text. Edge writes pieces of a heading's text twice in its bookmark if
    the heading didn't fit on a page and moved to the next one. The right title is shorter, so
    spaces after it keep the size of the file, and the offsets in its tables stay valid."""
    right = {}
    for heading in headings:
        pieces = [html.unescape(t) for t in re.split(r"<[^>]+>", heading) if t]
        for times in itertools.product((1, 2), repeat=len(pieces)):
            right["".join("".join(t * n for t, n in zip(pieces, times)).split())] = plain(heading)

    def title(m: re.Match[bytes]) -> bytes:
        found = re.sub(rb"\\(.)", rb"\1", m.group(1)).decode("latin-1")
        wanted = right.get("".join(found.split()))
        if not wanted:
            return m.group()
        new = b"/Title (" + re.sub(r"([\\()])", r"\\\1", wanted).encode("latin-1") + b")"
        return new.ljust(len(m.group()))

    pdf.write_bytes(re.sub(rb"/Title \(((?:\\.|[^\\)])*)\)", title, pdf.read_bytes()))


def page_numbers(pdf: Path, anchors: list[str], titles: list[str]) -> tuple[dict[str, int], int]:
    """The page of each heading, and the page count. The bookmarks are the headings, in order."""
    import pypdfium2

    document = pypdfium2.PdfDocument(pdf)
    marks = [(item.title, item.page_index + 1) for item in document.get_toc(max_depth=8)]
    count = len(document)
    document.close()
    if len(marks) != len(anchors):
        raise SystemExit(f"The PDF has {len(marks)} bookmarks, but there are {len(anchors)} headings.")
    for (title, number), wanted in zip(marks, titles):
        if " ".join(title.split()) != wanted:
            problem(pdf.name, f"the bookmark {title!r} on page {number} should be {wanted!r}")
    return dict(zip(anchors, (number for _, number in marks))), count


def main() -> None:
    page, pdf = HERE / f"{NAME}.html", HERE / f"{NAME}.pdf"
    if "--web" not in sys.argv[1:]:
        make_pdf(page, pdf, "--html" in sys.argv[1:])
    if "--html" not in sys.argv[1:]:
        make.write(read_chapters(web=True), SITE, pdf, problem)
    if problems:
        raise SystemExit("\n".join(dict.fromkeys(problems)))
    print("no problems")


def make_pdf(page: Path, pdf: Path, only_html: bool) -> None:
    chapters = read_chapters()
    text = assemble(chapters, {})
    page.write_text(text, encoding="utf-8")
    if not only_html:
        found_headings = re.findall(r'<(h[1-6]) id="([^"]+)">(.*?)</\1>', text, re.S)
        anchors, headings = [a for _, a, _ in found_headings], [t for *_, t in found_headings]
        pages: dict[str, int] = {}
        for _ in range(4):  # The numbers can move what follows them, so print until they hold.
            page.write_text(assemble(chapters, pages), encoding="utf-8")
            print_pdf(page, pdf)
            repair_bookmarks(pdf, headings)
            found, count = page_numbers(pdf, anchors, [plain(t) for t in headings])
            if found == pages:
                break
            pages = found
        else:
            problem(pdf.name, "the page numbers of the contents did not settle")
        print(f"{pdf.name}: {count} pages, {pdf.stat().st_size / 1e6:.1f} MB, {len(anchors)} bookmarks")


if __name__ == "__main__":
    main()
