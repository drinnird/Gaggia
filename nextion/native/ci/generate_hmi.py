#!/usr/bin/env python3
"""Experimental HMI v0x21 serializer; no TFT compiler or physical I/O.

New source from the RC10 matrix only. The on-disk format is independently
implemented from public interoperability notes and read-only observations of
handoff reference files. No old page, script, font, or image is copied.
The Editor must accept, save, and compile the result before it can be used.
"""
import argparse
import hashlib
import io
import json
import math
from pathlib import Path
import struct
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = ROOT / 'editor_package'
SPEC = json.loads((PACKAGE / 'editor-implementation.json').read_text())
DATA_START = 0x700000
MODEL = 0x5b49c1bc  # observed at 0x2e in the legacy Discovery TFT; not a model-selection proof
SERIES = 100
DIRECTION = 1  # raw HMI direction matching the reference landscape, clockwise image storage
VERSION = (1, 65, 1)  # recognized legacy v0x21 layout, not a claimed installed Editor version
PROGRAM = b'int sys0=0,sys1=0,sys2=0\r\nbaud=115200\r\nbkcmd=2\r\npage 20\r\n'
TYPES = {'page':121, 'button':98, 'text':116, 'slider':1, 'variable':52, 'timer':51}
PAGE_EVENTS = ('load','loadend','down','up','unload')
PICS = list(dict.fromkeys([p['background'] for p in SPEC['pages']] + [c[k] for p in SPEC['pages'] for c in p['components'] for k in ('normal_picture','pressed_picture') if c.get(k)]))
PAGE_COUNT=max(p['page_id'] for p in SPEC['pages'])+1
COMPONENT_COUNT=sum(len(p['components']) for p in SPEC['pages'])
EDGE_COUNT=sum(bool(c['send_id_press']) for p in SPEC['pages'] for c in p['components'])
FONT_COUNT=len(SPEC['fonts'])
PIC_ID = {name:i for i,name in enumerate(PICS)}


def check(ok, msg):
    if not ok:
        raise ValueError(msg)


def u32(n): return struct.pack('<I', n)
def get32(b, p=0): return struct.unpack_from('<I', b, p)[0]
def fixed(s, width):
    b = s.encode('ascii') if isinstance(s, str) else s
    check(len(b) <= width, f'field too long: {s!r}')
    return b.ljust(width, b'\0')


def make_table():
    out=[]
    for i in range(256):
        r=i<<24
        for _ in range(8):
            r=((r<<1) ^ (0x04c11db7 if r & 0x80000000 else 0)) & 0xffffffff
        out.append(r)
    return out

TABLE=make_table()


def crc(data, seed=0xffffffff):
    r=seed
    for b in data:
        r ^= b
        for _ in range(4):
            r=((r<<8)&0xffffffff)^TABLE[r>>24]
    return r


def block_crc(b, kind):
    spans={'page':((4,8),(12,16),(20,21),(21,22)),
           'main':((16,20),(4,8),(10,11),(14,15))}[kind]
    r=crc(b[4:])
    for a,z in spans: r=crc(b[a:z],r)
    return r


def stamp(b, kind):
    return u32(block_crc(b,kind))+b[4:]


def record(data):
    return u32(len(data))+data


def attrs_for(kind, name, cid, rect=None):
    # Values are explicit (value,width); text fields are ASCII, not C strings.
    a={'type':(TYPES[kind],1),'id':(cid,1),'objname':(name,None),'vscope':(0,1)}
    if kind in ('page','button','text','slider'):
        x,y,w,h=rect
        a.update(drag=(0,1),sendkey=(0,1),aph=(127,1),movex=(0,2),movey=(0,2),
                 x=(x,2),y=(y,2),w=(w,2),h=(h,2),endx=(x+w-1,2),endy=(y+h-1,2),
                 effect=(0,1),first=(0,1),time=(300,2))
    a.update(lockobj=(0,1),groupid0=(0,4),groupid1=(0,4))
    if kind=='page':
        a.update(up=(255,1),down=(255,1),left=(255,1),right=(255,1),sta=(1,1),bco=(0,2),pic=(65535,2))
    elif kind in ('button','text'):
        a.update(sta=(1,1),style=(0,1))
        if kind=='text': a['key']=(255,1)
        a.update(borderc=(0,2),borderw=(1,1),font=(0,1))
        if kind=='button':
            a.update(pic=(65535,2),picc=(65535,2),bco=(0,2),pic2=(65535,2),picc2=(65535,2),bco2=(0,2),pco=(65535,2),pco2=(65535,2),xcen=(1,1),ycen=(1,1),val=(0,1))
        else:
            a.update(bco=(0,2),picc=(65535,2),pic=(65535,2),pco=(65535,2),xcen=(1,1),ycen=(1,1),pw=(0,1))
        a.update(txt=('',None),txt_maxl=(40,2),isbr=(0,1),spax=(0,1),spay=(0,1))
    elif kind=='slider':
        a.update(mode=(0,1),sta=(1,1),psta=(0,1),wid=(14,1),hig=(25,1),dis=(100,1),pic=(65535,2),picc=(65535,2),bco=(0,2),pic1=(65535,2),picc1=(65535,2),bco1=(0,2),pic2=(65535,2),pco=(65535,2),val=(1,2),maxval=(120,2),minval=(1,2),ch=(25,1))
    elif kind=='variable':
        a.update(sta=(0,1),txt=('',None),txt_maxl=(4,2),val=(0,4))
    elif kind=='timer':
        a.update(tim=(100,2),en=(1,1))
    return a


def encode_component(a, events):
    # Event slot order is the order used by the v0x21 Editor schema.
    buf=record(f'att-{len(a)}'.encode())
    for k,(v,n) in a.items():
        val=v.encode('ascii') if n is None else int(v).to_bytes(n,'little')
        buf+=record(fixed(k,16)+val)
    for key,lines in events.items():
        buf+=record(f'codes{key}-{len(lines)}'.encode())
        for line in lines: buf+=record(line.encode('ascii'))
    return buf+u32(0)


def read_lines(p):
    return [x for x in p.read_text().splitlines() if x.strip()]


def make_components(pid, spec):
    name=spec['page_name'] if spec else f'pad{pid:02d}'
    a=attrs_for('page',name,0,(0,0,320,240))
    ev={k:[] for k in PAGE_EVENTS}
    if spec:
        a.update(sta=(2,1),pic=(PIC_ID[spec['background']],2))
        # Page background: 0=none, 1=solid, 2=image.
        ev['loadend']=read_lines(PACKAGE/spec['postinitialize_file'])
    yield a,ev
    if not spec: return
    for c in spec['components']:
        kind=c['kind']; a=attrs_for(kind,c['objname'],c['id'],c['rect'])
        def put(k,v):
            check(k in a,f'{kind}: unknown attribute {k}')
            a[k]=(v,a[k][1])
        put('vscope',int(c['vscope']=='global'))
        if 'sendkey' in a:
            check(c['send_id_press']==c['send_id_release'],'RC10 uses paired edges only')
            put('sendkey',3 if c['send_id_press'] else 0)
        for k in ('bco','pco','bco2','pco2','xcen','ycen','font','txt','txt_maxl','minval','maxval','val','wid','hig','tim','en'):
            if c.get(k) is not None: put(k,c[k])
        if 'word_wrap' in c: put('isbr',int(c['word_wrap']))
        if c.get('normal_picture'):
            put('sta',2); put('pic',PIC_ID[c['normal_picture']]); put('pic2',PIC_ID[c['pressed_picture']])
        if kind=='slider':
            put('bco1',c['pco']); put('mode',0); put('sta',1); put('psta',0)
        if kind=='variable':
            if c['value_type']=='numeric': put('val',c['initial'])
            else: put('sta',1); put('txt',c['initial'])
        events={k:[] for k in (('timer',) if kind=='timer' else ('down','up','slide') if kind=='slider' else ('down','up') if kind in ('button','text') else ())}
        for event,field in [('up','release_event_file'),('timer','timer_event_file')]:
            if c.get(field): events[event]=read_lines(PACKAGE/'events'/f'{pid:02d}_{name}'/c[field])
        yield a,events


def make_page(pid, spec):
    name=spec['page_name'] if spec else f'pad{pid:02d}'
    cs=[encode_component(a,e) for a,e in make_components(pid,spec)]
    table=b''; off=12*len(cs)
    for c in cs:
        table+=struct.pack('<III',off,len(c),0); off+=len(c)
    h=bytearray(56)
    struct.pack_into('<III',h,4,56+off,56,len(cs))
    h[21:24]=bytes([0x4f,0x21,0]);h[24:40]=fixed(name,16);h[40:43]=bytes(VERSION)
    return stamp(bytes(h)+table+b''.join(cs),'page')


def png_record(im, original=None):
    w,h=im.size
    if original is None:
        f=io.BytesIO(); im.save(f,format='PNG'); original=f.getvalue()
    return bytes.fromhex('0a64010100000000')+struct.pack('<IHHI',27,w,h,len(original))+u32(0)+b'png'+original


def picture_records(path):
    original=path.read_bytes()
    im=Image.open(io.BytesIO(original)).convert('RGB')
    w,h=im.size
    rotated=im.transpose(Image.Transpose.ROTATE_270)
    px=bytearray()
    for r,g,b in rotated.getdata():
        px+=struct.pack('<H',((r>>3)<<11)|((g>>2)<<5)|(b>>3))
    raw=bytes.fromhex('0b64010000000000')+struct.pack('<IHHI',24,w,h,len(px))+u32(0)+px
    thumb=im.copy();thumb.thumbnail((108,108),Image.Resampling.LANCZOS)
    return raw,png_record(im,original),png_record(thumb)


def encode_glyph(im):
    # v6 AA run coding; mode 00, followed by pure runs; mode 11 packs 2 alpha samples.
    # Native landscape stores glyphs clockwise, just as the picture resources.
    values=[min(7,(v*7+127)//255) for v in im.transpose(Image.Transpose.ROTATE_270).getdata()]
    out=bytearray([3]);i=0
    while i<len(values):
        v=values[i]
        if v in (0,7):
            n=1
            while n<31 and i+n<len(values) and values[i+n]==v:n+=1
            out.append((0x20 if v else 0)|n);i+=n
        elif i+1<len(values):
            out.append(0xc0 | (v<<3) | values[i+1]);i+=2
        else:
            out.append(0x80|v);i+=1
    return bytes(out),values


def decode_glyph(data):
    check(data[0]==3,'expected AA encoding'); out=[]
    for b in data[1:]:
        mode=b>>6
        if mode==0:out.extend([7 if b&32 else 0]*(b&31))
        elif mode==1:out.extend([0]*(b&31)+[7]*(2 if b&32 else 1))
        elif mode==2:out.extend([0]*((b>>3)&7)+[b&7])
        else:out.extend([(b>>3)&7,b&7])
    return out


def make_font(path,height):
    # New rasterization of a licensed local font, not a distributed font source.
    # Fit visible Latin-1 glyph bounds into the design cell height.
    size=height
    while True:
        font=ImageFont.truetype(str(path),size)
        bounds=[font.getbbox(chr(c),anchor='ls') for c in list(range(32,127))+list(range(160,256))]
        top=min(b[1] for b in bounds);bottom=max(b[3] for b in bounds)
        if bottom-top<=height:break
        size-=1;check(size>4,'cannot fit font')
    baseline=-top+(height-(bottom-top))//2
    # ISO-8859-1 matches the reference HMI code page; includes printable ASCII.
    codes=range(32,256);mapping=bytearray();pixels=bytearray(); glyphs=[]
    for code in codes:
        char=chr(code) if not (127<=code<160) else ' '
        x0,y0,x1,y1=font.getbbox(char,anchor='ls')
        width=max(1,math.ceil(font.getlength(char)),x1-min(0,x0))
        im=Image.new('L',(width,height)); d=ImageDraw.Draw(im)
        d.text((-min(0,x0),baseline),char,font=font,fill=255,anchor='ls')
        encoded,values=encode_glyph(im)
        check(decode_glyph(encoded)==values,'glyph codec roundtrip')
        offset=224*10+len(pixels)
        mapping+=struct.pack('<HBBB',code,width,0,0)+offset.to_bytes(3,'little')+struct.pack('<H',len(encoded))
        pixels+=encoded;glyphs.append({'code':code,'width':width})
    label=f'RC10-{height}'.encode();name=label+b'iso-8859-1'
    h=bytearray(44);h[:12]=bytes([4,255,0,11,3,1,0,height,0,0,32,255]);struct.pack_into('<I',h,12,224)
    h[16:18]=bytes([6,len(name)]);struct.pack_into('<II',h,20,len(name)+len(mapping)+len(pixels),44)
    h[28:33]=bytes([255,0,1,1,len(label)]);struct.pack_into('<I',h,36,224)
    return bytes(h)+name+mapping+pixels,{'height':height,'raster_size':size,'glyphs':len(glyphs),'max_width':max(x['width'] for x in glyphs)}


def make_main(refs):
    h=bytearray(96);struct.pack_into('<I',h,4,96)
    h[8:16]=bytes([VERSION[0],VERSION[1],0x21,SERIES,DIRECTION,3,0x4f,0]);struct.pack_into('<IIII',h,16,MODEL,0,96,len(refs));h[36]=VERSION[2]
    # Version 1.65.x header observed with picencodever=0; source image data is raw RGB565.
    body=b''.join(fixed(n.rsplit('.',1)[1],8)+fixed(n,8) for n in refs)
    return stamp(bytes(h)+body,'main')


def pack(entries):
    prefix=bytearray(DATA_START);prefix[0x380000:0x380004]=b'\xff'*4;prefix[-8:]=b'ver21234'
    directory=u32(len(entries));off=DATA_START
    for name,data in entries.items():
        directory+=struct.pack('<16sIII',fixed(name,16),off,len(data),0);off+=len(data)
    check(len(directory)<0x80000,'directory too large')
    prefix[:len(directory)]=directory;prefix[0x80000:0x80000+len(directory)]=directory
    return bytes(prefix)+b''.join(entries.values())


def unpack(raw):
    check(raw[DATA_START-8:DATA_START]==b'ver21234','unsupported HMI magic')
    n=get32(raw);check(0<n<18000,'invalid directory count');end=4+n*28
    check(raw[:end]==raw[0x80000:0x80000+end],'mirror directory mismatch')
    entries={}
    for i in range(n):
        name,off,size,flags=struct.unpack_from('<16sIII',raw,4+i*28)
        if flags&255:continue
        name=name.split(b'\0')[0].decode('ascii');check(DATA_START<=off and off+size<=len(raw),'invalid resource bounds')
        entries[name]=raw[off:off+size]
    return entries


def parse_component(raw):
    def nextrec(pos):
        n=get32(raw,pos);check(pos+4+n<=len(raw),'component record bounds');return raw[pos+4:pos+4+n],pos+4+n
    header,p=nextrec(0); check(header.startswith(b'att-'),'missing attribute section');count=int(header[4:]); a={};events={}
    for _ in range(count):
        r,p=nextrec(p);check(len(r)>=16,'short attribute');name=r[:16].split(b'\0')[0].decode();a[name]=r[16:]
    while True:
        r,p=nextrec(p)
        if not r:break
        check(r.startswith(b'codes'),'unexpected event section')
        name,n=r[5:].decode().rsplit('-',1);lines=[]
        for _ in range(int(n)):
            r,p=nextrec(p);lines.append(r.decode('latin-1'))
        events[name]=lines
    check(p==len(raw),'trailing component data');return a,events


def parse_page(raw):
    check(get32(raw,4)==len(raw) and get32(raw,8)==56,'page size mismatch');check(get32(raw)==block_crc(raw,'page'),'page CRC mismatch')
    count=get32(raw,12);result=[]
    off=12*count
    for i in range(count):
        a,s,z=struct.unpack_from('<III',raw,56+12*i);check(a==off and z==0,'unexpected component table');off+=s
        result.append(parse_component(raw[56+a:56+a+s]))
    check(56+off==len(raw),'page component bounds');return result


def audit(raw):
    entries=unpack(raw);main=entries['main.HMI'];check(get32(main)==block_crc(main,'main'),'main CRC mismatch')
    check(main[11]==SERIES and get32(main,16)==MODEL and main[12]==DIRECTION,'device metadata mismatch')
    refs=[main[i+8:i+16].split(b'\0')[0].decode() for i in range(96,len(main),16)]
    check(get32(main,28)==len(refs) and len(refs)==PAGE_COUNT+len(PICS)+FONT_COUNT,'resource references')
    check(len(entries)==PAGE_COUNT+3*len(PICS)+FONT_COUNT+2,'resource inventory')
    check(refs==[f'{i}.i' for i in range(len(PICS))]+[f'{i}.zi' for i in range(FONT_COUNT)]+[f'{i}.pa' for i in range(PAGE_COUNT)],'resource ordering')
    pages={p['page_id']:p for p in SPEC['pages']}; count=0; edges=0
    for pid in range(PAGE_COUNT):
        page=entries[f'{pid}.pa'];expected=pages.get(pid);parts=parse_page(page)
        check(page[24:40].split(b'\0')[0].decode()==(expected['page_name'] if expected else f'pad{pid:02d}'),'page name')
        cs=list(make_components(pid,expected));check(len(parts)==len(cs),'component count');count+=len(parts)-1
        for (a,e),(want,we) in zip(parts,cs):
            check(a=={k:v.encode('ascii') if n is None else v.to_bytes(n,'little') for k,(v,n) in want.items()},'component attribute roundtrip')
            check(e==we,'event roundtrip');edges+=a.get('sendkey')==b'\x03'
    check(count==COMPONENT_COUNT and edges==EDGE_COUNT,'native component/edge total')
    check(entries['Program.s']==PROGRAM,'boot program mismatch')
    for i,name in enumerate(PICS):
        p=PACKAGE/name;rawpic,source,thumb=picture_records(p)
        check(entries[f'{i}.i']==rawpic and entries[f'{i}.is']==source and entries[f'{i}.ib']==thumb,'picture bytes')
    for i,height in SPEC['fonts'].items():
        f=entries[f'{i}.zi'];check(f[7]==height and f[16]==6,'font height/version')
        start=44+f[17];n=get32(f,12);check(n==224 and get32(f,20)==len(f)-44,'font header')
        for j in range(n):
            code,width,kl,kr=struct.unpack_from('<HBBB',f,start+10*j);offset=int.from_bytes(f[start+10*j+5:start+10*j+8],'little');sz=struct.unpack_from('<H',f,start+10*j+8)[0]
            check(code==j+32 and offset>=10*n and start+offset+sz<=len(f),'glyph table bounds')
            check(len(decode_glyph(f[start+offset:start+offset+sz]))==width*height,'glyph raster bounds')
    return {'pages':PAGE_COUNT,'native_pages':len(SPEC['pages']),'reserved_pages':PAGE_COUNT-len(SPEC['pages']),'components':count,'paired_controls':edges,'pictures':len(PICS),'fonts':FONT_COUNT,'sha256':hashlib.sha256(raw).hexdigest(),'model_crc_inferred':f'{MODEL:08x}','status':'EXPERIMENTAL GENERATED SOURCE; Editor acceptance and TFT compilation not demonstrated'}


def generate(out,font):
    check(not out.exists(),'use fresh output directory');out.mkdir(parents=True)
    (out/'fonts').mkdir();entries={};refs=[];fontinfo=[]
    for i,name in enumerate(PICS):
        for suffix,data in zip(('i','is','ib'),picture_records(PACKAGE/name)):entries[f'{i}.{suffix}']=data
        refs.append(f'{i}.i')
    for i,height in SPEC['fonts'].items():
        data,info=make_font(font.with_name("OpenSans-Bold.ttf") if i=="5" else font,height);name=f'{i}.zi';entries[name]=data;refs.append(name);(out/'fonts'/name).write_bytes(data);fontinfo.append(info)
    pages={p['page_id']:p for p in SPEC['pages']}
    for pid in range(PAGE_COUNT):
        name=f'{pid}.pa';entries[name]=make_page(pid,pages.get(pid));refs.append(name)
    entries['Program.s']=PROGRAM;entries['main.HMI']=make_main(refs)
    raw=pack(entries);result=audit(raw);result['font_details']=fontinfo;result['font_source_sha256']=hashlib.sha256(font.read_bytes()).hexdigest();result['bold_font_source_sha256']=hashlib.sha256(font.with_name('OpenSans-Bold.ttf').read_bytes()).hexdigest()
    (out/'Gaggia-RC10-Discovery-candidate.HMI').write_bytes(raw)
    (out/'generation-audit.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result,indent=2))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--out',required=True,type=Path);parser.add_argument('--font',required=True,type=Path);args=parser.parse_args();generate(args.out,args.font)
