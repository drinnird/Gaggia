#!/usr/bin/env python3
"""Real Chromium offline preview smoke test; never connects to a device."""
import os
import pathlib
import shutil
import tempfile
from playwright.sync_api import sync_playwright, expect
from build_browser_preview import build, HERE

with tempfile.TemporaryDirectory() as directory:
    path = pathlib.Path(directory) / 'preview.html'
    path.write_text(build(legacy_calibration=True), encoding='utf-8')
    with sync_playwright() as p:
        exe = os.environ.get('CHROMIUM_PATH') or shutil.which('chromium') or shutil.which('google-chrome')
        browser = p.chromium.launch(executable_path=exe, headless=True, args=['--no-sandbox','--disable-dev-shm-usage'])
        context = browser.new_context(offline=True)
        page = context.new_page()
        errors=[]; external=[]
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.on('request', lambda r: external.append(r.url) if r.url.startswith(('http:', 'https:')) else None)
        if os.environ.get('GAGGIA_PREVIEW_FILE') == '1': page.goto(path.as_uri())
        else: page.set_content(path.read_text(encoding='utf-8'))
        expect(page.get_by_role('heading',name='OFFLINE WEB INTERFACE TEST')).to_be_visible()
        def click(name):
            if name in ('New profile','Edit','Use profile','Export profile','Delete','Refresh','Import profile','Sync online profiles','Adaptive template'): page.locator('[data-profile-pane="library"]').click()
            elif name in ('Sync online profiles','Open online profile','Inspect factory source','Unload profile','Re-inspect source edits','Import profile','Adaptive template'): page.locator('[data-profile-pane="editor"]').click()
            elif name in ('Check availability','Load for next shot','Open RAM draft','Save loaded profile','Clear temporary profile'): page.locator('[data-profile-pane="editor"]').click()
            elif name in ('Discard draft','Save profile','Save as copy','Export profile draft','Open full phase editor'): page.locator('[data-profile-pane="editor"]').click()
            page.get_by_role('button',name=name,exact=True).click()
        page.locator('#password').fill('wrong');click('Sign in');expect(page.locator('#status')).to_contain_text('Sign-in failed')
        page.locator('#password').fill('demo');click('Sign in');expect(page.locator('#pressure')).to_have_text('8.8',timeout=10000)
        expect(page.locator('#machineClock')).to_contain_text('Network time',timeout=10000)
        expect(page.locator('#shot')).to_contain_text('31 samples',timeout=10000)
        expect(page.locator('#combinedPanel')).to_be_visible()
        expect(page.locator('#charts')).to_be_hidden()
        expect(page.locator('#shotCursor')).to_have_attribute('max','30',timeout=15000)
        expect(page.locator('#traceValue3')).to_have_text('35.6 g')
        expect(page.locator('#traceValue4')).to_have_text('0.0 %')
        expect(page.locator('#traceSeries4')).not_to_be_checked();expect(page.locator('#traceSeries6')).not_to_be_checked();expect(page.locator('#traceValue6')).to_have_text('1.0 0/1');page.locator('#traceSeries6').check()
        page.locator('#traceSeries4').check()
        page.locator('#traceSeries5').check()
        page.locator('#traceSeries1').uncheck()
        page.locator('#combinedChart').focus();page.locator('#combinedChart').press('End');[page.locator('#combinedChart').press('ArrowLeft') for _ in range(25)];expect(page.locator('#cursorInfo')).to_contain_text('Inspecting recorded sample · 5.0 s · phase 2')
        expect(page.locator('#traceValue0')).to_have_text('3.0 bar')
        expect(page.locator('#traceValue4')).to_have_text('65.0 %')
        [page.locator('#combinedChart').press('ArrowRight') for _ in range(13)];expect(page.locator('#cursorInfo')).to_contain_text('gap before sample')
        page.locator('#combinedChart').press('End');expect(page.locator('#cursorInfo')).to_contain_text('Latest recorded sample · 30.0 s')
        expect(page.locator('#shotTools')).to_be_hidden()
        page.locator('#shotToolsTab').click()
        click('Use as reference');expect(page.locator('#shotFileStatus')).to_contain_text('Dashed reference: synthetic shot 1')
        with page.expect_download() as j:
            click('Save shot JSON')
        with page.expect_download() as c:
            click('Export CSV')
        import json
        data=json.loads(j.value.path().read_text());assert data['source']=='synthetic' and len(data['points'])==31 and data['points'][0]['logical_heater_request']==1
        assert c.value.path().read_text().startswith('source,shot_id,ordinal,shot_state,')
        click('Clear reference');expect(page.locator('#shotFileStatus')).to_have_text('Reference cleared.')
        page.locator('#loadShotReference').set_input_files(j.value.path());expect(page.locator('#shotFileStatus')).to_contain_text('Dashed reference: synthetic shot 1')
        page.locator('#loadShotReference').set_input_files({'name':'bad.json','mimeType':'application/json','buffer':b'{}'});expect(page.locator('#shotFileStatus')).to_contain_text('Reference rejected:')
        click('Clear reference')

        page.locator('#live').click();click('Separate graphs');expect(page.locator('#charts')).to_be_visible();expect(page.locator('#combinedPanel')).to_be_hidden()
        expect(page.locator('#heaterChart')).to_be_visible();expect(page.locator('#pumpChart')).to_be_visible();expect(page.locator('#waterChart')).to_be_visible();expect(page.locator('#temperatureChart')).to_be_hidden()
        click('Combined');expect(page.locator('#combinedPanel')).to_be_visible();expect(page.locator('#traceSeries4')).to_be_checked()
        page.locator('#traceSeries1').check();page.locator('#traceSeries4').uncheck();page.locator('#traceSeries5').uncheck()
        page.set_viewport_size({'width':390,'height':844})
        assert page.locator('#combinedPanel').evaluate('(p) => p.scrollWidth <= p.clientWidth + 1')
        page.set_viewport_size({'width':1150,'height':1000})
        if os.environ.get('GAGGIA_OVERLAY_SCREENSHOT'):page.locator('#monitor').screenshot(path=os.environ['GAGGIA_OVERLAY_SCREENSHOT'])
        click('Toggle telemetry');expect(page.locator('#pressure')).to_have_text('\u2014',timeout=10000)
        click('Profiles');expect(page.locator('#catalogState')).to_contain_text('0 of 8 custom profiles saved',timeout=10000);expect(page.locator('#catalogDurability')).to_contain_text('RAM differs',timeout=10000)
        page.locator('[data-profile-pane="editor"]').click();page.locator('#communityFile').set_input_files(str(HERE.parent/'profile_security/factory_sources/londinium.json'));expect(page.locator('#communityStatus')).to_contain_text('Inspected londinium.json',timeout=15000);expect(page.locator('#communityReport')).to_contain_text('Preview only');click('Unload profile')
        click('New profile');page.get_by_label('Profile name',exact=True).fill('Offline test');page.get_by_label('End target (bar)',exact=True).fill('9');page.get_by_label('Phase duration (s)',exact=True).fill('30');click('Save profile');expect(page.locator('#catalogState')).to_contain_text('1 of 8 custom profiles saved',timeout=10000)
        page.locator('#controlPanel').click();click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('93.0',timeout=10000);page.locator('#brewDefault').fill('94.5');page.locator('#applySettings').click();expect(page.locator('#currentDefault')).to_contain_text('94.5',timeout=10000)
        expect(page.locator('#stopPrefsPanel')).to_be_visible();expect(page.locator('#stopPrefValue')).to_have_value('40',timeout=10000)
        page.locator('#stopPrefField').select_option('volume');page.locator('#stopPrefValue').fill('65');page.wait_for_timeout(1600);assert page.evaluate('fixture.stopPrefs.volume_ml')==60
        page.locator('#stopPrefDone').click();expect(page.locator('#stopPrefDone')).to_be_enabled(timeout=10000);expect(page.locator('#stopPrefStatus')).to_have_text('Saved targets',timeout=10000);expect(page.locator('#stopPrefValue')).to_have_value('65');assert page.evaluate('fixture.stopPrefs.volume_ml')==65
        page.evaluate('fixture.stopPrefs.revision++');page.locator('#stopPrefValue').fill('70');page.locator('#stopPrefDone').click();expect(page.locator('#stopPrefStatus')).to_have_text('Not confirmed. Refresh targets.',timeout=10000);assert page.evaluate('fixture.stopPrefs.volume_ml')==65
        page.locator('#stopPrefRead').click();expect(page.locator('#stopPrefValue')).to_have_value('65',timeout=10000)
        page.locator('[data-settings-pane=display]').click()
        expect(page.locator('#deviceDisplayPanel')).to_be_visible()
        expect(page.locator('#deviceDisplayDone')).to_be_enabled(timeout=10000)
        page.locator('#deviceZone').select_option('1');page.locator('#deviceHour12').select_option('0');page.locator('#deviceDisplayDone').click();expect(page.locator('#deviceDisplayStatus')).to_have_text('Saved display',timeout=10000);expect(page.locator('#machineClock')).to_contain_text('America/Los_Angeles',timeout=10000)
        expect(page.locator('#settingsPanel .settingsNav button')).to_have_count(3)
        expect(page.locator('#legacySettings')).to_be_hidden()
        expect(page.locator('#settingsPanel .systemDiagnostics')).to_be_visible()
        page.locator('#settingsPanel .systemDiagnostics summary').click()
        expect(page.locator('#runtimeStatus')).to_contain_text('Physical output authority: disabled')
        for removed in ('powerLineFrequency','pumpFlowAtZero','scalesF1','scalesF2','mainDivider','brewDivider','ledState','ledDisco','ledR','ledG','ledB','hpwr','warmupState'):
            expect(page.locator('#legacy-'+removed)).to_have_count(0)
        page.locator('[data-settings-pane=display]').click()
        page.locator('#webTheme').select_option('light');expect(page.locator('html')).to_have_attribute('data-theme','light');page.locator('#webTheme').select_option('auto');page.emulate_media(color_scheme='dark');expect(page.locator('html')).to_have_attribute('data-theme','dark');page.emulate_media(color_scheme='light');expect(page.locator('html')).to_have_attribute('data-theme','light');page.locator('#displayTemperatureUnit').select_option('F');expect(page.locator('#liveTempUnit')).to_contain_text('°F');expect(page.locator('#chartTempTitle')).to_contain_text('°F');expect(page.locator('#brewDefault')).to_have_value('202.1');page.locator('[data-settings-pane=graphs]').click();page.locator('#curveVisible4').check();expect(page.locator('#traceSeries4')).to_be_checked();
        page.locator('#phaseMarkers').uncheck();page.locator('#curveColor0').fill('#123456');click('Reset graph preferences');expect(page.locator('#phaseMarkers')).to_be_checked();expect(page.locator('#curveColor0')).to_have_value('#81d8a6')
        page.locator('#controlPanel').click();click('Calibration');expect(page.locator('#wizardEntry')).to_be_hidden();click('Load calibration fixture');expect(page.locator('#wizardEntry')).to_be_visible(timeout=10000);expect(page.locator('.calVerifyCard')).to_contain_text('30.0 mL')
        click('Revoke demo session');expect(page.locator('#login')).to_be_visible(timeout=10000)
        expect(page.locator('#shotCursor')).to_be_disabled();expect(page.locator('#traceValue0')).to_have_text('—')
        assert not errors,errors
        assert not external,external
        browser.close()
print('PASS: standalone offline HTML, demo login rejection/admission, synthetic live readings and trace, stale telemetry, profile create, settings receipt, calibration form, session revocation, CSV/JSON download, reference overlay/import and malformed reference rejection, zero HTTP(S) requests; graph preference controls and reset.')
