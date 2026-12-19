#!/usr/bin/env python3
"""Real Chromium offline preview smoke test; never connects to a device."""
import os
import pathlib
import shutil
import tempfile
from playwright.sync_api import sync_playwright, expect
from build_browser_preview import build

with tempfile.TemporaryDirectory() as directory:
    path = pathlib.Path(directory) / 'preview.html'
    path.write_text(build(), encoding='utf-8')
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
        def click(name): page.get_by_role('button',name=name,exact=True).click()
        page.locator('#password').fill('wrong');click('Sign in');expect(page.locator('#status')).to_contain_text('Sign-in failed')
        page.locator('#password').fill('demo');click('Sign in');expect(page.locator('#pressure')).to_have_text('8.8',timeout=10000)
        expect(page.locator('#shot')).to_contain_text('31 samples',timeout=10000)
        expect(page.locator('#combinedPanel')).to_be_visible()
        expect(page.locator('#charts')).to_be_hidden()
        expect(page.locator('#shotCursor')).to_have_attribute('max','30',timeout=15000)
        expect(page.locator('#traceValue3')).to_have_text('35.6 g')
        expect(page.locator('#traceValue4')).to_have_text('0.0 %')
        expect(page.locator('#traceSeries4')).not_to_be_checked()
        page.locator('#traceSeries4').check()
        page.locator('#traceSeries5').check()
        page.locator('#traceSeries1').uncheck()
        page.locator('#shotCursor').fill('5');expect(page.locator('#cursorInfo')).to_contain_text('Inspecting recorded sample · 5.0 s · phase 2')
        expect(page.locator('#traceValue0')).to_have_text('3.0 bar')
        expect(page.locator('#traceValue4')).to_have_text('65.0 %')
        page.locator('#shotCursor').fill('18');expect(page.locator('#cursorInfo')).to_contain_text('gap before sample')
        click('Follow latest');expect(page.locator('#cursorInfo')).to_contain_text('Latest recorded sample · 30.0 s')
        click('Separate graphs');expect(page.locator('#charts')).to_be_visible();expect(page.locator('#combinedPanel')).to_be_hidden()
        click('Combined');expect(page.locator('#combinedPanel')).to_be_visible();expect(page.locator('#traceSeries4')).to_be_checked()
        page.locator('#traceSeries1').check();page.locator('#traceSeries4').uncheck();page.locator('#traceSeries5').uncheck()
        page.set_viewport_size({'width':390,'height':844})
        assert page.locator('#combinedPanel').evaluate('(p) => p.scrollWidth <= p.clientWidth + 1')
        page.set_viewport_size({'width':1150,'height':1000})
        if os.environ.get('GAGGIA_OVERLAY_SCREENSHOT'):page.locator('#monitor').screenshot(path=os.environ['GAGGIA_OVERLAY_SCREENSHOT'])
        click('Toggle telemetry');expect(page.locator('#pressure')).to_have_text('\u2014',timeout=10000)
        click('Profile library');expect(page.locator('#catalogState')).to_contain_text('0 / 8 resident profiles',timeout=10000)
        click('New native profile');page.get_by_label('Profile name',exact=True).fill('Offline test');page.get_by_label('End target (bar)',exact=True).fill('9');page.get_by_label('Phase time (ms; -1 disables, 0 is immediate)',exact=True).fill('30000');click('Save draft');expect(page.locator('#catalogState')).to_contain_text('1 / 8 resident profiles',timeout=10000)
        click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('93.0',timeout=10000);page.locator('#brewDefault').fill('94.5');click('Apply when idle');expect(page.locator('#currentDefault')).to_contain_text('94.5',timeout=10000)
        expect(page.locator('#legacySettings [data-legacy]')).to_have_count(7)
        for removed in ('powerLineFrequency','pumpFlowAtZero','scalesF1','scalesF2','mainDivider','brewDivider','ledState','ledDisco','ledR','ledG','ledB','hpwr'):
            expect(page.locator('#legacy-'+removed)).to_have_count(0)
        expect(page.locator('#legacy-steamSetPoint')).to_be_enabled()
        count=page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')
        page.locator('#legacy-steamSetPoint').fill('166');click('Apply preview draft');expect(page.locator('#legacyDraftStatus')).to_contain_text('Invalid preview value')
        page.locator('#legacy-steamSetPoint').fill('150');page.locator('#legacy-warmupState').select_option('true');click('Apply preview draft');expect(page.locator('#legacyDraftStatus')).to_contain_text('browser memory only')
        page.locator('#legacy-steamSetPoint').fill('149');click('Discard preview edits');expect(page.locator('#legacy-steamSetPoint')).to_have_value('150')
        click('Restore preview defaults');expect(page.locator('#legacy-steamSetPoint')).to_have_value('155');expect(page.locator('#legacy-warmupState')).to_have_value('false')
        assert page.evaluate('fixture.calls.filter(x=>x.method!=="GET").length')==count
        click('Calibration');expect(page.locator('#wizardEntry')).to_be_hidden();click('Load calibration fixture');expect(page.locator('#wizardEntry')).to_be_visible(timeout=10000)
        click('Revoke demo session');expect(page.locator('#login')).to_be_visible(timeout=10000)
        expect(page.locator('#shotCursor')).to_be_disabled();expect(page.locator('#traceValue0')).to_have_text('—')
        assert not errors,errors
        assert not external,external
        browser.close()
print('PASS: standalone offline HTML, demo login rejection/admission, synthetic live readings and trace, stale telemetry, profile create, settings receipt, calibration form, session revocation, zero HTTP(S) requests.')
