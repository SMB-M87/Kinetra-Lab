import wave
import numpy as np
from timeline import FOLDER, HITS, LINES, MARKS, SECONDS as LEN, SHOTS, at
SR=48000; N=round(SR*LEN); F=1/30
rng=np.random.default_rng(3)
music=np.zeros((N,2)); fx=np.zeros((N,2)); voice=np.zeros(N)
def t_(d): return np.arange(int(d*SR))/SR
def band(x,lo=0,hi=None):
    f=np.fft.rfftfreq(len(x),1/SR); X=np.fft.rfft(x)
    g=np.ones_like(f)
    if lo: g*=1/np.sqrt(1+(lo/np.maximum(f,1e-3))**6)
    if hi: g*=1/np.sqrt(1+(f/hi)**6)
    return np.fft.irfft(X*g,len(x))
def put(bus,x,at,gain=1,pan=0):
    i=int(at*SR); n=min(len(x),N-i)
    if n<=0: return
    if bus.ndim==1: bus[i:i+n]+=x[:n]*gain
    else:
        bus[i:i+n,0]+=x[:n]*gain*np.sqrt((1-pan)/2)*1.2; bus[i:i+n,1]+=x[:n]*gain*np.sqrt((1+pan)/2)*1.2
def hz(m): return 440*2**((m-69)/12)
def pluck(m,d=.9,bright=.5):
    p=int(SR/hz(m)); n=int(d*SR); b=rng.uniform(-1,1,p); b=band(np.tile(b,3),0,3000+6000*bright)[p:2*p]
    out=np.empty(n); 
    for i in range(0,n,p):
        k=min(p,n-i); out[i:i+k]=b[:k]; b=.5*(b+np.roll(b,1))*.992
    return out*np.exp(-t_(d)[:n]*4)*1.4
def kick(): t=t_(.32); return np.sin(2*np.pi*(48*t+ 95*(1-np.exp(-t*34))/34*1.6))*np.exp(-t*11)+.25*np.exp(-t*300)
def snare(): t=t_(.24); return .55*band(rng.normal(size=len(t)),900,9000)*np.exp(-t*19)+.6*np.sin(2*np.pi*190*t)*np.exp(-t*26)
def hat(d=.05): t=t_(d*3); return .3*band(rng.normal(size=len(t)),7500)*np.exp(-t/d)
def crash(): t=t_(1.8); return .4*band(rng.normal(size=len(t)),4500)*np.exp(-t*2.4)
def thud():
    t=t_(.5); x=1.1*np.sin(2*np.pi*(52*t+3.2*(1-np.exp(-t*22))))*np.exp(-t*10)+.8*band(rng.normal(size=len(t)),80,650)*np.exp(-t*22)
    for d in (.05,.13,.19,.29,.36): 
        c=t_(.05); x[int(d*SR):int(d*SR)+len(c)]+=.35*np.sin(2*np.pi*(700+900*rng.random())*c)*np.exp(-c*130)
    return x
def power(m,d,mute=False):
    t=t_(d); x=sum(((hz(k)*dt*t)%1)*2-1 for k in (m,m+7,m+12) for dt in (.996,1.004))
    x=np.tanh(band(x,90)*1.6); x=band(x,110,3600)
    return x*np.exp(-t*(9 if mute else 1.2))*np.minimum(1,t*300)*np.minimum(1,(d-t)*60)*.42
def bass(m,d): t=t_(d); return np.tanh(2.2*(np.sin(2*np.pi*hz(m)*t)+.4*(((hz(m)*t)%1)*2-1)))*np.minimum(1,(d-t)*60)*.4*np.exp(-t*1.5)
def pad(ms,d):
    t=t_(d); x=sum(((hz(m)*dt*t+rng.random())%1)*2-1 for m in ms for dt in (.997,1,1.003)); return band(x,120,1300)*.055*np.minimum(1,t/.7)*np.minimum(1,(d-t)/.12)
def bell(m,d=1.6): t=t_(d); return (np.sin(2*np.pi*hz(m)*t+1.6*np.sin(2*np.pi*hz(m)*3.5*t)*np.exp(-t*9)))*np.exp(-t*3.2)*.3
def whoosh(d,lo,hi):
    x=rng.normal(size=int(d*SR)); t=t_(d); a,b=band(x,200,lo),band(x,lo,hi); m=t/d; return ((1-m)*a+m*b*1.4)*np.sin(np.pi*m)**2*.55
T=dict(freeze=at('freeze'),rew=at('rew'),t1=at('t1'),t2=at('t2'),t3=at('t3'),t4=at('t4'),mont=at('f0'),grid=at('grid'),six=at('six'),worlds=at('w0'),title=at('title'))
B=11*F
op=np.zeros((N,2))
for k,(root,ch) in enumerate([(45,(57,60,64,71)),(41,(57,60,65,72))]):
    put(op,pad(ch,2.65),k*2.55,1)
    put(op,bass(root-12,2.4),k*2.55,.45)
arp=[69,76,72,76,69,76,72,79,69,77,72,77,72,81,77,84]
for i,m in enumerate(arp): put(op,pluck(m-0,.8,.4),.1+i*.32,.30,(-1)**i*.35)
for i in range(6): put(op,kick(),.1+i*.64,.35)
put(op,whoosh(1.2,900,4200),.1,.35); put(op,whoosh(1.4,700,5000),1.0,.45)
stop=T['freeze']
put(op,bell(88),3.35,.35); put(op,bell(93),3.55,.28)
i0,i1=int((stop-.18)*SR),int((stop+.35)*SR); seg=op[i0:i1].copy(); n=len(seg); pos=np.cumsum(np.linspace(1,0,n)**1.1)
for c in (0,1): op[i0:i1,c]=np.interp(pos,np.arange(n),seg[:,c])*np.linspace(1,.6,n)
op[i1:]=0
music+=op
t=t_(.8); w=np.sin(2*np.pi*(500*t+1500*t*t))*.12+band(rng.normal(size=len(t)),1200,6000)*.16; w*=(.6+.4*np.sign(np.sin(2*np.pi*22*t)))*np.minimum(1,(.8-t)*30); put(fx,w,T['rew'],1)
for j,k in enumerate(('t1','t2','t3','t4')):
    s=T[k]; h=HITS[k]*F; put(fx,np.exp(-t_(.03)*160)*np.sin(2*np.pi*1800*t_(.03)),s,.5)
    for q,m in enumerate((57+j,60+j,64+j)): put(music,pluck(m,.35,.3),s+.12+q*.2,.6,(q-1)*.3)
    put(fx,thud(),s+h,1.0)
    if k!='t4': put(music,pluck(45+j,.5,.2),s+h+.25,.6)
prog=[45,41,48,43]
for u in range(17):
    s=T['mont']+u*B; m=prog[(u//4)%4]
    put(music,kick() if u%2==0 else snare(),s,.85)
    if u%2==0: put(music,kick(),s+B*.5,.45)
    for q in range(2): put(music,hat(),s+q*B/2,.5,.3)
    for q in range(2): put(music,bass(m-12,B/2*.95),s+q*B/2,.62)
    put(music,power(m,B*.98,mute=False),s,.42,-.25); put(music,power(m+12,B/2,True),s+B/2,.22,.35)
    if u%2==1 and u<8: put(fx,thud(),s,.6)
put(music,crash(),T['mont'],.6)
for t in range(33):
    c=t_(.05); at=T['grid']+t*68/32*F; put(fx,np.sin(2*np.pi*(900+22*t)*c)*np.exp(-c*90),at,.33,(t%7-3)*.25)
    put(fx,thud(),at+.35,.16,(t%7-3)*.25)
e=T['mont']+17*B
put(music,power(45,1.3),e,.5); put(music,crash(),e,.6); put(music,kick(),e,.9)
for q in range(5): put(fx,thud(),T['six']+HITS['six']*F+.017+[0,.09,.17,.3,.42][q],.75,(q-2)*.2)
beat=SHOTS['w0']*F
for q in range(3):
    s=T['worlds']+q*beat; m=[45,48,43][q]
    put(music,kick(),s,.9); put(music,power(m,beat-.18),s,.45); put(music,bass(m-12,beat-.2),s,.6); put(music,snare(),s+beat/2,.4)
put(fx,whoosh(.5,800,6000),T['title']-.45,.6)
s=T['title']; put(music,kick(),s,1.1); put(music,crash(),s,.8); put(music,pad((57,64,69,76),4.0),s,1.6); put(music,power(45,2.6),s,.28)
for i,m in enumerate((69,76,72,81)): put(music,pluck(m,1.2,.5),s+MARKS['bells']+i*.24,.5,(-1)**i*.3)
put(music,bell(88,1.6),s+MARKS['bells']+.95,.4)
env=np.zeros(N)
def level(x,r):
    n=r//100; e=[np.sqrt(np.mean(x[i:i+n]**2)) for i in range(0,len(x),n)]; keep=np.ones(len(x),bool); run=0
    for i,v in enumerate(e+[1]):
        if v<.01: run+=1; continue
        if run>=40: keep[(i-run)*n:i*n]=False
        run=0
    return np.sqrt(np.mean(x[keep]**2))
for k,start in LINES.items():
    with wave.open(str(FOLDER/'v'/f'{k}.wav')) as wv: x=np.frombuffer(wv.readframes(wv.getnframes()),'<i2')/32768; r=wv.getframerate()
    loud=level(x,r); x=np.interp(np.arange(int(len(x)*SR/r))*r/SR,np.arange(len(x)),x)/loud*.115
    x=np.tanh(x*1.5)/1.25+band(x,2500)*.25
    put(voice,x,start); i=int((start-.06)*SR); env[max(0,i):i+len(x)+int(.12*SR)]=1
k=int(.09*SR); env=np.convolve(env,np.ones(k)/k,'same')
duck=1-.62*env
mix=music*duck[:,None]*.62+fx*(1-.3*env)[:,None]*.7+voice[:,None]*1.25
out=int((LEN-.9)*SR); mix[out:]*=np.linspace(1,0,N-out)[:,None]
mix=np.tanh(mix*.9)
with wave.open(str(FOLDER/'mix.wav'),'wb') as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(mix,-1,1)*32000).astype('<i2').tobytes())
print('peak',abs(mix).max())
