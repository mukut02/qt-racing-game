#!/usr/bin/env python3
"""Render REPORT.md to Apex_Velocity_Report.pdf.

Needs: markdown-it-py and Pygments (Python), Google Chrome or Chromium, and pdftotext (poppler-utils).
The title page is filled from the `<!-- title ... -->` block at the top of REPORT.md; empty fields are left out.
The PDF is printed twice: the first pass finds the page of every heading for the table of contents.

    python3 docs/report/build_report.py
"""
import html
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

from markdown_it import MarkdownIt
from pygments import highlight
from pygments.formatters import HtmlFormatter
from pygments.lexers import get_lexer_by_name
from pygments.util import ClassNotFound

HERE = pathlib.Path(__file__).resolve().parent
SOURCE = HERE / "REPORT.md"
TARGET = HERE / "Apex_Velocity_Report.pdf"
FORMATTER = HtmlFormatter(style="friendly", nowrap=True)

CSS = """
@page { size: A4; margin: 15mm 16mm 16mm 16mm;
  @bottom-center { content: counter(page); font: 9pt 'Liberation Sans', Arial, sans-serif; color: #55657d; }
  @top-right { content: 'Apex Velocity: Project Report'; font: 8pt 'Liberation Sans', Arial, sans-serif; color: #8a96a8; } }
@page title { margin: 0; @bottom-center { content: none; } @top-right { content: none; } }
* { box-sizing: border-box; }
body { margin: 0; font: 10pt/1.4 'Liberation Serif', 'Times New Roman', serif; color: #1a2230;
       -webkit-print-color-adjust: exact; print-color-adjust: exact; }
h2, h3, th, .title, .toc, figcaption, .path { font-family: 'Liberation Sans', Arial, sans-serif; }
h2 { font-size: 15pt; color: #16365f; border-bottom: 1.5pt solid #16365f; padding-bottom: 3pt; margin: 16pt 0 8pt; break-after: avoid; }
h3 { font-size: 11.5pt; color: #24507f; margin: 11pt 0 5pt; break-after: avoid; }
p { margin: 0 0 7pt; text-align: justify; orphans: 3; widows: 3; }
ul, ol { margin: 0 0 7pt; padding-left: 18pt; } li { margin-bottom: 2pt; }
a { color: #1f5fa8; text-decoration: none; overflow-wrap: anywhere; }
code { font: 8.8pt 'DejaVu Sans Mono', 'Liberation Mono', monospace; background: #eef1f6; padding: 0 2pt; border-radius: 2pt; }
.code { margin: 3pt 0 9pt; break-inside: avoid; }
.path { font-size: 8pt; color: #55657d; background: #e4eaf3; border: .6pt solid #c9d3e2; border-bottom: 0;
        padding: 2pt 7pt; display: inline-block; border-radius: 3pt 3pt 0 0; }
pre { margin: 0; padding: 6pt 8pt; background: #f7f9fc; border: .6pt solid #c9d3e2; border-radius: 0 3pt 3pt 3pt;
      white-space: pre-wrap; overflow-wrap: anywhere; }
pre code { font-size: 7.5pt; line-height: 1.36; background: none; padding: 0; }
table { width: 100%; border-collapse: collapse; margin: 3pt 0 10pt; font-size: 9.2pt; line-height: 1.3; }
th { background: #16365f; color: #fff; text-align: left; font-size: 8.8pt; }
th, td { border: .6pt solid #c2cbda; padding: 3pt 6pt; vertical-align: top; }
tr { break-inside: avoid; } tr:nth-child(even) td { background: #f2f5fa; }
.figrow { display: flex; gap: 8pt; justify-content: center; align-items: flex-start; margin: 5pt 0 10pt; break-inside: avoid; }
figure { margin: 0; flex: 1 1 0; text-align: center; min-width: 0; }
figure img { max-width: 100%; border: .6pt solid #9aa8bd; border-radius: 2pt; }
.single figure { flex: 0 0 62%; } .single.medium figure { flex-basis: 50%; } .single.small figure { flex-basis: 40%; }
figure.diagram img { border: 0; max-height: 92mm; } .single.diag figure { flex-basis: 100%; }
figcaption { font-size: 8.3pt; color: #45546c; margin-top: 3pt; line-height: 1.3; }
.title { page: title; height: 297mm; overflow: hidden; padding: 24mm 20mm; text-align: center; background: #0b1424; color: #fff;
         display: flex; flex-direction: column; align-items: center; justify-content: space-between; break-after: page; }
.title .kind { letter-spacing: 4pt; text-transform: uppercase; color: #35d8f0; font-size: 11pt; }
.title h1 { font-size: 40pt; letter-spacing: 3pt; margin: 8pt 0; text-transform: uppercase; }
.title .sub { font-size: 13pt; color: #c8d4e6; max-width: 135mm; margin: 0 auto; }
.title img { width: 100%; border: 1pt solid #35d8f0; border-radius: 3pt; }
.title .meta { font-size: 11pt; line-height: 1.75; color: #dbe4f2; }
.title .meta b { color: #35d8f0; font-weight: 600; }
.toc { break-after: page; columns: 2; column-gap: 9mm; } .toc h2 { margin-top: 0; column-span: all; }
.toc div { display: flex; align-items: baseline; gap: 5pt; line-height: 1.55; break-inside: avoid; }
.toc .l2 { font-weight: 700; font-size: 10pt; margin-top: 3.5pt; color: #16365f; }
.toc .l3 { padding-left: 14pt; font-size: 8.8pt; line-height: 1.36; color: #33415a; }
.toc .dots { flex: 1; border-bottom: .8pt dotted #8a96a8; }
"""


def render_code(code, lang):
    try:
        lexer = get_lexer_by_name(lang or "text")
    except ClassNotFound:
        lexer = get_lexer_by_name("text")
    return highlight(code, lexer, FORMATTER)


def title_page(block):
    meta = {}
    for line in block.splitlines():
        key, sep, value = line.partition(":")
        if sep and value.strip():
            meta[key.strip()] = html.escape(value.strip())
    rows = []
    for key, label in (("authors", "Submitted by"), ("rolls", "Roll numbers"), ("guide", "Project guide"),
                       ("department", "Department"), ("institution", "Institution")):
        if key in meta:
            rows.append(f"<div><b>{label}</b><br>{meta[key]}</div>")
    cover = f'<img src="{meta["cover"]}" alt="">' if "cover" in meta else ""
    return (f'<section class="title"><div><div class="kind">{meta.get("kind", "")}</div><h1>{meta.get("title", "")}</h1>'
            f'<div class="sub">{meta.get("subtitle", "")}</div></div>{cover}'
            f'<div class="meta">{"".join(rows)}</div><div class="meta">{meta.get("date", "")}</div></section>')


def figures(body):
    """A paragraph made only of images becomes a row of numbered, captioned figures."""
    count = 0

    def row(match):
        nonlocal count
        images = re.findall(r"<img [^>]*>", match.group(1))
        out, classes = [], []
        for tag in images:
            attrs = dict(re.findall(r'(\w+)="([^"]*)"', tag))
            count += 1
            diagram = attrs["src"].endswith(".svg")
            if attrs.get("title"):
                classes.append(attrs["title"])
            if diagram:
                classes.append("diag")
            cls = ' class="diagram"' if diagram else ""
            out.append(f'<figure{cls}><img src="{attrs["src"]}" alt=""><figcaption><b>Figure {count}.</b> '
                       f'{attrs.get("alt", "")}</figcaption></figure>')
        if len(images) == 1:
            classes.append("single")
        return f'<div class="figrow {" ".join(classes)}">{"".join(out)}</div>'

    return re.sub(r"<p>((?:<img [^>]*>\s*)+)</p>", row, body)


def build_body(markdown):
    md = MarkdownIt("commonmark").enable("table")
    md.add_render_rule("fence", lambda self, tokens, i, options, env: (
        f'<pre><code>{render_code(tokens[i].content, tokens[i].info.strip())}</code></pre>\n'))
    body = md.render(markdown)
    # A line holding only a file path labels the code block that follows it.
    body = re.sub(r"<p><code>([\w./-]+)</code></p>\n(<pre>.*?</pre>)",
                  r'<div class="code"><span class="path">\1</span>\2</div>', body, flags=re.S)
    body = re.sub(r'(?<!</span>)(<pre><code>.*?</code></pre>)', r'<div class="code">\1</div>', body, flags=re.S)
    return figures(body)


def contents(headings, pages):
    rows = ["<h2>Contents</h2>"]
    for n, (level, text) in enumerate(headings):
        rows.append(f'<div class="l{level}"><a href="#h{n}">{text}</a><span class="dots"></span>'
                    f'<span>{pages.get(n, "00")}</span></div>')
    return f'<section class="toc">{"".join(rows)}</section>'


def print_pdf(chrome, page, pdf):
    subprocess.run([chrome, "--headless", "--disable-gpu", "--no-pdf-header-footer", "--generate-pdf-document-outline",
                    "--allow-file-access-from-files", f"--print-to-pdf={pdf}", page.as_uri()],
                   check=True, capture_output=True, timeout=180)


def find_pages(pdf, headings):
    text = subprocess.run(["pdftotext", "-layout", str(pdf), "-"], check=True, capture_output=True, text=True).stdout
    squash = lambda s: re.sub(r"\s+", "", s).lower()
    sheets = [[squash(line) for line in sheet.splitlines()] for sheet in text.split("\f")]
    # Body text starts after the contents pages, which are the only ones with the "Contents" heading and its entries.
    start = next(i for i, lines in enumerate(sheets) if "contents" in lines) + 1
    pages, at = {}, start
    for n, (_, title) in enumerate(headings):
        wanted = squash(html.unescape(title))
        for i in range(at, len(sheets)):
            if wanted in sheets[i]:
                pages[n], at = i + 1, i
                break
    return pages


def main():
    chrome = next((c for c in ("google-chrome", "chromium", "chromium-browser") if shutil.which(c)), None)
    if not chrome:
        sys.exit("Google Chrome or Chromium is needed to print the PDF.")
    source = SOURCE.read_text(encoding="utf-8")
    block = re.match(r"<!-- title\n(.*?)\n-->\n", source, re.S)
    markdown = source[block.end():]
    markdown = re.sub(r"^# .*\n", "", markdown, count=1, flags=re.M)  # the title page replaces the top heading
    body = build_body(markdown)

    headings = []

    def anchor(match):
        headings.append((int(match.group(1)), match.group(2)))
        return f'<h{match.group(1)} id="h{len(headings) - 1}">{match.group(2)}</h{match.group(1)}>'

    body = re.sub(r"<h([23])>(.*?)</h\1>", anchor, body)
    pygments_css = FORMATTER.get_style_defs("pre code")

    with tempfile.NamedTemporaryFile("w", suffix=".html", dir=HERE, delete=False, encoding="utf-8") as handle:
        page = pathlib.Path(handle.name)
    try:
        pages = {}
        for _ in range(2):
            doc = (f'<!doctype html><html lang="en"><head><meta charset="utf-8"><title>Apex Velocity: Project Report</title>'
                   f'<style>{pygments_css}{CSS}</style></head><body>{title_page(block.group(1))}'
                   f'{body.replace("<!-- toc -->", contents(headings, pages))}</body></html>')
            page.write_text(doc, encoding="utf-8")
            print_pdf(chrome, page, TARGET)
            pages = find_pages(TARGET, headings)
    finally:
        page.unlink(missing_ok=True)
    missing = [headings[n][1] for n in range(len(headings)) if n not in pages]
    if missing:
        sys.exit(f"No page found for: {missing}")
    print(f"Wrote {TARGET}")


if __name__ == "__main__":
    main()
