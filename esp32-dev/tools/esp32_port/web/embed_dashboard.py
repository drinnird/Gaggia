#!/usr/bin/env python3
import base64, gzip, hashlib, json, pathlib, sys
here=pathlib.Path(__file__).resolve().parent
html=(here/'dashboard.html').read_text();css=(here/'dashboard.css').read_text();js=(here/'profile_editor.js').read_text()+'\n'+(here/'machine_settings.js').read_text()+'\n'+(here/'wizard_ui.js').read_text()+'\n'+(here/'dashboard.js').read_text()
bundled=[{'name':f.name,'raw':f.read_text()} for f in sorted((here.parent/'profile_security/factory_sources').glob('*.json'))]
js='const bundledCommunitySources='+json.dumps(bundled,ensure_ascii=True,separators=(',',':')).replace('<','\\u003c')+';\n'+js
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
banner='<aside data-shot-source="synthetic"><h2>USB-ONLY SYNTHETIC WEB TEST</h2><p>Machine disconnected. All telemetry is simulated. Profile and settings changes are volatile on the ESP32 test image; no physical output authority. Use the temporary owner password from the USB console.</p></aside>'
assert html.count('<main>')==1
isolated=header.replace('<main>','<main>'+banner,1).replace('id="sensorDiagnostics"','id="sensorDiagnostics" hidden',1)
iso_path=here.parent/'target/IsolatedDashboardAsset.h'
test_banner='<aside data-shot-source="synthetic" aria-label="USB test mode"><small>USB test · synthetic readings</small></aside><!-- USB-ONLY SYNTHETIC WEB TEST -->'
passwordless=header.replace('id="sensorDiagnostics"','id="sensorDiagnostics" hidden',1).replace('<main>','<main>'+test_banner,1).replace('<label for="password">Owner password</label><input id="password" type="password" autocomplete="current-password" required><button>Sign in</button>','<input id="password" type="hidden" value=""><button>Connect to test dashboard</button>')
# Show the synthetic dashboard immediately, but keep controls inert until the
# existing same-origin session endpoint has returned valid credentials.
passwordless=passwordless.replace('<form id="login">','<form id="login" data-auto-connect="true" hidden>',1).replace('<section id="panel" hidden>','<section id="panel" inert>',1).replace('Sign in to view the machine.','Connecting to test machine…',1)
# USB simulation uses a separate route; operational asset requires reviewed commissioning.
passwordless=passwordless.replace('data-automated-calibration="disabled"','data-automated-calibration="simulation"',1)
passwordless=passwordless.replace('data-select-service="disabled" hidden disabled','data-select-service="enabled" disabled',1)
passwordless=passwordless.replace('data-stop-service="disabled"','data-stop-service="enabled"',1)
passwordless=passwordless.replace('data-display-service="disabled"','data-display-service="enabled"',1)
passwordless=passwordless.replace('<h1>Gaggia | ESP32</h1>', '<h1>Gaggia | ESP32</h1><small id="machineClock"></small>',1)
passwordless=passwordless.replace('</nav>','<button id="network" aria-pressed="false">Network</button></nav>',1).replace('<section id="calibrationPanel" hidden>','<section id="networkPanel" hidden><h2>Wi-Fi networks</h2><p>2.4 GHz networks only</p><p id="wifiStatus" role="status">Read network status.</p><div class="actions"><button id="wifiRefresh" type="button">Refresh status</button><button id="wifiScan" type="button">Scan for networks</button></div><label for="wifiList">Available WPA/WPA2 test networks</label><select id="wifiList"><option value="">Scan or enter manually</option></select><label for="wifiSsid">Network name (SSID)</label><input id="wifiSsid" maxlength="32" autocomplete="off"><label for="wifiPassword">Network password</label><input id="wifiPassword" type="password" maxlength="63" autocomplete="new-password"><label><input id="wifiRemember" type="checkbox" checked> Remember network</label><div class="actions"><button id="wifiConnect" type="button">Connect</button><button id="wifiForget" type="button">Forget saved network</button></div><p>After connection the device changes networks. Rejoin your test router and find the new address using the router or USB console. If connection fails, reconnect to the fallback AP at http://192.168.4.1 or https://192.168.4.1.</p></section>'+'<section id="calibrationPanel" hidden>',1)
passwordless=passwordless.replace('Provisioning, password changes and certificate management: not available.','Use the Network section in Control panel for browser setup over HTTP or HTTPS, or USB for recovery. Production provisioning is not available.')
# Only isolated passwordless asset may connect to the fixed public catalog origin.
passwordless=passwordless.replace('id="onlineCommunity" hidden','id="onlineCommunity"',1).replace("connect-src 'self';","connect-src 'self' https://api.github.com;",1)
# The authenticated target already owns the native RAM selection and preference
# APIs. Expose their real endpoints, without bypassing storage admission.
# Browser-only community fetching uses the same fixed public origin, explicit
# actions and omitted credentials as the isolated dashboard.
header=header.replace('Only default brew temperature has a writable controller API today.','Default brew temperature, steam temperature and brew delta have controller-owned apply paths. Durable changes wait for the controller-owned idle storage window.',1)
header=header.replace('<h3>Default brew temperature</h3>', '<h3>Default brew temperature</h3>',1)
thermal_markup='<fieldset id="thermalSettings" data-thermal-service="enabled" hidden><legend>Temperature offset and steam</legend><label for="brewOffset">Temperature offset (°C)</label><input id="brewOffset" type="number" min="0" max="15" step="0.5" disabled><small>Compensates for heat loss between boiler and group head.</small><label for="steamTarget">Steam temperature (°C)</label><input id="steamTarget" type="number" min="110" max="140" step="1" disabled><label><input id="brewDelta" type="checkbox" disabled> Brew delta compensation</label><button id="applyThermal" type="button" disabled>Apply when idle</button><p id="thermalStatus" role="status"></p></fieldset>'
header=header.replace('<section id="settingsPanel" hidden>','<section id="settingsPanel" hidden>'+thermal_markup,1)
passwordless=passwordless.replace('<section id="settingsPanel" hidden>','<section id="settingsPanel" hidden>'+thermal_markup,1)
header=header.replace('<section id="settingsPanel" hidden>','<section id="settingsPanel" hidden><fieldset id="brewingPrefs" data-brewing-service="enabled"><legend>Brewing preferences</legend><label for="startupRecipe">Startup profile</label><select id="startupRecipe" disabled></select><label><input id="basketPrefill" type="checkbox" disabled> Basket prefill</label><button id="readBrewing" type="button">Read / refresh</button><button id="applyBrewing" type="button" disabled>Apply when idle</button><p id="brewingStatus" role="status"></p></fieldset>',1)
header=header.replace('<form id="login">','<form id="login" data-local-http-auto="true" hidden>',1)
# Operational LAN access has no visible sign-in screen, even on connection failure.
header=header.replace('Sign in to view the machine.</p>','Connecting to dashboard…</p><button id="dashboardRetry" type="button" hidden>Reconnect dashboard</button>',1)
header=header.replace('id="onlineCommunity" hidden','id="onlineCommunity"',1).replace("connect-src 'self';","connect-src 'self' https://api.github.com;",1)
header=header.replace('data-select-service="disabled" hidden disabled','data-select-service="enabled" disabled',1)
header=header.replace('data-delivery-capture="disabled"','data-delivery-capture="enabled"',1)
header=header.replace('class="nativeCalCard legacyManualPump"','class="nativeCalCard legacyManualPump" hidden',1)
passwordless=passwordless.replace('class="nativeCalCard legacyManualPump"','class="nativeCalCard legacyManualPump" hidden',1)
header=header.replace('data-runtime-calibration="disabled"','data-runtime-calibration="enabled"',1)
header=header.replace('data-automated-calibration="disabled"','data-automated-calibration="operational"',1)
header=header.replace('<label>Return home<select id="deviceReturnHome">','<label>Automatic live shot timer<select id="deviceShotTimer"><option value="1">On</option><option value="0">Off</option></select></label><label>Return home<select id="deviceReturnHome">',1)
header=header.replace('data-stop-service="disabled"','data-stop-service="enabled"',1).replace('data-display-service="disabled"','data-display-service="enabled"',1)
header=header.replace('<h1>Gaggia | ESP32</h1>', '<h1>Gaggia | ESP32</h1><small id="machineClock"></small>',1)
header=header.replace('Provisioning, password changes and certificate management: not available.','Network discovery is available on the Network section in Control panel; initial provisioning and credential changes are not yet available.',1)
header=header.replace('Isolated test service only. Store a validated native draft','Store a validated native draft',1).replace('It is not selected for extraction.','Selection is a separate explicit action; only the physical brew switch starts extraction.',1)
header=header.replace('</nav>','<button id="network" aria-pressed="false">Network</button></nav>',1).replace('<section id="calibrationPanel" hidden>','<section id="networkPanel" data-scan-only="true" hidden><h2>Wi-Fi networks</h2><p>2.4 GHz networks only</p><p>Choose a network on the touchscreen. Save or forget when idle.</p><p id="wifiStatus" role="status">Read network status.</p><div class="actions"><button id="wifiRefresh" type="button">Refresh status</button><button id="wifiScan" type="button">Scan for networks</button></div><label for="wifiList">Discovered networks</label><select id="wifiList"><option value="">Scan to discover networks</option></select><div class="actions"><button id="wifiProtectedSave" type="button">Save verified network</button><button id="wifiProtectedForget" type="button">Forget network</button></div><h3>Machine name</h3><p>Discovery label only; the existing gaggia.local hostname and TLS identity stay unchanged.</p><label>Machine name<input id="machineName" maxlength="32" autocomplete="off" disabled></label><div class="actions"><button id="machineNameSave" type="button" disabled>Save name</button><button id="machineNameRead" type="button">Refresh name</button></div><p id="machineNameStatus" role="status"></p></section><section id="calibrationPanel" hidden>',1)
# Precompress at build time; no ESP32 compression work or RAM buffer. Keep
# identity representation for clients that do not advertise gzip.
usb_html=passwordless.split('R"GAGGIAHTML(',1)[1].split(')GAGGIAHTML"',1)[0].encode()
compressed=gzip.compress(usb_html,compresslevel=9,mtime=0)
assert gzip.decompress(compressed)==usb_html
# Normalize the gzip OS byte across Python/zlib versions.
compressed=compressed[:9]+b'\xff'+compressed[10:]
assert gzip.decompress(compressed)==usb_html
literal='\n'.join('"'+''.join(f'\\{b:03o}' for b in compressed[i:i+64])+'"' for i in range(0,len(compressed),64))
passwordless=passwordless.replace('inline constexpr char DashboardCsp[]=', 'inline constexpr char DashboardGzip[]=\n'+literal+';\ninline constexpr char DashboardCsp[]=',1)
print(f'USB dashboard: {len(usb_html)} identity bytes, {len(compressed)} gzip bytes.')
passwordless=passwordless.replace('inline constexpr char DashboardCsp[]=',
    'inline constexpr char DashboardIdentityTag[]='+json.dumps('"'+hashlib.sha256(usb_html).hexdigest()+'"')+';\n'+
    'inline constexpr char DashboardGzipTag[]='+json.dumps('"'+hashlib.sha256(compressed).hexdigest()+'"')+';\n'+
    'inline constexpr char DashboardCsp[]=',1)
# Operational firmware links only the compressed representation. Keep the
# identity text in the generated source for existing host/browser fixtures.
operational_html=header.split('R"GAGGIAHTML(',1)[1].split(')GAGGIAHTML"',1)[0].encode()
operational_gzip=gzip.compress(operational_html,compresslevel=9,mtime=0)
operational_gzip=operational_gzip[:9]+b'\xff'+operational_gzip[10:]
assert gzip.decompress(operational_gzip)==operational_html
literal='\n'.join('"'+''.join(f'\\{b:03o}' for b in operational_gzip[i:i+64])+'"' for i in range(0,len(operational_gzip),64))
header=header.replace('inline constexpr char DashboardHtml[]=', '#if !defined(GAGGIA_OPERATIONAL_GZIP)\ninline constexpr char DashboardHtml[]=',1)
header=header.replace('inline constexpr char DashboardCsp[]=', '#else\ninline constexpr char DashboardGzip[]=\n'+literal+';\n#endif\ninline constexpr char DashboardCsp[]=',1)
print(f'Operational dashboard: {len(operational_html)} identity bytes, {len(operational_gzip)} gzip bytes; {len(operational_html)-len(operational_gzip)} bytes saved.')
passwordless_path=here.parent/'target/PasswordlessDashboardAsset.h'  
if '--check' in sys.argv:
    assert path.read_text()==header and iso_path.read_text()==isolated and passwordless_path.read_text()==passwordless
else:
    path.write_text(header);iso_path.write_text(isolated);passwordless_path.write_text(passwordless)
print(f'Embedded dashboard {len(html.encode())} bytes; CSP hashes verified.')
