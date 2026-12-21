from pathlib import Path
from playwright.sync_api import sync_playwright,expect
import shutil,sys
with sync_playwright() as p:
    b=p.chromium.launch(executable_path=shutil.which('chromium') or shutil.which('google-chrome'),headless=True,args=['--no-sandbox','--disable-dev-shm-usage'])
    page=b.new_page(viewport={'width':1320,'height':900},offline=True);page.set_default_timeout(12000);errors=[];page.on('pageerror',lambda e:errors.append(str(e)));page.on('dialog',lambda d:d.accept());page.set_content(Path(sys.argv[1]).read_text());page.locator('#password').fill('demo');page.get_by_role('button',name='Sign in',exact=True).click();page.locator('#simProfiles').click();page.locator('#library').click();expect(page.locator('#recipes li.profileRecipe')).to_have_count(3,timeout=15000)
    page.locator('[data-profile-pane="editor"]').click();page.get_by_role('button',name='Adaptive template',exact=True).click();expect(page.locator('.profileStudio svg')).to_be_visible();expect(page.get_by_role('heading',name='Recipe settings',exact=True)).to_be_visible();assert page.get_by_text('4 · End the extraction',exact=True).count()==0;assert page.get_by_text('Advanced · Adaptive pressure / flow (preview only)',exact=True).count()==0
    card=page.locator('.profileEditorCard').first;expect(card.get_by_text('Stop conditions',exact=True)).to_be_visible();expect(card.get_by_label('Estimated weight (g)',exact=True)).to_have_value('36');card.get_by_label('Estimated weight (g)',exact=True).fill('38')
    def phase(i):
        page.locator(f'[data-stage-band="{i}"]').click(position={'x':12,'y':40});expect(page.locator('.profilePhase')).to_have_attribute('data-selected-phase',str(i))
    phase(1);expect(page.get_by_role('button',name='Customize adaptive template')).to_be_visible();page.get_by_role('button',name='Customize adaptive template').click();expect(page.get_by_role('button',name='Customize adaptive template')).to_have_count(0)
    phase(2);expect(page.get_by_role('button',name='Remove learning policy')).to_have_count(0);expect(page.get_by_label('Minimum learned flow (mL/s)',exact=True)).to_be_visible()
    phase(1);page.get_by_role('button',name='Remove learning policy').click();expect(page.get_by_label('Learning window (s)',exact=True)).to_have_count(0);expect(page.locator('[data-stage-band]')).to_have_count(3)
    page.get_by_label('Profile name',exact=True).fill('Conventional copy');page.locator('#saveProfile').click();expect(page.locator('#profileStatus')).to_contain_text('Not selected',timeout=15000);assert page.evaluate('fixture.records.at(-1).recipe.stop[1]')==38;assert page.evaluate('fixture.records.at(-1).recipe.phases.length')==3;assert page.evaluate('!Object.hasOwn(fixture.records.at(-1).recipe,"adaptive")');assert not errors,errors;b.close()
print('PASS: global stop in recipe settings, selected learning-phase controls, explicit template customization, remove metadata without losing phases, save exact 38g stop, no JS errors')
