#!/usr/bin/env python3
"""Real browser with intercepted synthetic Wi-Fi API. No RF or hardware test."""
import json, os, pathlib, re, shutil
from playwright.sync_api import sync_playwright, expect
HERE=pathlib.Path(__file__).resolve().parent
asset=(HERE.parent/'target/PasswordlessDashboardAsset.h').read_text()
html=asset.split('R"GAGGIAHTML(',1)[1].split(')GAGGIAHTML"',1)[0]
csp=re.search(r'DashboardCsp\[\]="([^"]+)"',asset).group(1)
with sync_playwright() as p:
    exe=os.environ.get('CHROMIUM_PATH') or shutil.which('chromium') or shutil.which('google-chrome')
    browser=p.chromium.launch(executable_path=exe,headless=True,args=['--no-sandbox','--disable-dev-shm-usage'])
    direct=os.environ.get('GAGGIA_WIFI_DIRECT')=='1'
    for scheme in (('http','https') if direct else ('offline',)):
        origin=scheme+'://gaggia.test'; ctx=browser.new_context(); page=ctx.new_page();errors=[];writes=[]
        page.on('pageerror',lambda e:errors.append(str(e)))
        page.on('dialog',lambda d:d.accept())
        def route(r):
            req=r.request; path=req.url.removeprefix(origin)
            assert req.url.startswith(origin+'/'), req.url
            if path=='/':return r.fulfill(status=200,body=html,headers={'Content-Type':'text/html; charset=utf-8','Content-Security-Policy':csp})
            if path=='/api/v1/login':return r.fulfill(status=201,json={'session':'1'*64,'csrf':'2'*64})
            assert req.headers.get('authorization')=='Bearer '+'1'*64
            if req.method=='POST':
                assert req.headers.get('origin')==origin and req.headers.get('x-csrf-token')=='2'*64
                writes.append((path,req.post_data,req.headers.get('content-type')))
                return r.fulfill(status=202,json={'accepted':True})
            if path=='/api/v1/clock':return r.fulfill(status=200,json={'state':'synced','utc_seconds':1797638400,'sync_age_seconds':0,'display_zone':0,'hour12':0,'shot_timer':1})
            if path=='/api/v1/wifi/status':return r.fulfill(status=200,json=({'mode':'station','ip':'192.168.1.120','remembered':True,'ssid_hex':'54657374204c414e','rssi':-42} if writes and writes[-1][0]=='/api/v1/wifi/connect' else {'mode':'ap','ip':'192.168.4.1','remembered':False,'ssid_hex':''}))
            if path=='/api/v1/wifi/scan':return r.fulfill(status=200,json={'scanning':False,'networks':[{'ssid_hex':'54657374204c414e','rssi':-42,'supported':True},{'ssid_hex':'4f70656e','rssi':-65,'supported':False}]})
            if path=='/api/v1/telemetry':return r.fulfill(status=200,json={'schema':1,'fresh':False})
            if path=='/api/v1/shot':return r.fulfill(status=200,json={'schema':1,'shot_id':'0','first_ordinal':'0','count':0})
            return r.fulfill(status=404,json={})
        if direct:
            page.route('**/*',route);page.goto(origin+'/')
        else:
            # Local policy blocks navigation; exercise the identical HTML and
            # browser controls with an in-memory API. No network is used.
            page.evaluate(r"""()=>{window.wifiWrites=[];window.fetch=async(path,opt={})=>{const result=(status,d)=>new Response(JSON.stringify(d),{status,headers:{'Content-Type':'application/json'}});if(path==='/api/v1/login')return result(201,{session:'1'.repeat(64),csrf:'2'.repeat(64)});if(opt.method==='POST'){if(opt.headers['X-CSRF-Token']!=='2'.repeat(64))throw Error('Missing CSRF');wifiWrites.push([path,opt.body??null,opt.headers['Content-Type']??null]);return result(202,{accepted:true})}if(path==='/api/v1/clock')return result(200,{state:'synced',utc_seconds:1797638400,sync_age_seconds:0,display_zone:0,hour12:0,shot_timer:1});if(path==='/api/v1/wifi/status')return result(200,wifiWrites.at(-1)?.[0]==='/api/v1/wifi/connect'?{mode:'station',ip:'192.168.1.120',remembered:true,ssid_hex:'54657374204c414e',rssi:-42}:{mode:'ap',ip:'192.168.4.1',remembered:false,ssid_hex:''});if(path==='/api/v1/wifi/scan')return result(200,{scanning:false,networks:[{ssid_hex:'54657374204c414e',rssi:-42,supported:true},{ssid_hex:'4f70656e',rssi:-65,supported:false}]});if(path==='/api/v1/telemetry')return result(200,{schema:1,fresh:false});if(path==='/api/v1/shot')return result(200,{schema:1,shot_id:'0',first_ordinal:'0',count:0});return result(404,{})}}""")
            page.set_content(html)
        expect(page.locator('#panel')).to_be_visible();expect(page.locator('#login')).to_be_hidden();expect(page.locator('#logout')).to_be_visible(timeout=10000);page.locator('#controlPanel').click();page.get_by_role('button',name='Network',exact=True).click()
        expect(page.locator('#wifiOverviewStatus')).to_have_text('Fallback AP',timeout=10000);expect(page.locator('#wifiOverviewIp')).to_have_text('192.168.4.1');expect(page.locator('#wifiScan')).to_be_hidden();page.locator('#wifiOpen').click();expect(page.locator('#wifiStatus')).to_contain_text('Fallback AP',timeout=10000)
        expect(page.locator('#machineClock')).to_contain_text('Network time',timeout=10000)
        page.get_by_role('button',name='Scan for networks').click();expect(page.locator('#wifiStatus')).to_contain_text('Scan complete',timeout=10000)
        expect(page.locator('#wifiList option').nth(2)).to_be_disabled()
        page.locator('.wifiRow').filter(has_text='Test LAN').click();expect(page.locator('#wifiSsid')).to_have_value('Test LAN')
        page.locator('#wifiPassword').fill('fixturepass');page.get_by_role('button',name='Connect',exact=True).click()
        expect(page.locator('#wifiStatus')).to_contain_text('Connection requested',timeout=10000)
        expect(page.locator('#wifiPassword')).to_have_value('')
        if not direct:writes=[tuple(x) for x in page.evaluate('wifiWrites')]
        assert writes[-1]==('/api/v1/wifi/connect','1 54657374204c414e 6669787475726570617373','application/octet-stream'),writes
        page.locator('.networkBack').click();expect(page.locator('#wifiOverviewStatus')).to_have_text('Connected');expect(page.locator('#wifiOverviewSsid')).to_have_text('Test LAN');expect(page.locator('#wifiOverviewIp')).to_have_text('192.168.1.120');expect(page.locator('#wifiOverviewSignal')).to_have_text('-42 dBm');page.locator('#wifiOpen').click();page.get_by_role('button',name='Forget saved network').click();expect(page.locator('#wifiStatus')).to_contain_text('Forget requested',timeout=10000)
        if not direct:writes=[tuple(x) for x in page.evaluate('wifiWrites')]
        assert writes[-1][0]=='/api/v1/wifi/forget';assert not errors,errors
        ctx.close()
    browser.close()
print('PASS: '+('HTTP and HTTPS intercepted origins' if direct else 'offline browser with mocked API')+'; embedded network menu, scan/status/connect/forget, password field clearing and CSRF headers. Mock radio only.')
