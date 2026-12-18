#!/usr/bin/env python3
import base64, hashlib, pathlib, sys
here=pathlib.Path(__file__).resolve().parent
html=(here/'dashboard.html').read_text();css=(here/'dashboard.css').read_text();js=(here/'profile_editor.js').read_text()+'\n'+(here/'machine_settings.js').read_text()+'\n'+(here/'wizard_ui.js').read_text()+'\n'+(here/'dashboard.js').read_text()
assert '</script' not in js.lower() and '</style' not in css.lower()
assert html.count('/* CSS */')==html.count('/* JS */')==1
html=html.replace('/* CSS */',css).replace('/* JS */',js)
def digest(s):return base64.b64encode(hashlib.sha256(s.encode()).digest()).decode()
csp="default-src 'none'; script-src 'sha256-"+digest(js)+"'; style-src 'sha256-"+digest(css)+"'; connect-src 'self'; img-src data:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'"
assert ')GAGGIAHTML"' not in html
header='#pragma once\n#include <string_view>\nnamespace gaggia::target {\ninline constexpr char DashboardHtml[]=R"GAGGIAHTML('+html+')GAGGIAHTML";\ninline constexpr char DashboardCsp[]="'+csp+'";\n}\n'
path=here.parent/'target/DashboardAsset.h'
if '--check' in sys.argv:assert path.read_text()==header
else:path.write_text(header)
print(f'Embedded dashboard {len(html.encode())} bytes; CSP hashes verified.')
