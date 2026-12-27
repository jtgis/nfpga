#!/usr/bin/env python3
"""Builds the GitHub Pages site in docs/ from the ad page (marketing/web/ad_page.dc.html):
  docs/index.html          the ad as a plain static page
  docs/assets/             its images, the film and poster
Links to the repo find it on their own when the site is served from <user>.github.io/<repo>;
anywhere else they use REPO_URL below (edit it, or the data-repo attribute in index.html).
Run: python3 tools/mksite.py
"""
import os, re, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, "docs")
REPO_URL = "https://github.com/jtgis/nfpga"
ACCENT = "#B8361A"
WEB = os.path.join(ROOT, "marketing", "web")
ASSETS = {   # blob id on the ad page -> file
    "8eb46a8166973ca89303523a62acbda5": "hero.jpg", "ecf2d99be58e94ddfb376cbbafd464aa": "top.jpg",
    "bc74210c83b3d365fa9aff9f4f813e77": "nes.jpg", "e40247033149f365b808599aed4fc586": "front.jpg",
    "d0d5abec95a6a7de07ee73f8c11aa9c3": "ports.jpg", "3a58f34b3d7321f8a3555f974f15b584": "rear.jpg",
    "6170614d2f224f91dbc6a2e7d55e097d": "parts.jpg", "97158e4e0e82ef6a8d4a08ee3125a426": "side.jpg",
    "6652c17eccd366a21f15e62c3ba7ad65": "film_poster.jpg", "5379de07668ce2de536ef2b0610ea702": "nfpga_film.mp4",
}
src = open(os.path.join(WEB, "ad_page.dc.html")).read()
helmet = re.search(r"<helmet>(.*?)</helmet>", src, re.S).group(1)
body = re.search(r"</helmet>\s*(.*?)</x-dc>", src, re.S).group(1)
body = body.replace("{{accent}}", ACCENT)
for k, v in ASSETS.items():
    body = body.replace(f"/_blob/{k}", f"assets/{v}")
assert "/_blob/" not in body, re.findall(r"/_blob/\w+", body)

H2 = "font-family: 'Inter Tight', sans-serif; font-weight: 600; font-size: clamp(36px, 4.6vw, 60px); line-height: 1.02; letter-spacing: -0.03em; margin: 16px 0 0"
KICK = "font-family: 'JetBrains Mono', monospace; font-size: 13px; letter-spacing: 0.14em; text-transform: uppercase; color: #5C5B57"
BTN_DARK = "text-decoration: none; background: #121314; color: #F4F3EF; padding: 16px 26px; border-radius: 999px; font-weight: 600; font-size: 16px"
BTN_LINE = "text-decoration: none; padding: 16px 26px; border-radius: 999px; font-weight: 600; font-size: 16px; border: 1.5px solid #121314"
# nav: a Build link
body = body.replace('<a href="#inside" style="text-decoration: none">Inside</a>',
                    '<a href="#inside" style="text-decoration: none">Inside</a>\n      <a href="#build" style="text-decoration: none">Build it</a>', 1)
# a "build your own" section before the footer
build = f'''
  <!-- build -->
  <section id="build" style="max-width: 1200px; margin: 0 auto; padding: 0 24px 112px">
    <div style="border: 1px solid #CFCDC7; border-radius: 28px; padding: clamp(32px, 6vw, 64px); display: flex; flex-wrap: wrap; gap: 40px; align-items: flex-end; justify-content: space-between">
      <div style="flex: 1 1 460px; min-width: 0">
        <div style="{KICK}">Build it</div>
        <h2 style="{H2}">Make your own nfpga.</h2>
        <p style="margin: 20px 0 0; color: #3E3D3A; font-size: 18px; max-width: 620px">Four stages, each one a console you can play before you start the next. The first is a whole console in its printed case, playing games from microSD with NES and Bluetooth controllers; then the cart reader, the Famicom expansion port, and composite, audio and the Zapper. The guide has every part, every wire and every step.</p>
      </div>
      <div style="display: flex; flex-wrap: wrap; gap: 12px">
        <a href="nfpga_build_guide.pdf" style="{BTN_DARK}">Build guide (PDF)</a>
        <a href="nfpga_bom.pdf" style="{BTN_LINE}">Parts list (PDF)</a>
        <a href="{REPO_URL}" data-repo style="{BTN_LINE}">Project files on GitHub</a>
      </div>
    </div>
  </section>
'''
body = body.replace("  <!-- footer -->", build + "\n  <!-- footer -->", 1)
# footer links
body = re.sub(r'(<footer[^>]*>\s*<div[^>]*>\s*<div[^>]*>nfpg<span[^>]*>a</span></div>)',
              r'\1\n      <nav aria-label="Project links" style="display: flex; gap: 20px; font-weight: 500; color: #121314">'
              rf'<a href="nfpga_build_guide.pdf">Build guide</a><a href="nfpga_bom.pdf">Parts list</a><a href="{REPO_URL}" data-repo>GitHub</a></nav>',
              body, count=1)
assert body.count("data-repo") == 2

page = f'''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>nfpga — NES and Famicom, in hardware</title>
<meta name="description" content="nfpga: an FPGA console for the NES and Famicom games you own. Play the cartridge or a game from microSD, with your saves written back to the cart.">
<meta property="og:title" content="nfpga — NES and Famicom, in hardware">
<meta property="og:description" content="Your cartridges. Your saves. An FPGA console for the NES and Famicom games you own.">
<meta property="og:type" content="website">
<meta property="og:image" content="assets/hero.jpg">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Crect width='32' height='32' rx='7' fill='%23121314'/%3E%3Ctext x='16' y='22' font-family='Arial' font-weight='700' font-size='17' text-anchor='middle' fill='%23F4F3EF'%3En%3Ctspan fill='%23E0502C'%3Ea%3C/tspan%3E%3C/text%3E%3C/svg%3E">
{helmet.strip()}
<style>html{{scroll-behavior:smooth}} img,video{{max-width:100%}}</style>
</head>
<body>
{body.strip()}
<script>
// Point the GitHub links at this repo when served from <user>.github.io/<repo>/
(function () {{
  var h = location.hostname, m = h.match(/^([^.]+)\\.github\\.io$/);
  if (!m) return;
  var repo = location.pathname.split('/').filter(Boolean)[0];
  var url = 'https://github.com/' + m[1] + (repo ? '/' + repo : '');
  document.querySelectorAll('a[data-repo]').forEach(function (a) {{ a.href = url; }});
}})();
</script>
</body>
</html>
'''
os.makedirs(os.path.join(DOCS, "assets"), exist_ok=True)
open(os.path.join(DOCS, "index.html"), "w").write(page)
for f in ASSETS.values():
    s = os.path.join(ROOT, "marketing", f) if f.endswith(".mp4") else os.path.join(WEB, f)
    d = os.path.join(DOCS, "assets", f)
    if not os.path.exists(s) and os.path.exists(d):   # the film's source is not kept in the repo; keep the copy in docs/
        continue
    shutil.copy(s, d)
open(os.path.join(DOCS, ".nojekyll"), "w").close()
print("wrote docs/index.html and", len(ASSETS), "assets")
