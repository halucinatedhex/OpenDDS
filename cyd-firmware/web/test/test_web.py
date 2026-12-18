"""Page structure, themes, generated tables and build-time embedding. Also runs the JS tests under macOS's
JavaScriptCore (jsc), as there is no Node on the build machine."""

import gzip
import os
import re
import shutil
import subprocess
import sys

import pytest

WEB = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FW = os.path.dirname(WEB)
sys.path.insert(0, os.path.join(FW, "scripts"))

import embed_web  # noqa: E402
import gen_tables_js  # noqa: E402

JSC = "/System/Library/Frameworks/JavaScriptCore.framework/Versions/Current/Helpers/jsc"
THEMES = ["bench", "studio", "synth", "paper", "phosphor", "dark", "amber"]
VARS = ["bg", "card", "card2", "line", "text", "text2", "muted", "dim", "accent", "ink", "bad"]


def read(rel):
    with open(os.path.join(WEB, rel)) as f:
        return f.read()


def test_every_id_used_by_app_js_exists_in_index_html():
    html, js = read("index.html"), read("js/app.js")
    ids = set(re.findall(r'\bid=["\']?([\w-]+)', html))
    used = set(re.findall(r"""\$\(\s*['"]([\w-]+)['"]\s*\)""", js)) | set(
        re.findall(r"""getElementById\(\s*['"]([\w-]+)['"]\s*\)""", js))
    assert used, "app.js uses no ids?"
    assert sorted(used - ids) == []


def test_css_defines_every_theme_with_every_base_variable():
    css = read("css/app.css")
    for t in THEMES:
        m = re.search(r"body\[data-theme=%s\]\s*\{([^}]*)\}" % t, css)
        assert m, "theme %s missing" % t
        for v in VARS:
            assert re.search(r"--%s\s*:" % v, m.group(1)), "theme %s lacks --%s" % (t, v)


def test_pages_have_no_external_resources():
    for page in ("index.html",):
        html = read(page)
        assert not re.search(r"""(src|href)=["']?(https?:)?//""", html), page


def test_tables_js_is_current():
    with open(gen_tables_js.SRC) as f:
        assert read("js/tables.js") == gen_tables_js.render(gen_tables_js.parse(f.read()))


def test_embedding_round_trips_and_types():
    files = embed_web.collect(WEB)
    assert "/index.html" in files and "/js/app.js" in files
    assert not any(p.startswith("/test/") for p in files)
    header = embed_web.build_header({"/a.css": b"body{}", "/x.js": b"1"})
    m = re.search(r"WEB_GZ_0\[\] = \{([^}]*)\}", header)
    assert gzip.decompress(bytes(int(b) for b in m.group(1).split(","))) == b"body{}"
    assert '"/a.css", "text/css"' in header and '"/x.js", "application/javascript"' in header
    assert "WEB_ASSET_COUNT = 2" in header
    assert embed_web.build_header({"/a": b"x"}) == embed_web.build_header({"/a": b"x"})   # reproducible


def _jsc(*files):
    if not os.path.exists(JSC):
        pytest.skip("no jsc")
    r = subprocess.run([JSC] + [os.path.join(WEB, f) for f in files], capture_output=True, text=True, timeout=60)
    out = r.stdout + r.stderr
    assert r.returncode == 0 and "FAIL" not in out and "ALL PASS" in out, out


def test_js_logic():
    _jsc("js/tables.js", "js/logic.js", "test/logic_test.js")


def test_app_js_loads_and_runs_against_a_stub_dom():
    _jsc("test/dom_stub.js", "js/tables.js", "js/logic.js", "js/app.js", "test/app_load_test.js")
