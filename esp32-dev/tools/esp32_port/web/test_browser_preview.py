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
        click('Toggle telemetry');expect(page.locator('#pressure')).to_have_text('\u2014',timeout=10000)
        click('Profile library');expect(page.locator('#catalogState')).to_contain_text('0 / 8 resident profiles',timeout=10000)
        click('New native profile');page.get_by_label('Profile name',exact=True).fill('Offline test');page.get_by_label('End target (bar)',exact=True).fill('9');page.get_by_label('Phase time (ms; -1 disables, 0 is immediate)',exact=True).fill('30000');click('Save draft');expect(page.locator('#catalogState')).to_contain_text('1 / 8 resident profiles',timeout=10000)
        click('Machine settings');expect(page.locator('#currentDefault')).to_contain_text('93.0',timeout=10000);page.locator('#brewDefault').fill('94.5');click('Apply when idle');expect(page.locator('#currentDefault')).to_contain_text('94.5',timeout=10000)
        click('Calibration');expect(page.locator('#wizardEntry')).to_be_hidden();click('Load calibration fixture');expect(page.locator('#wizardEntry')).to_be_visible(timeout=10000)
        click('Revoke demo session');expect(page.locator('#login')).to_be_visible(timeout=10000)
        assert not errors,errors
        assert not external,external
        browser.close()
print('PASS: standalone offline HTML, demo login rejection/admission, synthetic live readings and trace, stale telemetry, profile create, settings receipt, calibration form, session revocation, zero HTTP(S) requests.')
