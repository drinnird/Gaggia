#!/usr/bin/env python3
"""Semantic audit of an Editor-saved v0x21 HMI against the immutable R1 contract.

Unlike the generator's byte-for-byte self-test, this accepts normal Editor
repacking, resource file renumbering, and PNG re-encoding (not changed pixels).
Unknown format, geometry, event, or resource differences fail closed.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import struct
from PIL import Image
from generate_hmi import (PACKAGE, SPEC, MODEL, SERIES, DIRECTION, PICS, TYPES,
                          PAGE_COUNT, FONT_COUNT, COMPONENT_COUNT, EDGE_COUNT, PROGRAM, unpack, parse_page, block_crc, get32, check, picture_records)


def number(a,k):
    check(k in a and 0<len(a[k])<=4,f'missing/invalid numeric field {k}')
    return int.from_bytes(a[k],'little')


def text(a,k):
    check(k in a,f'missing text field {k}')
    return a[k].rstrip(b'\0').decode('ascii')


def norm(lines):
    return [x.strip() for x in lines if x.strip() and not x.strip().startswith('//')]


def same_events(actual, expected, where):
    check({k:norm(v) for k,v in actual.items() if norm(v)} ==
          {k:norm(v) for k,v in expected.items() if norm(v)}, f'{where}: event scripts differ')


def png_pixels(raw):
    start=get32(raw,8);size=get32(raw,16)
    check(start>=24 and start+size==len(raw),'picture record bounds')
    return Image.open(io.BytesIO(raw[start:])).convert('RGB')


def audit(path, report, fonts_out=None, reviewed=None):
    raw=path.read_bytes();entries=unpack(raw);main=entries['main.HMI']
    check(len(main)>=96 and get32(main)==block_crc(main,'main'),'main header checksum')
    check(main[10]==0x21 and main[11]==SERIES and main[12]==DIRECTION,'device series/direction mismatch')
    check(get32(main,16)==MODEL,'model CRC differs from the RC10 Discovery reference')
    check(get32(main,20)==0,'unexpected password-protected project')
    check(get32(main,32)==0 and not any(main[37:40]),'unexpected memory-file-system/download configuration')
    check(get32(main,24)==96 and (len(main)-96)%16==0,'unsupported main reference layout')
    refs={k:[] for k in ('pa','i','zi')}
    for i in range(96,len(main),16):
        kind=main[i:i+8].split(b'\0')[0].decode();name=main[i+8:i+16].split(b'\0')[0].decode()
        check(kind in refs and name in entries,'unsupported or missing resource reference');refs[kind].append(name)
    check(sum(map(len,refs.values()))==get32(main,28),'reference count mismatch')
    check([len(refs[k]) for k in ('pa','i','zi')]==[PAGE_COUNT,len(PICS),FONT_COUNT],'page/picture/font count mismatch')
    for names in refs.values():check(len(set(names))==len(names),'duplicate resource reference')
    if reviewed:
        rev=json.loads(reviewed.read_text())
        check(rev['device']=='NX3224F028 Discovery' and rev['size']==[320,240],'review device mismatch')
        check(rev['hmi_sha256']==hashlib.sha256(raw).hexdigest(),'review hash mismatch')
        check(re.fullmatch(r'NX3224F028(?:[_-][A-Za-z0-9_-]+)?',rev.get('model_suffix','')) is not None,'invalid exact model review')
        check(re.fullmatch(r'\d+\.\d+(?:\.\d+)?',rev.get('editor_version','')) is not None,'invalid Editor version review')
    expected_pages={p['page_id']:p for p in SPEC['pages']}
    mapped_pics={}
    def picture_matches(idx,expected):
        check(0<=idx<len(refs['i']),'invalid picture index')
        if idx in mapped_pics:check(mapped_pics[idx]==expected,'picture index aliased to wrong resource');return
        record_name=refs['i'][idx];source_name=record_name+'s'
        check(source_name in entries,'picture original missing')
        actual=png_pixels(entries[source_name]);want=Image.open(PACKAGE/expected).convert('RGB')
        check(actual.size==want.size and actual.tobytes()==want.tobytes(),f'picture content differs: {expected}')
        # Ensure the compiler-facing RGB565 resource agrees with the source PNG.
        # Unknown future resource encodings must be reviewed before allowing export.
        want_raw,_,_=picture_records(PACKAGE/expected)
        got_raw=entries[record_name]
        check(get32(got_raw,8)==24 and get32(got_raw,16)==len(got_raw)-24 and got_raw[12:16]==want_raw[12:16] and got_raw[24:]==want_raw[24:],f'compiler-facing RGB565 data differs or unsupported picture encoding: {expected}')
        mapped_pics[idx]=expected
    total=0;paired=0
    for pid,name in enumerate(refs['pa']):
        p=expected_pages.get(pid);title=p['page_name'] if p else f'pad{pid:02d}'
        blob=entries[name];parts=parse_page(blob);a,e=parts[0];loc=f'page {pid}/{title}'
        check(blob[24:40].split(b'\0')[0].decode()==title and text(a,'objname')==title,loc+': name differs')
        check(number(a,'type')==121 and number(a,'id')==0 and number(a,'sendkey')==0,loc+': page type or touch differs')
        check([number(a,k) for k in ('x','y','w','h')]==[0,0,320,240],loc+': page geometry differs')
        if not p:
            check(len(parts)==1 and number(a,'sta')==1 and number(a,'bco')==0,loc+': reserved page is not blank')
            same_events(e,{},loc);continue
        check(number(a,'sta')==2,loc+': background mode differs');picture_matches(number(a,'pic'),p['background'])
        same_events(e,{'loadend':(PACKAGE/p['postinitialize_file']).read_text().splitlines()},loc)
        check(len(parts)==len(p['components'])+1,loc+': component count differs')
        for (a,e),c in zip(parts[1:],p['components']):
            kind=c['kind'];loc=f"page {pid}/{title}/{c['id']}:{c['objname']}";total+=1
            check((number(a,'id'),text(a,'objname'),number(a,'type'))==(c['id'],c['objname'],TYPES[kind]),loc+': identity differs')
            check(number(a,'vscope')==int(c['vscope']=='global'),loc+': scope differs')
            if c['rect']:
                check([number(a,k) for k in ('x','y','w','h')]==c['rect'],loc+': geometry differs')
                x,y,w,h=c['rect'];check([number(a,k) for k in ('endx','endy')]==[x+w-1,y+h-1],loc+': end coordinate differs')
                edges=number(a,'sendkey');check(edges==(3 if c['send_id_press'] and c['send_id_release'] else 0),loc+': touch flags differ');paired+=edges==3
            for k in ('font','bco','pco','bco2','pco2','xcen','ycen','wid','hig','minval','maxval','val','tim','en'):
                if k in c:check(number(a,k)==c[k],loc+f': {k} differs')
            if c.get('txt_maxl') is not None:check(number(a,'txt_maxl')>=c['txt_maxl'],loc+': text capacity differs')
            if 'txt' in c:check(text(a,'txt')==c['txt'],loc+': initial text differs')
            if 'word_wrap' in c:check(number(a,'isbr')==int(c['word_wrap']),loc+': wrapping differs')
            if kind in ('button','text'):
                check(number(a,'sta')==(2 if c.get('normal_picture') else 1) and number(a,'style')==0,loc+': fill/style differs')
            if c.get('normal_picture'):
                picture_matches(number(a,'pic'),c['normal_picture']);picture_matches(number(a,'pic2'),c['pressed_picture'])
            if kind=='slider':
                check(number(a,'mode')==0 and number(a,'sta')==1 and number(a,'psta')==0 and number(a,'bco1')==c['pco'],loc+': slider mode/colors differ')
            if kind=='variable':
                isstr=c['value_type']=='string';check(number(a,'sta')==int(isstr),loc+': variable kind differs')
                check((text(a,'txt') if isstr else number(a,'val'))==c['initial'],loc+': variable initial differs')
            expected={}
            for event,field in [('up','release_event_file'),('timer','timer_event_file')]:
                if c.get(field):expected[event]=(PACKAGE/'events'/f'{pid:02d}_{title}'/c[field]).read_text().splitlines()
            same_events(e,expected,loc)
    check(total==COMPONENT_COUNT and paired==EDGE_COUNT and set(mapped_pics.values())==set(PICS),'component/resource audit totals')
    program=entries['Program.s'].decode('ascii').splitlines()
    check([re.sub(r'\s+','',s) for s in norm(program)]==[re.sub(r'\s+','',s) for s in norm(PROGRAM.decode().splitlines())],'unexpected boot program')
    font_info=[]
    if fonts_out:fonts_out.mkdir(parents=True,exist_ok=True)
    for i,name in enumerate(refs['zi']):
        f=entries[name];height=SPEC['fonts'][str(i)];check(len(f)>=44 and f[:3]==b'\x04\xff\x00' and f[7]==height and f[16] in (5,6),'font header/height differs')
        start=44+f[17];count=get32(f,12);check(start+count*10<=len(f),'font map bounds')
        codes=set()
        for j in range(count):
            pos=start+j*10;code=struct.unpack_from('<H',f,pos)[0];offset=int.from_bytes(f[pos+5:pos+8],'little')*(8 if f[33]&1 else 1);size=struct.unpack_from('<H',f,pos+8)[0]
            check(offset>=count*10 and start+offset+size<=len(f) and size>0,'font glyph bounds');codes.add(code)
        check(set(range(32,127))<=codes,'font ASCII coverage incomplete')
        if fonts_out:(fonts_out/f'{i}.zi').write_bytes(f)
        font_info.append({'id':i,'height':height,'sha256':hashlib.sha256(f).hexdigest(),'glyph_count':count})
    result={'sha256':hashlib.sha256(raw).hexdigest(),'series_mark':main[11],'direction_raw':main[12],'model_crc_hex':main[16:20].hex(), 'header_editor_version':f'{main[8]}.{main[9]}.{main[36]}','pages':PAGE_COUNT,'native_pages':len(SPEC['pages']),'components':total,'paired_controls':paired,'pictures':len(mapped_pics),'fonts':font_info,'status':'structural/semantic pass only; not physical validation'}
    report.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2));return result


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('hmi',type=Path);p.add_argument('--report',type=Path,required=True);p.add_argument('--fonts-out',type=Path);p.add_argument('--review',type=Path);a=p.parse_args();audit(a.hmi,a.report,a.fonts_out,a.review)
