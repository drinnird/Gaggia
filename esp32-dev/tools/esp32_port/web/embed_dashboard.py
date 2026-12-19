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
# A separate compile-time asset retains the identical JS/CSS and CSP. The
# isolated image must never visually present synthetic data as real readings.
banner='<aside><h2>USB-ONLY SYNTHETIC WEB TEST</h2><p>Machine disconnected. All telemetry is simulated. Profile and settings changes are volatile on the ESP32 test image; no physical output authority. Use the temporary owner password from the USB console.</p></aside>'
assert html.count('<main>')==1
isolated=header.replace('<main>','<main>'+banner,1)
iso_path=here.parent/'target/IsolatedDashboardAsset.h'
test_banner='<aside><h2>USB-ONLY SYNTHETIC WEB TEST</h2><p>Machine disconnected. No login password. Anyone on this test network can edit synthetic profiles. Test storage only. Configure Wi-Fi through the Windows flasher USB setup; use a separate test network.</p></aside>'
passwordless=header.replace('<main>','<main>'+test_banner,1).replace('<label for="password">Owner password</label><input id="password" type="password" autocomplete="current-password" required><button>Sign in</button>','<input id="password" type="hidden" value=""><button>Open test dashboard</button>')
passwordless_path=here.parent/'target/PasswordlessDashboardAsset.h'
if '--check' in sys.argv:
    assert path.read_text()==header and iso_path.read_text()==isolated and passwordless_path.read_text()==passwordless
else:
    path.write_text(header);iso_path.write_text(isolated);passwordless_path.write_text(passwordless)
print(f'Embedded dashboard {len(html.encode())} bytes; CSP hashes verified.')
