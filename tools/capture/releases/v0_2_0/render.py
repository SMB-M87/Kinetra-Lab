from story import D,M,shots
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import subprocess as sp, wave, math, re, sys, struct
from functools import lru_cache

W,H=1600,900
FPS=25
BG='#11191e'; INK='#f4f3e8'; MUTED='#bac7c5'; ACC='#acd671'; LINE='#39474b'
fontdir=Path('/usr/share/fonts/truetype')
@lru_cache()
def face(size,kind='normal'):
    fn={'normal':'open-sans/OpenSans-Regular.ttf','bold':'open-sans/OpenSans-Bold.ttf','mono':'dejavu/DejaVuSansMono.ttf'}[kind]
    path = fontdir / fn
    if not path.exists():
        path = fontdir / 'dejavu' / ('DejaVuSans-Bold.ttf' if kind == 'bold' else 'DejaVuSans.ttf')
    return ImageFont.truetype(str(path),size)
def write(draw,x,y,text,size,color=INK,kind='normal'):
    draw.text((x,y),text,fill=color,font=face(size,kind),anchor='lt')
def paragraph(draw,xy,text,size,width,kind='normal',color=INK,spacing=1.36):
    x,y=xy
    for part in text.split('\n'):
        line=''
        for word in part.split():
            if line and draw.textlength(line+' '+word,font=face(size,kind))>width:
                write(draw,x,y,line,size,color,kind);y+=round(size*spacing);line=word
            else: line=(line+' '+word).strip()
        if line: write(draw,x,y,line,size,color,kind);y+=round(size*spacing)
        y+=5
    return y
def image_fit(im,region):
    out=im.copy()
    out.thumbnail(region,Image.Resampling.LANCZOS)
    return out
def put_center(im,pic,box):
    x,y,w,h=box
    pic=image_fit(pic,(w,h)); im.paste(pic,(x+(w-pic.width)//2,y+(h-pic.height)//2))
def static(name):
    im=Image.new('RGB',(1088,680),'#090b12');d=ImageDraw.Draw(im)
    if name=='menus':
        for x,path,box,label in [(24,D/'oldmenu.png',(656,246,1274,816),'v0.1.0'),(562,M/'launcher-evo.png',(656,286,1274,780),'v0.2.0')]:
            write(d,x,72,label,24,ACC,'mono')
            d.line((x,119,x+490,119),fill=LINE,width=2)
            pic=Image.open(path).convert('RGB').crop(box)
            put_center(im,pic,(x,135,500,450))
    elif name=='chart':
        im=Image.new('RGB',(1088,680),'#182327');d=ImageDraw.Draw(im)
        write(d,58,65,'Mean grazer population with hunters',42,INK,'bold')
        write(d,60,134,'Fixed diligence   /   8 seeds',23,MUTED,'mono')
        for idx,(title,value,col) in enumerate([('High diligence',110,ACC),('Low diligence',78,'#79adbf')]):
            y=234+idx*149
            write(d,62,y,title,30,INK)
            xend=64+round(value*7.1)
            d.rectangle((64,y+54,xend,y+94),fill=col)
            write(d,xend+14,y+50,str(value),40,col,'bold')
        write(d,62,569,'When diligence could evolve, it fell in 45 of 48 runs.',28,INK)
    else:
        pic=Image.open(M/name).convert('RGB').crop((370,168,1570,898))
        put_center(im,pic,(0,0,1088,680))
    p=D/('slide-'+name+'.png');im.save(p);return p
def overlay(i,section,title,note):
    im=Image.new('RGBA',(W,H),(0,0,0,0));d=ImageDraw.Draw(im)
    if i==0: return im
    write(d,46,38,'KINETRA LAB',34,INK,'bold')
    write(d,327,48,'v0.1.0  →  v0.2.0',20,ACC,'mono')
    right='EVO   /   '+section.upper()
    d.text((1550,48),right,fill=MUTED,font=face(21,'mono'),anchor='rt')
    d.line((46,99,1554,99),fill=LINE,width=2)
    d.rectangle((46,136,1137,819),outline=LINE,width=2)
    x=1174
    write(d,x,165,('FOR PROGRAMMERS' if section=='For programmers' else 'FIELD NOTES'),18,ACC,'mono')
    y=paragraph(d,(x,224),title,42,378,'bold',spacing=1.22)
    d.line((x,y+18,x+62,y+18),fill=ACC,width=4)
    paragraph(d,(x,y+54),note,26,365,color=MUTED,spacing=1.46)
    origin='v0.1.0  /  recorded meadow' if i==1 else ('Recorded in v0.1.0 and in the v0.2.0 candidate' if i==3 else 'v0.2.0 candidate   /   6cf0fe47')
    write(d,47,849,origin,18,MUTED,'mono')
    return im
def command(args):sp.run([str(x) for x in args],check=True)
def duration(path):
    with wave.open(str(path),'rb') as f:return f.getnframes()/f.getframerate()
def fr(i):
    return math.ceil((duration(D/f'line{i:02}.wav')+(.95 if i==0 else .7))*FPS)
def lens(doc):
    return {match[0]:tuple(map(float,match[1:])) for match in re.findall(r'^(mine|field|kiln) ([.\d-]+) ([.\d-]+)',doc,re.M)}
def clip(i):
    sec,asset,title,note,_=shots[i]
    frames=fr(i);secs=frames/FPS
    p=D/f'seg{i:02}.mp4'
    if p.exists() and p.stat().st_size>0:return
    ov=overlay(i,sec,title,note)
    mov=asset not in ('menus','chart','launcher-evo-schools.png')
    if not mov: media=static(asset)
    elif asset.endswith('.gif'): media=D/asset if (D/asset).exists() else M/asset
    else: media=D/(asset+'.mp4')
    args=['ffmpeg','-hide_banner','-loglevel','error','-y','-filter_complex_threads','1']
    if not mov: args+=['-loop','1','-framerate','25']
    elif media.suffix=='.gif': args+=['-ignore_loop','1','-stream_loop','-1']
    elif asset in ['open','camp','industry','hand','firehand','brain','rift','patches','continued']:
        args+=['-stream_loop','-1']
    args+=['-i',media]
    if i==0:
        coords=lens((D/'industry.log').read_text())
        x,y=coords.get('mine',(640,400))
        # Crop the overview of the industrial camp around its mine.
        cx=int(max(0,min(1280-790,x-395)));cy=int(max(0,min(800-444,y-222)))
        vf=f'[0:v]fps=25,crop=790:444:{cx}:{cy},scale=1600:900,setsar=1,fade=t=in:st=0:d=0.16[out]'
    else:
        if asset=='industry':
            pos=lens((D/'industry.log').read_text());d=ImageDraw.Draw(ov)
            for key,dx,dy in [('mine',-107,65),('kiln',115,-67)]:
                if key not in pos:continue
                a,b=pos[key];x=48+a*1088/1280;y=138+b*680/800
                ex,ey=int(x+dx),int(y+dy);d.line((x,y,ex,ey),fill=INK,width=2)
                d.ellipse((x-4,y-4,x+4,y+4),fill=ACC)
                label=key.upper();d.rounded_rectangle((ex-39,ey-14,ex+39,ey+14),4,fill='#17232a',outline=ACC)
                d.text((ex,ey),label,fill=INK,font=face(16,'mono'),anchor='mm')
        ov.save(D/f'layout{i}.png');args+=['-i',D/f'layout{i}.png']
        filt="fps=25,scale=1088:680:force_original_aspect_ratio=decrease,pad=1088:680:(ow-iw)/2:(oh-ih)/2:color=0x090b12,setsar=1"
        if asset in ('hand','firehand'):
            # Pointer ring centered on the scripted click, then let the viewer see its effect.
            t=[1.8,4.75,8] if asset=='hand' else [2.75]
            for click in t:
                filt+=f",drawbox=x=iw/2-22:y=ih/2-22:w=44:h=44:c=0xc0e389:t=2:enable='between(t,{click-.22},{click+.55})'"
        vf=f'[0:v]{filt},pad=1600:900:48:138:color=0x11191e[bg];[bg][1:v]overlay=0:0,fade=t=in:st=0:d=0.14[out]'
    args+=['-i',D/f'line{i:02}.wav','-filter_complex',vf,'-map','[out]','-map',f'{1 if i==0 else 2}:a','-af','adelay=220,apad','-t',str(secs),'-c:v','libx264','-preset','veryfast','-crf','18','-threads','2','-pix_fmt','yuv420p','-c:a','aac','-b:a','112k','-ar','48000',D/f'tmp{i:02}.mp4']
    command(args)
    (D/f'tmp{i:02}.mp4').rename(p)
    print(i,sec,secs,flush=True)
if __name__=='__main__':
    for i in map(int,sys.argv[1:]):clip(i)
