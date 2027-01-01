# robo.py: joga o Fallout Tactics SOZINHO, igual no original (Wine, tela :20) e no F3VB (tela :21, interface original 800 x 600). Sem agentes: so le a tela
# (mini mapa, barra, texto na fonte do jogo) e usa mouse e teclado. Uso: python3 robo.py original|f3vb segundos saida.txt
import sys,time,subprocess,io,os,math
import numpy as np
from PIL import Image
import medir
WHO=sys.argv[1]; SEG=float(sys.argv[2]); OUT=sys.argv[3]
D,OX,OY=(':20',113,33) if WHO=='original' else (':21',0,0)
os.environ['DISPLAY']=D
def x(*a): subprocess.run(['xdotool',*map(str,a)],check=False)
def foto():
    b=subprocess.run(['import','-window','root','-crop','800x600+%d+%d'%(OX,OY),'+repage','png:-'],capture_output=True).stdout
    return np.asarray(Image.open(io.BytesIO(b)).convert('RGB')).astype(float)
def move(a,b): x('mousemove',OX+int(a),OY+int(b))
def click(a,b,bt=1): move(a,b); time.sleep(.12); x('mousedown',bt); time.sleep(.09); x('mouseup',bt); time.sleep(.12)
def key(k): x('key',k); time.sleep(.2)
log=open(OUT,'w'); T0=time.time()
def L(*a): s='%6.1f '%(time.time()-T0)+' '.join(map(str,a)); print(s,flush=True); log.write(s+'\n'); log.flush()
def blobs(m):                                   # centros de manchas pequenas
    H,W=m.shape; seen=np.zeros_like(m); r=[]
    for y,x_ in zip(*np.nonzero(m)):
        if seen[y,x_]: continue
        q=[(y,x_)]; seen[y,x_]=1; P=[]
        while q:
            a,b=q.pop(); P.append((a,b))
            for da in (-1,0,1):
                for db in (-1,0,1):
                    c,d=a+da,b+db
                    if 0<=c<H and 0<=d<W and m[c,d] and not seen[c,d]: seen[c,d]=1; q.append((c,d))
        r.append((len(P),sum(p[1] for p in P)/len(P),sum(p[0] for p in P)/len(P)))
    return r
MX0,MY0,MX1,MY1=8,484,228,586
def mapa(im):
    a=im[MY0:MY1,MX0:MX1]; R,G,B=a[...,0],a[...,1],a[...,2]
    white=[(MX0+q[1],MY0+q[2]) for q in blobs((R>215)&(G>215)&(B>215)) if 8<=q[0]]
    red=[(MX0+q[1],MY0+q[2]) for q in blobs((R>170)&(G<90)&(B<90)) if 8<=q[0]]
    grey=[(MX0+q[1],MY0+q[2]) for q in blobs((abs(R-G)<14)&(abs(G-B)<14)&(R>100)&(R<200)) if 14<=q[0]]
    bl=np.argwhere((B>150)&(R<90)&(G<90)); rect=(MX0+bl[:,1].min(),MY0+bl[:,0].min(),MX0+bl[:,1].max(),MY0+bl[:,0].max()) if len(bl)>40 else None
    return white,red,grey,rect
K=.13
def tela(p,rect):                               # ponto do mini mapa -> tela
    cx,cy=(rect[0]+rect[2])/2,(rect[1]+rect[3])/2; return 400+(p[0]-cx)/K, 300+(p[1]-cy)/K
_T={}
def _t(n):
    if n not in _T:
        g=medir.fonte('Lite'); _T[n]=np.concatenate([g[ord(c)][:,:,3] for c in '%dHP'%n],1)/255.
    return _T[n]
def hp(im):                                     # casa o numero desenhado com cada valor possivel
    a=im[568:590,268:312]; q=np.clip((a[...,0]-a[...,1]*.55-a[...,2]*.5)/90,0,1); best=(-9,None)
    for n in range(0,121):
        t=_t(n)
        for dy in range(2,8):
            for dx in range(1,6):
                p=q[dy:dy+t.shape[0],dx:dx+t.shape[1]]
                if p.shape!=t.shape: continue
                c=((p-p.mean())*(t-t.mean())).sum()/(p.std()*t.std()*t.size+1e-6)
                if c>best[0]: best=(c,n)
    return best[1] if best[0]>.6 else None
def ap(im):
    n=0
    for i in range(28):
        p=im[506:510,369+9*i:373+9*i].mean((0,1)); n+= p[1]>110 and p[1]>1.6*p[0]
    return n
def nome(im,a,b):                               # texto verde perto do cursor (nome e estado de quem esta embaixo do mouse)
    r=[]
    for y in range(max(0,int(b)-70),min(560,int(b)+50)):
        s=medir.ler(im,max(0,int(a)-70),y,200,cor=medir.VE,lim=60)
        if len(s)>3 and sum(c.isalpha() for c in s)>3: r.append((len(s),s,y))
    r.sort(reverse=True); return [q[1] for q in r[:2]]
kills=0; shots=0; lasthp=None; quieto=0; pos=[]
im=foto(); L('inicio hp',hp(im),'ap',ap(im))
rumo=[(620,120),(560,90),(640,200),(400,80),(250,120),(650,330),(300,60)]; ri=0
while time.time()-T0<SEG:
    im=foto(); w,r,g,rect=mapa(im); h=hp(im); a=ap(im)
    if h is not None and h!=lasthp: L('HP',lasthp,'->',h); lasthp=h
    if rect is None: 
        L('sem mini mapa: aperta DONE/Escape'); click(728,564); time.sleep(.6); im2=foto()
        if mapa(im2)[3] is None: key('Escape'); time.sleep(1)
        continue
    if r:
        q=min(r,key=lambda p:math.hypot(tela(p,rect)[0]-400,tela(p,rect)[1]-250)); s=tela(q,rect); 
        if not (20<s[0]<780 and 20<s[1]<455): click(min(780,max(20,s[0])),min(440,max(30,s[1]))); time.sleep(1.2); continue
        ok=False
        for dy in (-14,-28,-4,-40):
            move(s[0],s[1]+dy); time.sleep(.25); im=foto(); n=nome(im,s[0],s[1]+dy)
            if n: ok=True; break
        L('inimigo',len(r),'em %d,%d'%s,'ap',a,'nome',n if ok else '?'); click(s[0],s[1]+(dy if ok else -14)); shots+=1; time.sleep(1.5); continue
    # ninguem a vista: anda
    c=rumo[ri%len(rumo)]; click(*c); time.sleep(2.2); im=foto(); w2,r2,g2,rc2=mapa(im)
    d=np.abs(im[40:440,40:760]-0).mean(); pos.append(d); quieto=quieto+1 if len(pos)>1 and abs(pos[-1]-pos[-2])<.05 else 0
    L('anda',c,'brancos',len(w2),'vermelhos',len(r2),'cinza',len(g2))
    if quieto>=2: ri+=1; quieto=0
L('fim: cliques de ataque',shots,'hp',lasthp)
Image.fromarray(foto().astype('uint8')).save(OUT.replace('.txt','.png'))
