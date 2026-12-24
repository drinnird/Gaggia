#!/usr/bin/env python3
"""Offline Chromium test of the new isolated preference UI. No radio/device."""
import shutil
from playwright.sync_api import sync_playwright, expect
from build_browser_preview import build
with sync_playwright() as p:
    b=p.chromium.launch(executable_path=shutil.which('chromium'),headless=True,args=['--no-sandbox','--disable-dev-shm-usage'])
    page=b.new_page(offline=True);page.set_default_timeout(5000);errors=[];external=[]
    page.on('pageerror',lambda e:errors.append(str(e)))
    page.on('request',lambda r:external.append(r.url) if r.url.startswith(('http:','https:')) else None)
    page.set_content(build())
    expect(page.locator('#machineClock')).to_have_text('')
    page.locator('#password').fill('demo');page.get_by_role('button',name='Sign in',exact=True).click()
    expect(page.locator('#machineClock')).to_contain_text('Network time',timeout=10000)
    page.locator('#controlPanel').click();page.get_by_role('button',name='Machine settings',exact=True).click()
    field=page.locator('#stopPrefField');value=page.locator('#stopPrefValue');done=page.locator('#stopPrefDone');status=page.locator('#stopPrefStatus')
    expect(value).to_have_value('40',timeout=10000);field.select_option('volume');value.fill('65');page.wait_for_timeout(1600);assert page.evaluate('fixture.stopPrefs.volume_ml')==60
    done.click();expect(done).to_be_enabled(timeout=10000);expect(status).to_have_text('Saved targets');assert page.evaluate('fixture.stopPrefs.volume_ml')==65
    page.evaluate('fixture.stopPrefs.revision++');value.fill('70');done.click();expect(status).to_have_text('Not confirmed. Refresh targets.',timeout=10000);assert page.evaluate('fixture.stopPrefs.volume_ml')==65
    page.locator('#stopPrefRead').click();expect(value).to_have_value('65',timeout=10000)
    field.select_option('time');value.fill('121');done.click();expect(status).to_have_text('Invalid target');assert page.evaluate('fixture.stopPrefs.seconds')==30
    page.get_by_role('button',name='Sign out',exact=True).click();expect(page.locator('#machineClock')).to_have_text('',timeout=10000)
    assert not errors,errors;assert not external,external;b.close()
print('PASS: blank initial and signed-out clock, authenticated target read, Done-only write, conflict rejection, explicit refresh, invalid target rejection, no network or browser errors.')
