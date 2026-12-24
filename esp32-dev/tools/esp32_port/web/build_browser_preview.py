#!/usr/bin/env python3
"""Build standalone browser-only preview from exact embedded UI and DOM fixture.
No device network, no firmware, no persistent data. Standard library only.
"""
import argparse
import ast
import base64
import hashlib
import pathlib
import re

HERE = pathlib.Path(__file__).resolve().parent

def build(legacy_calibration=False):
    asset = (HERE.parent / 'target/DashboardAsset.h').read_text()
    html = asset.split('R"GAGGIAHTML(', 1)[1].split(')GAGGIAHTML"', 1)[0]
    # Explicitly select the historical synthetic calibration fixture.
    # Legacy fixture remains available to exercise the historical measurement protocol in regression tests.
    if legacy_calibration:
        html = html.replace('class="nativeCalCard legacyManualPump" hidden','class="nativeCalCard legacyManualPump" open',1).replace('data-delivery-capture="enabled"','data-delivery-capture="disabled"',1).replace('data-runtime-calibration="enabled"','data-runtime-calibration="disabled"',1)
    # Offline demo cannot fetch a public catalog or provision a network.
    html = html.replace('Sync online profiles','Sync demo online profiles',1)
    html = html.replace('<button id="network" aria-pressed="false">','<button id="network" aria-pressed="false" hidden>',1)
    csp = re.search(r'inline constexpr char DashboardCsp\[\]="([^"]+)";', asset)[1]
    tree = ast.parse((HERE / 'test_profile_dom.py').read_text())
    mock = next(ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'MOCK' for t in n.targets))
    # Keep the existing automated fixture unchanged; remove its test-only timer and confirm overrides.
    mock = mock.replace('window.setTimeout=(fn,ms,...args)=>timer(fn,ms===1000?30:ms,...args);', '').replace('window.confirm=()=>true;', '')
    script = '(' + mock + ')();\n' + (HERE / 'browser_preview.js').read_text()
    assert '</script' not in script.lower()
    digest = base64.b64encode(hashlib.sha256(script.encode()).digest()).decode()
    csp = csp.replace("; frame-ancestors 'none'", '').replace("connect-src 'self'", "connect-src 'none'").replace("; style-src", " 'sha256-" + digest + "'; style-src", 1)
    html = html.replace('<head>', '<head><meta http-equiv="Content-Security-Policy" content="'+csp+'">', 1)
    banner = '''<aside data-shot-source="synthetic" aria-label="Offline simulator"><h2>OFFLINE WEB INTERFACE TEST</h2><p><strong>Simulation only</strong> No ESP32 or machine connection. All readings, online recipes, authentication, storage and controller replies are synthetic. Use demo as the password; never enter real credentials. Refresh the file to reset all test data.</p><fieldset><legend>Test scenarios (not machine controls)</legend><div class="actions"><button id="simFresh" type="button">Toggle telemetry</button><button id="simBusy" type="button">Toggle busy / idle</button><button id="simOffline" type="button">Toggle connection failure</button><button id="simConflict" type="button">Simulate catalog change</button><button id="simLost" type="button">Lose next create reply</button><button id="simCal" type="button">Load calibration fixture</button><button id="simCalRestart" type="button">Simulate calibration restart</button><small>Calibration demo references: pressure 0, 5, 10; temperature 25, 60, 95; pump 5, 8, 11, 6, 9, 12 (synthetic only).</small><button id="simProfiles" type="button">Load example profiles</button><button id="simRevoke" type="button">Revoke demo session</button></div><p id="simStatus" role="status"></p></fieldset></aside>'''
    html = html.replace('data-stop-service="disabled"','data-stop-service="enabled"',1)
    html=html.replace('data-display-service="disabled"','data-display-service="enabled"',1)
    # Reuse the embedded clock instead of creating a duplicate DOM ID.
    if 'id="machineClock"' not in html:
        html = html.replace('<h1>Gaggia | ESP32</h1>', '<h1>Gaggia | ESP32</h1><small id="machineClock"></small>', 1)
    assert html.count('id="machineClock"') == 1
    html = html.replace('<small id="machineClock">', '<small>Simulated device clock (demo only)</small><br><small id="machineClock">', 1)
    html = html.replace('<main>', '<main>'+banner, 1).replace('<title>Gaggia | Local control panel</title>', '<title>Gaggia | OFFLINE web interface test</title>', 1)
    # Run fixture before the unmodified production script captures fetch.
    html = html.replace('<script>', '<script>'+script+'</script><script>', 1)
    return html

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out', type=pathlib.Path, required=True)
    a = p.parse_args()
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(build(), encoding='utf-8')
    print('Standalone offline preview:', a.out)
