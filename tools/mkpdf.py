#!/usr/bin/env python3
"""Builds the printable build guide and BOM:
  docs/nfpga_build_guide.pdf   cover, the guide (docs/build_guide.md), parts list, full wiring tables
  docs/nfpga_bom.pdf           the parts list on its own
Needs: python-markdown, Pillow, pypdf, Playwright (Chromium), mmdc (Mermaid CLI) for the diagram,
and the Inter, Inter Display and DejaVu Sans Mono fonts.
  pip install markdown pillow pypdf playwright && python3 -m playwright install chromium
  npm install -g @mermaid-js/mermaid-cli
Run: python3 tools/mkpdf.py
Optional: NFPGA_CHROMIUM=/path/to/chromium uses that browser (for both the PDF and mmdc) instead of
Playwright's own download; MMDC=/path/to/mmdc if mmdc is not on PATH.
"""
import base64, csv, datetime, html, os, re, subprocess, tempfile
import json
import markdown
from playwright.sync_api import sync_playwright

CHROMIUM = os.environ.get("NFPGA_CHROMIUM")          # optional browser to use instead of Playwright's
CHROME_ARGS = ["--no-sandbox", "--disable-gpu", "--font-render-hinting=none"]
MMDC = os.environ.get("MMDC", "mmdc")

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, "docs")
IMG = {   # blob ids in the guide -> local renders
    "blob/9e4c2b6a-153a": "marketing/stills/hero.png",
    "blob/d1b37e9c-4353": "marketing/stills/front.png",
    "blob/ebd78239-2620": "marketing/stills/carts.png",
    "blob/1c37faab-ea71": "marketing/stills/rear.png",
    "blob/be67715f-f96f": "marketing/stills/parts.png",
    "blob/62990e81-5b47": "case/renders/inside_upper.png",
    "blob/31959c73-33cb": "case/renders/inside_lower.png",
}
STAGE = {"1": "Stage 1: first build (case, pads, Pico W, POWER, RESET)", "2": "Stage 2: cart reader", "3": "Stage 3: Famicom expansion port",
         "4": "Stage 4: composite, audio and Zapper", "5": "Optional"}
RATE, TAX = 1.40, 0.15


def data_uri(path):
    p = os.path.join(ROOT, path)
    ext = os.path.splitext(p)[1].lstrip(".").replace("jpg", "jpeg")
    if ext == "png":   # shrink big renders to JPEG
        from PIL import Image
        im = Image.open(p).convert("RGB")
        im.thumbnail((1800, 1800))
        tmp = tempfile.mktemp(suffix=".jpg"); im.save(tmp, quality=84); p, ext = tmp, "jpeg"
    return f"data:image/{ext};base64," + base64.b64encode(open(p, "rb").read()).decode()


def mermaid_svg(src):
    d = tempfile.mkdtemp()
    open(f"{d}/d.mmd", "w").write(src)
    cfg = f"{d}/c.json"
    open(cfg, "w").write('{"theme":"neutral","themeVariables":{"fontFamily":"Inter, sans-serif","fontSize":"15px"}}')
    pcfg = f"{d}/p.json"
    pp = {"args": CHROME_ARGS}
    if CHROMIUM: pp["executablePath"] = CHROMIUM
    open(pcfg, "w").write(json.dumps(pp))
    subprocess.run([MMDC, "-i", f"{d}/d.mmd", "-o", f"{d}/d.svg", "-c", cfg, "-p", pcfg, "-b", "transparent"],
                   check=True, capture_output=True)
    svg = open(f"{d}/d.svg").read()
    return f'<div class="diagram">{svg}</div>'


def guide_html():
    md = open(os.path.join(DOCS, "build_guide.md")).read()
    m = re.search(r"```mermaid\n(.*?)```", md, re.S)
    md = md.replace(m.group(0), "MERMAID_HERE")
    body = markdown.markdown(md, extensions=["tables", "fenced_code", "sane_lists"])
    body = body.replace("<p>MERMAID_HERE</p>", mermaid_svg(m.group(1)))
    for k, v in IMG.items():
        body = body.replace(f'src="{k}"', f'src="{data_uri(v)}"')
    body = re.sub(r'<p>(<img [^>]*alt="([^"]*)"[^>]*>)</p>', r'<figure>\1<figcaption>\2</figcaption></figure>', body)
    return body


def bom_html():
    rows = list(csv.DictReader(open(os.path.join(ROOT, "bom.csv"))))
    out = ['<p class="note">Prices are estimates from typical AliExpress and Amazon.ca listings (US$), converted at '
           f'{RATE:.2f} CA$/US$ with {int(TAX*100)}% HST; check your cart. Packs are listed once, in the stage that '
           'first needs them. Search links: <b>A</b> = AliExpress, <b>Z</b> = Amazon.ca. The spreadsheet '
           '<code>nfpga_bom_by_stage.xlsx</code> has the same list with editable rates.</p>']
    totals = {}
    for st in STAGE:
        items = [r for r in rows if r["stage"] == st]
        if not items: continue
        cad = sum(float(r["est_usd_line"]) for r in items) * RATE * (1 + TAX)
        totals[st] = cad
        out.append(f'<h3>{STAGE[st]} <span class="sub">about CA${cad:,.0f}</span></h3>')
        out.append('<table class="bom"><thead><tr><th>Qty</th><th>Part</th><th>Notes</th><th class="r">Each (US$)</th>'
                   '<th>Buy</th></tr></thead><tbody>')
        for r in items:
            out.append(f'<tr><td class="c">{r["qty"]}</td><td><b>{html.escape(r["part"])}</b></td>'
                       f'<td class="n">{html.escape(r["notes"])}</td><td class="r">{float(r["est_usd_each"]):.2f}</td>'
                       f'<td class="c"><a href="{html.escape(r["aliexpress"])}">A</a> · <a href="{html.escape(r["amazon_ca"])}">Z</a></td></tr>')
        out.append("</tbody></table>")
    run, lines = 0, []
    for st in "1234":
        run += totals[st]; lines.append(f"<tr><td>{STAGE[st]}</td><td class='r'>CA${totals[st]:,.0f}</td><td class='r'>CA${run:,.0f}</td></tr>")
    summary = ('<table class="sum"><thead><tr><th>Stage</th><th class="r">Parts</th><th class="r">Running total</th></tr></thead><tbody>'
               + "".join(lines) + f"<tr><td>Shipping and fees, allowance</td><td class='r'>CA$10</td><td class='r'><b>CA${run + 10:,.0f}</b></td></tr></tbody></table>")
    return summary + "".join(out)


def wiring_html():
    md = open(os.path.join(ROOT, "hardware", "wiring.md")).read()
    md = re.sub(r"^# .*\n", "", md, count=1)
    md = re.sub(r"^(#{2,4}) ", lambda m: "#" * (len(m.group(1)) + 1) + " ", md, flags=re.M)
    return markdown.markdown(md, extensions=["tables", "sane_lists"])


CSS = """
@page { size: Letter; margin: 16mm 16mm 18mm 16mm; }
* { box-sizing: border-box; }
body { font-family: Inter, sans-serif; font-size: 10pt; line-height: 1.5; color: #121314; margin: 0; }
.cover { height: 279.4mm; padding: 26mm 22mm; background: #121314; color: #F4F3EF; display: flex; flex-direction: column; break-after: page; }
.cover .k { font: 500 9pt 'DejaVu Sans Mono', monospace; letter-spacing: .16em; text-transform: uppercase; color: #FF7A52; }
.cover h1 { font: 600 54pt 'Inter Display', Inter; letter-spacing: -.035em; line-height: .95; margin: 8mm 0 0; }
.cover h1 b { color: #E0502C; font-weight: 600; }
.cover .t { font-size: 15pt; color: #C9C8C3; margin-top: 6mm; max-width: 140mm; line-height: 1.4; }
.cover img { width: 100%; border-radius: 4mm; margin-top: auto; background: #F4F3F0; }
.cover .d { margin-top: 8mm; font-size: 9pt; color: #8a8984; display: flex; justify-content: space-between; }
.toc { break-after: page; }
.toc ol { font-size: 12pt; line-height: 2; padding-left: 10mm; }
h1.part { font: 600 26pt 'Inter Display', Inter; letter-spacing: -.02em; margin: 0 0 4mm; break-before: page; }
h2 { font: 600 17pt 'Inter Display', Inter; letter-spacing: -.015em; margin: 9mm 0 3mm; padding-top: 3mm; border-top: 1.5px solid #121314; break-after: avoid; }
h3 { font: 600 12.5pt Inter; margin: 6mm 0 2mm; break-after: avoid; }
h4 { font: 600 10.5pt Inter; margin: 5mm 0 1.5mm; break-after: avoid; }
h3 .sub { font-weight: 500; color: #5C5B57; font-size: 10pt; margin-left: 2mm; }
p, li { orphans: 3; widows: 3; }
code { font: 8.8pt 'DejaVu Sans Mono', monospace; background: #EDEBE6; padding: .3mm 1mm; border-radius: 1mm; }
table { width: 100%; border-collapse: collapse; margin: 3mm 0 4mm; font-size: 8.8pt; }
th { text-align: left; font-weight: 600; background: #121314; color: #F4F3EF; padding: 1.6mm 2mm; }
td { padding: 1.4mm 2mm; border-bottom: .6px solid #D6D4CE; vertical-align: top; }
tr { break-inside: avoid; }
thead { display: table-header-group; }
td.r, th.r { text-align: right; white-space: nowrap; } td.c { text-align: center; white-space: nowrap; }
td.n { color: #3E3D3A; font-size: 8.2pt; }
table.bom td:nth-child(2) { width: 30%; }
table.sum { width: 70%; font-size: 10pt; }
a { color: #B8361A; text-decoration: none; }
figure { margin: 4mm 0; break-inside: avoid; }
figure img { display: block; width: 100%; max-height: 88mm; object-fit: contain; border-radius: 2mm; background: #F4F3F0; }
figcaption { font-size: 8.5pt; color: #5C5B57; margin-top: 1.5mm; }
.diagram { margin: 4mm 0; text-align: center; break-inside: avoid; } .diagram svg { max-width: 100%; max-height: 88mm; height: auto; }
.note { font-size: 9pt; color: #3E3D3A; background: #F1EFEA; padding: 3mm 4mm; border-radius: 2mm; }
.wiring table { font-size: 7.8pt; } .wiring td { padding: 1mm 1.6mm; } .wiring h2 { font-size: 14pt; }
"""


def page(body, title):
    return f'<!doctype html><html><head><meta charset="utf-8"><title>{title}</title><style>{CSS}</style></head><body>{body}</body></html>'


FOOT = ('<div style="width:100%;font:8px Inter,sans-serif;color:#8a8984;padding:0 16mm;display:flex;justify-content:space-between">'
        '<span>nfpga · {title}</span><span><span class="pageNumber"></span> / <span class="totalPages"></span></span></div>')


def render(parts, out, title):
    """parts: [(html, with_footer)] rendered separately and joined (so the cover has no footer)."""
    from pypdf import PdfWriter, PdfReader
    w = PdfWriter()
    with sync_playwright() as p:
        b = p.chromium.launch(executable_path=CHROMIUM, args=CHROME_ARGS) if CHROMIUM else p.chromium.launch()
        for h, foot in parts:
            tmp = tempfile.mktemp(suffix=".html"); open(tmp, "w").write(h)
            pg = b.new_page(); pg.goto("file://" + tmp); pg.wait_for_timeout(500)
            pdf = tempfile.mktemp(suffix=".pdf")
            if foot:
                pg.pdf(path=pdf, print_background=True, prefer_css_page_size=True, display_header_footer=True,
                       header_template="<span></span>", footer_template=FOOT.format(title=title))
            else:
                pg.pdf(path=pdf, print_background=True, width="8.5in", height="11in", margin={"top": "0", "bottom": "0", "left": "0", "right": "0"})
            for pgx in PdfReader(pdf).pages: w.add_page(pgx)
            pg.close()
        b.close()
    w.add_metadata({"/Title": f"nfpga {title}", "/Author": "nfpga"})
    w.write(out)
    print("wrote", out, len(w.pages), "pages")


today = datetime.date.today().strftime("%B %Y")
cover = (f'<section class="cover"><div class="k">Build guide</div><h1>nfpg<b>a</b></h1>'
         '<div class="t">A NES and Famicom console on a Tang Nano 20K: carts or microSD, saves written back to the cart, '
         'HDMI and composite, in a printed case. Built in four stages, the first one already in its case.</div>'
         f'<img src="{data_uri("marketing/stills/hero.png")}"><div class="d"><span>Stages 1–4 · parts list · wiring</span><span>{today}</span></div></section>')
toc = ('<section class="toc"><h1 class="part" style="break-before:auto">Contents</h1><ol>'
       '<li>Overview</li><li>Parts by stage</li><li>What the parts do</li><li>Stage 1: your first build (and the case)</li><li>Stage 2: the cart reader</li>'
       '<li>Stage 3: the Famicom expansion port</li><li>Stage 4: composite, audio and the Zapper</li><li>Using it</li><li>Known limits</li>'
       '<li>Appendix A: parts list</li><li>Appendix B: wiring tables</li></ol></section>')
COVER_CSS = "@page { size: Letter; margin: 0 } body { margin: 0 }"
render([(page(cover, "nfpga").replace("</style>", COVER_CSS + "</style>"), False),
        (page(toc + guide_html()
              + '<h1 class="part">Appendix A: parts list</h1>' + bom_html()
              + '<h1 class="part">Appendix B: wiring tables</h1><div class="wiring">' + wiring_html() + "</div>", "nfpga build guide"), True)],
       os.path.join(DOCS, "nfpga_build_guide.pdf"), "build guide")
render([(page('<h1 class="part" style="break-before:auto">nfpga parts list</h1>' + bom_html(), "nfpga parts list"), True)],
       os.path.join(DOCS, "nfpga_bom.pdf"), "parts list")
