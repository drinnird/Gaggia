#!/usr/bin/env python3
import base64, hashlib, pathlib, sys
here=pathlib.Path(__file__).resolve().parent
html=(here/'dashboard.html').read_text();css=(here/'dashboard.css').read_text();js=(here/'profile_editor.js').read_text()+'\n'+(here/'machine_settings.js').read_text()+'\n'+(here/'wizard_ui.js').read_text()+'\n'+(here/'dashboard.js').read_text()
assert '</script' not in js.lower() and '</style' not in css.lower()
assert html.count('/* CSS */')==html.count('/* JS */')==1
html=html.replace('/* CSS */',css).replace('/* JS */',js)
# Local audited source transcriptions remain inspection-only. Native factory records are separate.
import html as html_escape
factory=here.parent/'profile_security/factory_sources'
options=[]
for slug,name in [('iuiuiu-classic','IUIUIU Classic'),('londinium','Londinium'),('adaptive','Adaptive'),('filter-21','Filter 2.1'),('blooming-espresso','Blooming espresso')]:
    data=(factory/(slug+'.json')).read_bytes()
    assert 0<len(data)<=16384
    options.append('<option value="'+slug+'" data-source="'+base64.b64encode(data).decode()+'">'+html_escape.escape(name)+'</option>')
assert html.count('<!-- FACTORY SOURCES -->')==1
html=html.replace('<!-- FACTORY SOURCES -->',''.join(options))

def digest(s):return base64.b64encode(hashlib.sha256(s.encode()).digest()).decode()
csp="default-src 'none'; script-src 'sha256-"+digest(js)+"'; style-src 'sha256-"+digest(css)+"'; connect-src 'self'; img-src data:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'"
assert ')GAGGIAHTML"' not in html
header='#pragma once\n#include <string_view>\nnamespace gaggia::target {\ninline constexpr char DashboardHtml[]=R"GAGGIAHTML('+html+')GAGGIAHTML";\ninline constexpr char DashboardCsp[]="'+csp+'";\n}\n'
path=here.parent/'target/DashboardAsset.h'
# A separate compile-time asset retains the identical JS/CSS and CSP. The
# isolated image must never visually present synthetic data as real readings.
banner='<aside data-shot-source="synthetic"><h2>USB-ONLY SYNTHETIC WEB TEST</h2><p>Machine disconnected. All telemetry is simulated. Profile and settings changes are volatile on the ESP32 test image; no physical output authority. Use the temporary owner password from the USB console.</p></aside>'
assert html.count('<main>')==1
isolated=header.replace('<main>','<main>'+banner,1).replace('id="sensorDiagnostics"','id="sensorDiagnostics" hidden',1)
iso_path=here.parent/'target/IsolatedDashboardAsset.h'
test_banner='<aside data-shot-source="synthetic"><h2>USB-ONLY SYNTHETIC WEB TEST</h2><p>Machine disconnected. No login password. Anyone on this test network can edit synthetic profiles. Test storage only. Configure Wi-Fi in Network settings or through USB. HTTP traffic is unencrypted, including router passwords. Use HTTPS with a verified certificate for secrets; use a separate test network.</p></aside>'
passwordless=header.replace('id="sensorDiagnostics"','id="sensorDiagnostics" hidden',1).replace('<main>','<main>'+test_banner,1).replace('<label for="password">Owner password</label><input id="password" type="password" autocomplete="current-password" required><button>Sign in</button>','<input id="password" type="hidden" value=""><button>Open test dashboard</button>')
passwordless=passwordless.replace('data-select-service="disabled" hidden disabled','data-select-service="enabled" disabled',1)
passwordless=passwordless.replace('data-stop-service="disabled"','data-stop-service="enabled"',1)
passwordless=passwordless.replace('data-display-service="disabled"','data-display-service="enabled"',1)
passwordless=passwordless.replace('<h1>Machine monitor</h1>', '<h1>Machine monitor</h1><small id="machineClock"></small>',1)
passwordless=passwordless.replace('</nav>','<button id="network" aria-pressed="false">Network</button></nav>',1).replace('<section id="calibrationPanel" hidden>','<section id="networkPanel" hidden><h2>Network settings</h2><p id="wifiTransportWarning">HTTP is unencrypted. Router passwords are sent in plaintext. Prefer HTTPS and verify the certificate fingerprint via USB. Use only a separate test network.</p><p id="wifiStatus" role="status">Read network status.</p><div class="actions"><button id="wifiRefresh" type="button">Refresh status</button><button id="wifiScan" type="button">Scan for networks</button></div><label for="wifiList">Available WPA/WPA2 test networks</label><select id="wifiList"><option value="">Scan or enter manually</option></select><label for="wifiSsid">Network name (SSID)</label><input id="wifiSsid" maxlength="32" autocomplete="off"><label for="wifiPassword">Network password</label><input id="wifiPassword" type="password" maxlength="63" autocomplete="new-password"><label><input id="wifiRemember" type="checkbox" checked> Remember network</label><div class="actions"><button id="wifiConnect" type="button">Connect</button><button id="wifiForget" type="button">Forget saved network</button></div><p>After connection the device changes networks. Rejoin your test router and find the new address using the router or USB console. If connection fails, reconnect to the fallback AP at http://192.168.4.1 or https://192.168.4.1.</p></section>'+'<section id="calibrationPanel" hidden>',1)
passwordless=passwordless.replace('Provisioning, password changes and certificate management: not available.','Use the Network tab for browser setup over HTTP or HTTPS, or USB for recovery. Production provisioning is not available.')
# Only isolated passwordless asset may connect to the fixed public catalog origin.
passwordless=passwordless.replace('id="onlineCommunity" hidden','id="onlineCommunity"',1).replace("connect-src 'self';","connect-src 'self' https://api.github.com;",1)
# The authenticated target already owns the native RAM selection and preference
# APIs. Expose their real endpoints, without bypassing storage admission.
# Browser-only community fetching uses the same fixed public origin, explicit
# actions and omitted credentials as the isolated dashboard.
header=header.replace('Only default brew temperature has a writable controller API today.','Default brew temperature, steam temperature and brew delta have controller-owned apply paths. Durable changes wait for the controller-owned idle storage window.',1)
header=header.replace('<h3>Default brew temperature</h3>', '<h3>Default brew temperature</h3>',1)
header=header.replace('<section id="settingsPanel" hidden>','<section id="settingsPanel" hidden><fieldset id="thermalSettings" data-thermal-service="enabled" hidden><legend>Boiler and brew compensation</legend><label for="steamTarget">Steam temperature (°C)</label><input id="steamTarget" type="number" min="110" max="140" step="1" disabled><label><input id="brewDelta" type="checkbox" disabled> Brew delta compensation</label><button id="applyThermal" type="button" disabled>Apply when idle</button><p id="thermalStatus" role="status"></p></fieldset>',1)
header=header.replace('<section id="settingsPanel" hidden>','<section id="settingsPanel" hidden><fieldset id="brewingPrefs" data-brewing-service="enabled"><legend>Brewing preferences</legend><label for="startupRecipe">Startup profile</label><select id="startupRecipe" disabled></select><label><input id="basketPrefill" type="checkbox" disabled> Basket prefill</label><button id="readBrewing" type="button">Read / refresh</button><button id="applyBrewing" type="button" disabled>Apply when idle</button><p id="brewingStatus" role="status"></p></fieldset>',1)
header=header.replace('id="onlineCommunity" hidden','id="onlineCommunity"',1).replace("connect-src 'self';","connect-src 'self' https://api.github.com;",1)
header=header.replace('data-select-service="disabled" hidden disabled','data-select-service="enabled" disabled',1)
header=header.replace('data-delivery-capture="disabled"','data-delivery-capture="enabled"',1)
header=header.replace('<label>Return home<select id="deviceReturnHome">','<label>Automatic live shot timer<select id="deviceShotTimer"><option value="1">On</option><option value="0">Off</option></select></label><label>Return home<select id="deviceReturnHome">',1)
header=header.replace('data-stop-service="disabled"','data-stop-service="enabled"',1).replace('data-display-service="disabled"','data-display-service="enabled"',1)
header=header.replace('<h1>Machine monitor</h1>', '<h1>Machine monitor</h1><small id="machineClock"></small>',1)
header=header.replace('Provisioning, password changes and certificate management: not available.','Network discovery is available on the Network tab; initial provisioning and credential changes are not yet available.',1)
header=header.replace('Isolated test service only. Store a validated native draft','Store a validated native draft',1).replace('It is not selected for extraction.','Selection is a separate explicit action; only the physical brew switch starts extraction.',1)
header=header.replace('</nav>','<button id="network" aria-pressed="false">Network</button></nav>',1).replace('<section id="calibrationPanel" hidden>','<section id="networkPanel" data-scan-only="true" hidden><h2>Network settings</h2><p>2.4 GHz only. Choose a network on the touchscreen. Save or forget here when the machine is idle; outputs remain off during the storage transaction. First-time identity provisioning is local commissioning.</p><p id="wifiStatus" role="status">Read network status.</p><div class="actions"><button id="wifiRefresh" type="button">Refresh status</button><button id="wifiScan" type="button">Scan for networks</button></div><label for="wifiList">Discovered networks</label><select id="wifiList"><option value="">Scan to discover networks</option></select><div class="actions"><button id="wifiProtectedSave" type="button">Save verified network</button><button id="wifiProtectedForget" type="button">Forget network</button></div><h3>Machine name</h3><p>Discovery label only; the existing gaggia.local hostname and TLS identity stay unchanged.</p><label>Machine name<input id="machineName" maxlength="32" autocomplete="off" disabled></label><div class="actions"><button id="machineNameSave" type="button" disabled>Save name</button><button id="machineNameRead" type="button">Refresh name</button></div><p id="machineNameStatus" role="status"></p></section><section id="calibrationPanel" hidden>',1)
passwordless_path=here.parent/'target/PasswordlessDashboardAsset.h'
if '--check' in sys.argv:
    assert path.read_text()==header and iso_path.read_text()==isolated and passwordless_path.read_text()==passwordless
else:
    path.write_text(header);iso_path.write_text(isolated);passwordless_path.write_text(passwordless)
print(f'Embedded dashboard {len(html.encode())} bytes; CSP hashes verified.')
