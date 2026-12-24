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
    recipe={'format':'gaggia-native-v1','name':'Test factory profile','stop':[-1,-1,-1],'phases':[
        {'predictive':[True,False,False,False,0,0,0],'target':[-1,2,-1,4,0],'stop':[5000,-1,-1,-1,-1,-1,-1]},
        {'predictive':[True,True,False,False,0,0,0],'target':[-1,9,-1,3,2000],'stop':[25000,-1,-1,-1,-1,-1,-1]}]}

    def route(r):
        path=r.request.url.split('gaggia.test',1)[-1]
        if path=='/':r.fulfill(status=200,body=html,headers={'Content-Type':'text/html','Content-Security-Policy':csp})
        elif path=='/api/v1/login':held.append(r)
        elif path=='/api/v1/commissioning':r.fulfill(status=200,json={'interface_only':False})
        elif path=='/api/v1/catalog':r.fulfill(status=200,json={'generation':1})
        elif path=='/api/v1/catalog/1/0':r.fulfill(status=200,json={'generation':1,'offset':0,'total':1,'factory_count':1,'favorites':[0]*5,'entries':[{'id':2147483649,'revision':1,'name':recipe['name'],'phases':2}]})
        elif path=='/api/v1/profiles/1/2147483649/1':r.fulfill(status=200,json=recipe)
        else:r.fulfill(status=200,json={'schema':1,'fresh':False})
    page.route('http://gaggia.test/**',route)
    page.goto('http://gaggia.test/',wait_until='domcontentloaded')
    expect(page.locator('#monitor')).to_be_visible()
    expect(page.locator('#combinedChart')).to_be_visible()
    expect(page.locator('#login')).to_be_hidden()
    assert page.locator('#panel').evaluate('n=>n.inert')
    expect(page.locator('#controlPanel')).to_be_hidden()
    assert held
    held.pop().fulfill(status=201,json={'session':'a'*64,'csrf':'b'*64})
    expect(page.locator('#status')).to_contain_text('Connected')
    assert not page.locator('#panel').evaluate('n=>n.inert')
    assert page.locator('#live').get_attribute('aria-pressed')=='true'
    expect(page.locator('#logout')).to_be_hidden()
    expect(page.locator('#controlPanel')).to_be_visible()
    page.locator('#controlPanel').click()
    expect(page.locator('#settingsPanel')).to_be_visible()
    expect(page.locator('#calibration')).to_be_visible()
    expect(page.locator('#network')).to_be_visible()
    page.locator('#backDashboard').click()
    page.locator('#library').click()
    page.get_by_role('button',name='Customize copy',exact=True).click()
    graph=page.locator('.profileStudio svg')
    expect(graph).to_be_visible()
    expect(graph.locator('[data-stage-band]')).to_have_count(2)
    assert page.locator('#draftFields').evaluate('n=>n.firstElementChild.classList.contains("profileStudio")')
    graph.locator('[data-stage-band="1"]').focus()
    graph.locator('[data-stage-band="1"]').press('Enter')
    expect(page.locator('.profilePhase')).to_have_attribute('data-selected-phase','1')
    handle=graph.locator('[data-phase="1"][data-studio-handle="target"]')
    handle.focus();handle.press('ArrowDown')
    expect(page.get_by_label('End target (bar)',exact=True)).to_have_value('8.9')
    page.reload(wait_until='domcontentloaded')
    expect(page.locator('#monitor')).to_be_visible()
    assert held
    held.pop().fulfill(status=503,json={})
    expect(page.locator('#login')).to_be_hidden()
    expect(page.locator('#dashboardRetry')).to_be_visible()
    expect(page.locator('#monitor')).to_be_visible()
    assert page.locator('#panel').evaluate('n=>n.inert')
    expect(page.locator('#controlPanel')).to_be_hidden()
    page.locator('#dashboardRetry').click()
    expect(page.locator('#dashboardRetry')).to_be_hidden()
    assert held
    held.pop().fulfill(status=201,json={'session':'a'*64,'csrf':'b'*64})
    expect(page.locator('#controlPanel')).to_be_visible()
    expect(page.locator('#login')).to_be_hidden()
    assert not errors,errors
    browser.close()
print('PASS: LAN extraction dashboard visible before session; passwordless gear opens settings; factory profile chart supports phase selection and target editing; failure preserves inert graph and retry.')
