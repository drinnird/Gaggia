from pathlib import Path
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b=p.chromium.launch(executable_path='/usr/bin/chromium',args=['--no-sandbox'])
    page=b.new_page(viewport={'width':850,'height':900})
    errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
    page.set_content(Path(__file__).with_name('Nextion-320x240-preview.html').read_text())
    assert page.locator('#screen').bounding_box()['width']==320
    assert page.locator('#screen').bounding_box()['height']==240
    assert page.get_by_role('button',name='Weight',exact=True).get_attribute('aria-disabled')=='true'
    page.get_by_role('button',name='Time',exact=True).click();page.locator('#duration').fill('3')
    page.locator('#switch').click()
    for i in range(3):page.locator('#step').click()
    assert 'TIME STOP' in page.locator('#screen').text_content();assert page.locator('#home').is_disabled()
    page.locator('#switch').click();page.locator('#home').click()
    assert 'Start / stop using brew switch' in page.locator('#screen').text_content()
    page.get_by_role('button',name='Volume',exact=True).click();page.locator('#volume').fill('8');page.locator('#switch').click()
    for i in range(2):page.locator('#step').click()
    assert 'VOLUME STOP' in page.locator('#screen').text_content()
    page.locator('#reset').click();assert 'Start / stop using brew switch' in page.locator('#screen').text_content()
    page.locator('#switch').click()
    for i in range(31):page.locator('#step').click()
    assert '30s' in page.locator('#screen').text_content() and '60s' in page.locator('#screen').text_content()
    page.locator('#switch').click();assert 'STOPPED BY SWITCH' in page.locator('#screen').text_content()
    assert not errors,errors
    b.close()
print('Offline Chromium preview: 320x240 bounds, disabled weight, simulated manual/time/volume, switch reset, power cycle, 30-second graph paging passed; no physical operation.')
