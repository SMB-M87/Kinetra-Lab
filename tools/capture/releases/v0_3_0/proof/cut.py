import os, sys, math, random
from pathlib import Path
from functools import lru_cache
from multiprocessing import Pool
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageEnhance, ImageChops
import numpy as np
W,H=1920,1080; P=Path(os.environ['PROOF_WORK']); FO='/usr/share/fonts/opentype/inter/'
@lru_cache(None)
def font(n,s): return ImageFont.truetype(FO+n+'.otf',s)
BLK='InterDisplay-Black'; BLD='InterDisplay-Bold'
Y=(255,205,40); RED=(255,59,48); INK=(12,13,18)
def clip(s): return sorted((P/'full'/s/'ok').glob('*.png'))
def world(s): return sorted((P/'w'/s).glob('*.png'))
fr=lambda s:round(s*30)
FALLS=['try47','try192','try11','try84']
SEG=[('hero',0,117),('freeze',117,178),('rew',178,202),('t1',202,250),('t2',250,301),('t3',301,346),('t4',346,422)]
SEG+=[('f%d'%i,422+22*i,422+22*(i+1)) for i in range(4)]+[('grid',510,609),('six',609,705)]+[('w%d'%i,705+24*i,705+24*(i+1)) for i in range(3)]+[('title',777,903)]
TRIES=[8,11,14,15,18,20,47,49,53,54,59,61,68,74,83,84,86,87,91,97,100,108,110,112,113,128,165,167,168,169,170,172,192]
ORDER=TRIES[:]; random.Random(11).shuffle(ORDER)
vig=None
def vignette():
    global vig
    if vig is None:
        y,x=np.mgrid[0:H,0:W]; d=((x/W-.5)**2*1.1+(y/H-.5)**2*1.3); v=np.clip(1.08-d*1.0,0,1); vig=v[...,None]
    return vig
def grade(im,sat=1.12,con=1.1,warm=(1.03,1.0,.96)):
    im=ImageEnhance.Color(im).enhance(sat); im=ImageEnhance.Contrast(im).enhance(con)
    a=np.asarray(im,float)*vignette()*np.array(warm); return Image.fromarray(np.clip(a,0,255).astype('u1'))
def zoom(im,z,cx=.5,cy=.5,dx=0,dy=0):
    w,h=W/z,H/z; x=min(max(cx*W-w/2+dx,0),W-w); y=min(max(cy*H-h/2+dy,0),H-h)
    return im.resize((W,H),Image.BICUBIC,box=(x,y,x+w,y+h))
def text(im,s,xy,f,fill,anchor='la',shadow=True,a=1.0,track=0):
    l=Image.new('RGBA',(W,H),(0,0,0,0)); d=ImageDraw.Draw(l)
    if track:
        w=sum(d.textlength(c,f)+track for c in s)-track; x=xy[0]-(w/2 if anchor[0]=='m' else w if anchor[0]=='r' else 0)
        for c in s: d.text((x,xy[1]),c,font=f,fill=fill+(int(255*a),),anchor='l'+anchor[1]); x+=d.textlength(c,f)+track
    else: d.text(xy,s,font=f,fill=fill+(int(255*a),),anchor=anchor)
    if shadow:
        sh=Image.new('RGBA',(W,H),(0,0,0,0)); sh.putalpha(l.getchannel('A').filter(ImageFilter.GaussianBlur(14)).point(lambda v:int(min(255,v*1.1)*.6))); im.paste(sh,(0,4),sh)
    im.paste(l,(0,0),l)
def pop(k,n=5): 
    x=min(1,k/n); return 1+.35*(1-x)**3
def finder(im,label,n,colour=RED):
    d=ImageDraw.Draw(im); m=54; q=70
    for x,y,sx,sy in ((m,m,1,1),(W-m,m,-1,1),(m,H-m,1,-1),(W-m,H-m,-1,-1)):
        d.line((x,y,x+sx*q,y),fill=(255,255,255),width=5); d.line((x,y,x,y+sy*q),fill=(255,255,255),width=5)
    if n%20<13: d.ellipse((92,92,116,116),fill=colour)
    text(im,label,(134,104),font(BLD,34),(255,255,255),'lm',track=3)
def rejected(im): return grade(im,.62,1.16,(.98,1.0,1.03))
def rejected_small(q,w,h):
    q=q.resize((w,h),Image.LANCZOS); return ImageEnhance.Contrast(ImageEnhance.Color(q).enhance(.8)).enhance(1.12)
def slot(n):
    for s,a,b in SEG:
        if a<=n<b: return s,n-a,b-a
def shake(k,hit,amp):
    e=k-hit
    if e<0 or e>9: return 0,0
    r=random.Random(k*7); g=amp*math.exp(-e/2.6); return r.uniform(-1,1)*g,r.uniform(-1,1)*g
def big(im,s,k,xy,size,fill,anchor='mm'):
    text(im,s,xy,font(BLK,int(size*pop(k))),fill,anchor)
def draw(n):
    s,k,L=slot(n)
    if s=='hero':
        c=clip('five'); im=grade(Image.open(c[min(k,len(c)-1)]).convert('RGB')); im=zoom(im,1.0+.05*k/L)
    elif s=='freeze':
        c=clip('five'); im=grade(Image.open(c[-1]).convert('RGB')); im=zoom(im,1.05+.035*min(1,k/6)+.0004*k)
        g=ImageEnhance.Color(im).enhance(max(.0,1-k/5)); im=ImageEnhance.Brightness(g).enhance(.72)
        if k==0: im=Image.blend(im,Image.new('RGB',(W,H),(255,255,255)),.7)
        if k>=25: big(im,'TAKE 5',k-25,(W/2,H-190),300,Y)
    elif s=='rew':
        c=clip('rewind'); a=np.asarray(rejected(Image.open(c[min(k,len(c)-1)]).convert('RGB'))).copy(); r=random.Random(n)
        for _ in range(7):
            y=r.randrange(H-60); h=r.randrange(8,60); a[y:y+h]=np.roll(a[y:y+h],r.randrange(-90,90),1)
        a[...,0]=np.roll(a[...,0],8,1); a[...,2]=np.roll(a[...,2],-8,1); im=Image.fromarray(a); d=ImageDraw.Draw(im)
        for q in (0,1): d.polygon([(W/2+10+q*120-120,H/2),(W/2+q*120,H/2-75),(W/2+q*120,H/2+75)],fill=(255,255,255))
    elif s in('t1','t3','t4'):
        i=int(s[1]); nm={1:'one',3:'three',4:'four'}[i]; hit={1:19,3:28,4:33}[i]; c=clip(nm); e=shake(k,hit,26)
        im=rejected(Image.open(c[min(k,len(c)-1)]).convert('RGB')); im=zoom(im,1.06+(.05*min(1,max(0,k-hit)/4)),dx=e[0],dy=e[1])
        if k<2: im=Image.blend(im,Image.new('RGB',(W,H),(255,255,255)),.55)
        finder(im,'CUT FROM THE FILM',n); big(im,f'TAKE {i}',k,(W-130,180),140,(255,255,255),'rm')
        if k>=hit+2: big(im,'FELL',k-hit-2,(W-130,H-170),170,RED,'rm')
    elif s=='t2':
        im=Image.new('RGB',(W,H),(255,255,255)); open_=1-(1-min(1,(k+1)/5))**3
        for side,nm in ((0,'one'),(1,'two')):
            c=clip(nm); e=shake(k,19,22); q=rejected(Image.open(c[min(k,len(c)-1)]).convert('RGB')); q=zoom(q,1.10,.42,.6,e[0],e[1]).crop((330,0,330+W//2-5,H)); im.paste(q,(0,0) if side==0 else (int(W/2+5+(1-open_)*W/2),0))
        for side in (0,1):
            x=W/2*(side+.5); text(im,f'TAKE {side+1}',(x,150),font(BLK,130),(255,255,255),'mm')
            if k>=21: text(im,'FELL',(x,H-130),font(BLK,int(150*pop(k-21))),RED,'mm')
    elif s in('f0','f1','f2','f3'):
        i=int(s[1]); c=clip(FALLS[i]); im=rejected(Image.open(c[min(11+k,len(c)-1)]).convert('RGB')); e=shake(k,11,34); im=zoom(im,1.06+(.09*min(1,max(0,k-10)/3)),dx=e[0],dy=e[1])
        if k<1: im=Image.blend(im,Image.new('RGB',(W,H),(255,255,255)),.45)
        finder(im,'CUT FROM THE FILM',n)
    elif s=='grid':
        im=Image.new('RGB',(W,H),INK); d=ImageDraw.Draw(im); cw,ch,g=W/7,H/5,5; shown=min(33,1+int(k*32/68))
        for t in range(33):
            if t>=shown: continue
            born=t*68/32; age=k-born; c=sorted((P/'grid'/f'try{ORDER[t]}'/'ok').glob('*.png')); f=int(8+max(0,age))%46; f=min(f,len(c)-1)
            q=rejected_small(Image.open(c[f]).convert('RGB'),int(cw-g),int(ch-g)); x,y=t%7*cw+g/2,t//7*ch+g/2
            if age<2: q=Image.blend(q,Image.new('RGB',q.size,(255,255,255)),.7)
            im.paste(q,(int(x),int(y)))
        x0=5*cw+g/2; y0=4*ch+g/2; d.rectangle((x0,y0,W-g/2,H-g/2),fill=Y); fl=int(150*(1+.25*max(0,1-(k-68)/5)*(k>=68)))
        d.text((x0+30,y0+ch/2-4),str(shown),font=font(BLK,min(fl,185)),fill=INK,anchor='lm')
        d.text((x0+252,y0+ch/2-34),'HIDDEN FALLS',font=font(BLK,33),fill=INK,anchor='lm'); d.text((x0+252,y0+ch/2+10),'IN ONE MINUTE',font=font(BLK,33),fill=INK,anchor='lm')
    elif s=='six':
        c=clip('six'); im=rejected(Image.open(c[min(k+6,len(c)-1)]).convert('RGB')); e=shake(k,46,30); im=zoom(im,1.04+.10*(k/L),.45,.6,e[0],e[1]); finder(im,'SAME SKATER, SIX TRIES AT ONCE',n)
        if k>=52: big(im,'0',k-52,(W-96,H-235),250,Y,'rm'); text(im,'SHOWN IN THE GAME',(W-100,H-82),font(BLD,36),(255,255,255),'rm',track=3)
    elif s[0]=='w':
        i=int(s[1]); z=1+.06*k/L
        if i==0: q=world('dotio-clip'); im=Image.open(q[15+k]).convert('RGB'); box=(.16,.12,.66,.80)
        if i==1: q=world('i4sim-clip'); im=Image.open(q[60+k]).convert('RGB'); box=(.12,.12,.88,.86)
        if i==2: im=Image.open(P/'w'/'rev'/f'{k+1:04d}.png').convert('RGB'); box=(.235,.0,.765,.54)
        w,h=im.size; x0,y0,x1,y1=box; cx,cy=(x0+x1)/2*w,(y0+y1)/2*h; hh=(y1-y0)*h/z; ww=hh*16/9
        if ww>w: ww=w; hh=w*9/16
        cx=min(max(cx,ww/2),w-ww/2); cy=min(max(cy,hh/2),h-hh/2)
        im=im.resize((W,H),Image.LANCZOS,box=(cx-ww/2,cy-hh/2,cx+ww/2,cy+hh/2)); im=grade(im,1.15,1.05,(1,1,1)); big(im,('DOTIO','I4SIM','REVERSI')[i],k,(96,H-150),170,(255,255,255),'lm')
        if k<1: im=Image.blend(im,Image.new('RGB',(W,H),(255,255,255)),.35)
    else:
        c=clip('five'); bg=grade(Image.open(c[-1]).convert('RGB')).filter(ImageFilter.GaussianBlur(16)); im=ImageEnhance.Brightness(ImageEnhance.Color(bg).enhance(.5)).enhance(.30); im=zoom(im,1.02+.05*k/L)
        f=font(BLK,236); d=ImageDraw.Draw(im); top,bot=H/2-128,H/2+128
        a1,a2,a3='WHAT I ','HIDE','FROM YOU'; w1,w2=d.textlength(a1,f),d.textlength(a2,f); x=(W-w1-w2)/2
        g=1
        text(im,a1,(x,top),f,(255,255,255),'lm',a=g); text(im,a3,(W/2,bot),f,(255,255,255),'mm',a=g); text(im,a2,(x+w1,top),f,Y,'lm',a=g)
        o=max(0,min(1,(k-17)/9)); o=1-(1-o)**3; bx=x+w1-14+(w2+28)*o
        if o<1: ImageDraw.Draw(im).rectangle((bx,top-104,x+w1+w2+14,top+104),fill=(238,238,240) if k<17 else Y)
        if k>=48: text(im,'KINETRA LAB',(W/2,H-120),font(BLD,40),(255,255,255),'mm',a=min(1,(k-48)/10),track=14)
        if n>=885: im=Image.blend(im,Image.new('RGB',(W,H)),min(1,(n-884)/15))
    return im
def job(n): im=draw(n); im.save(P/'out'/f'{n:04d}.jpg',quality=95,subsampling=0); return n
if __name__=='__main__':
    (P/'out').mkdir(exist_ok=True); ns=list(map(int,sys.argv[1:])) or list(range(903))
    with Pool(4) as p: list(p.imap_unordered(job,ns,8))
