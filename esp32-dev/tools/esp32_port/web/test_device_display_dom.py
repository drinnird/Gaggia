#!/usr/bin/env python3
"""Focused browser regression of shared device display preferences; fixture only."""
import shutil
from playwright.sync_api import sync_playwright, expect
from build_browser_preview import build
with sync_playwright() as p:
    b=p.chromium.launch(executable_path=shutil.which('chromium'),headless=True,args=['--no-sandbox','--disable-dev-shm-usage'])
    page=b.new_page(offline=True);page.set_default_timeout(12000);errors=[];external=[]
    page.on('pageerror',lambda e:errors.append(str(e)))
    page.on('request',lambda r:external.append(r.url) if r.url.startswith(('http:','https:')) else None)
    page.set_content(build())
    expect(page.locator('#machineClock')).to_have_text('')
    page.locator('#password').fill('demo');page.get_by_role('button',name='Sign in',exact=True).click()
    expect(page.locator('#machineClock')).to_contain_text('UTC')
    page.locator('#controlPanel').click();page.get_by_role('button',name='Machine settings',exact=True).click()
    page.locator('[data-settings-pane=display]').click()
    done=page.locator('#deviceDisplayDone');status=page.locator('#deviceDisplayStatus');expect(done).to_be_enabled()
    page.locator('#deviceZone').select_option('1');page.locator('#deviceHour12').select_option('0');page.locator('#deviceBrightness').fill('60');page.locator('#deviceSleep').fill('10');page.locator('#deviceFahrenheit').select_option('1');page.locator('#deviceReturnHome').select_option('1')
    page.wait_for_timeout(1700);assert page.evaluate('fixture.displayPrefs.revision')==0
    done.click();expect(done).to_be_enabled();expect(status).to_have_text('Saved display');expect(page.locator('#machineClock')).to_contain_text('America/Los_Angeles')
    assert page.evaluate('fixture.displayPrefs')==dict(revision=1,zone=1,hour12=0,brightness=60,sleep_minutes=10,fahrenheit=1,return_home=1,shot_timer=1)
    page.evaluate('fixture.displayPrefs.revision++');page.locator('#deviceBrightness').fill('50');done.click();expect(status).to_have_text('Not confirmed. Refresh display.');assert page.evaluate('fixture.displayPrefs.brightness')==60
    page.locator('#deviceDisplayRead').click();expect(page.locator('#deviceBrightness')).to_have_value('60');expect(done).to_be_enabled();page.locator('#deviceBrightness').fill('9');done.click();expect(status).to_have_text('Invalid display setting');assert page.evaluate('fixture.displayPrefs.brightness')==60
    page.get_by_role('button',name='Sign out',exact=True).click();expect(page.locator('#machineClock')).to_have_text('')
    assert not errors,errors;assert not external,external;b.close()
print('PASS: shared device display reads, six-field Done-only save, machine clock uses saved zone, stale write rejection, refresh, bounds, blank clock on signout, no network.')
