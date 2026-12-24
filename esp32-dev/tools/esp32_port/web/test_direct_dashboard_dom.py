#!/usr/bin/env python3
"""Operational dashboard on a mocked LAN origin; no device or actuator access."""
import json
import pathlib
import re
import shutil
from playwright.sync_api import sync_playwright, expect

asset=(pathlib.Path(__file__).resolve().parent.parent/'target/DashboardAsset.h').read_text()
html=asset.split('R"GAGGIAHTML(',1)[1].split(')GAGGIAHTML"',1)[0]
csp=re.search(r'inline constexpr char DashboardCsp\[\]="([^"]+)";',asset)[1]
with sync_playwright() as p:
    browser=p.chromium.launch(executable_path=shutil.which('chromium') or shutil.which('google-chrome'),args=['--no-sandbox'])
    page=browser.new_page(); errors=[]; page.on('pageerror',lambda error:errors.append(str(error)))
    held=[]
    def route(r):
        path=r.request.url.split('gaggia.test',1)[-1]
        if path=='/':r.fulfill(status=200,body=html,headers={'Content-Type':'text/html','Content-Security-Policy':csp})
        elif path=='/api/v1/login':held.append(r)
        elif path=='/api/v1/commissioning':r.fulfill(status=200,json={'interface_only':False})
        else:r.fulfill(status=200,json={'schema':1,'fresh':False})
    page.route('http://gaggia.test/**',route)
    page.goto('http://gaggia.test/',wait_until='domcontentloaded')
    expect(page.locator('#monitor')).to_be_visible()
    expect(page.locator('#combinedChart')).to_be_visible()
    expect(page.locator('#login')).to_be_hidden()
    assert page.locator('#panel').evaluate('n=>n.inert')
    assert held
    held.pop().fulfill(status=201,json={'session':'a'*64,'csrf':'b'*64})
    expect(page.locator('#status')).to_contain_text('Connected')
    assert not page.locator('#panel').evaluate('n=>n.inert')
    assert page.locator('#live').get_attribute('aria-pressed')=='true'
    page.reload(wait_until='domcontentloaded')
    expect(page.locator('#monitor')).to_be_visible()
    assert held
    held.pop().fulfill(status=503,json={})
    expect(page.locator('#login')).to_be_visible()
    expect(page.locator('#monitor')).to_be_visible()
    assert page.locator('#panel').evaluate('n=>n.inert')
    assert not errors,errors
    browser.close()
print('PASS: LAN extraction dashboard visible before session; successful automatic session unlocks controls; failure preserves inert graph and retry.')
