import numpy as np, sys, os
from PIL import Image
from numpy.fft import rfft2,irfft2
G=__import__('os').environ.get('TACTICS_GUI','gui')+'/'      # pasta gui da copia do jogo ja extraida (fontes .png)
_f={}
def fonte(n):
    if n in _f: return _f[n]
    im=np.asarray(Image.open(G+'font/fnt_'+n+'.PNG').convert('RGBA')); cols=[x for x in range(im.shape[1]) if tuple(im[0,x,:3])==(255,0,255)]
    g={}
    for i,x in enumerate(cols):
        e=cols[i+1] if i+1<len(cols) else im.shape[1]; g[32+i]=im[:,x+1:e]
    _f[n]=g; return g
def texto(n,s):
    g=fonte(n); z=np.zeros((g[65].shape[0],1,4),g[65].dtype); return np.concatenate([p for c in s for p in (g[ord(c)],z)+((z,) if c==' ' else ())][:-1],1)
def foto(n): return np.asarray(Image.open('/tmp/or_%s.png'%n).convert('RGB')).astype(float)
def _corr(A,K,H,W): return irfft2(rfft2(A,(H,W))*rfft2(K[::-1,::-1],(H,W)),(H,W))
def acha(im,p,n=1,tol=30):
    "p = RGBA; devolve [(erro,x,y)]"
    p=p.astype(float); m=(p[:,:,3]>250).astype(float)
    if m.sum()<8: m=(p[:,:,3]>120).astype(float)
    H,W=im.shape[:2]; h,w=m.shape; e=0
    for c in range(3): e=e+_corr(im[:,:,c]**2,m,H,W)-2*_corr(im[:,:,c],p[:,:,c]*m,H,W)+(p[:,:,c]**2*m).sum()
    e=np.sqrt(np.maximum(e,0)/m.sum()/3)[h-1:,w-1:]; out=[]
    for _ in range(n):
        y,x=np.unravel_index(np.argmin(e),e.shape); 
        if e[y,x]>tol: break
        out.append((round(float(e[y,x]),1),int(x),int(y))); e[max(0,y-3):y+4,max(0,x-3):x+4]=1e9
    return out
def acha_texto(im,n,s,cor=None,cnt=1):
    "acha o texto pela variancia da cor nos pixels cheios: cor desconhecida"
    t=texto(n,s); m=(t[:,:,3]>250).astype(float)*(t[:,:,0]>250); 
    if m.sum()<10: m=(t[:,:,3]>200).astype(float)
    H,W=im.shape[:2]; h,w=m.shape; N=m.sum(); v=0; med=[]
    for c in range(3): a=_corr(im[:,:,c],m,H,W)/N; b=_corr(im[:,:,c]**2,m,H,W)/N; v=v+(b-a*a); med.append(a)
    z=((t[:,:,3]<5)).astype(float); nz=z.sum(); br=0
    for c in range(3): br=br+_corr(im[:,:,c],z,H,W)/nz
    sc=np.sqrt(np.maximum(v,0)/3)-0.0*br; ct=sum(med)-br; sc=np.where(ct>60,sc,1e9)[h-1:,w-1:]; out=[]
    for _ in range(cnt):
        y,x=np.unravel_index(np.argmin(sc),sc.shape); out.append((round(float(sc[y,x]),1),int(x),int(y),tuple(int(round(med[c][y+h-1,x+w-1])) for c in range(3)),w)); sc[max(0,y-3):y+4,max(0,x-3):x+4]=1e9
    return out
def arte(n): return np.asarray(Image.open(G+n+'.zpng').convert('RGBA'))
AM=(230,200,75); VE=(63,248,54); BR=(255,255,255)
def tx(im,n,s,cor=AM,cnt=1):
    t=texto(n,s).copy(); t[:,:,:3]=cor; t[:,:,3]=np.where(t[:,:,3]>=min(215,int(t[:,:,3].max())),255,0); return [r+(t.shape[1],) for r in acha(im,t,cnt,60)]
_m={}
def _masc(n):
    if n not in _m: _m[n]=[(chr(c),(g[:,:,3]>200)) for c,g in fonte(n).items() if c>32 and g.shape[1]>0 and (g[:,:,3]>200).any()]
    return _m[n]
def ler(im,x,y,w,cor=None,f='Monitor',lim=40):
    "le uma linha de texto (topo da letra em y); cor None = qualquer cor viva"
    h=fonte(f)[65].shape[0]; a=im[y:y+h,x:x+w]
    if cor is None: v=a.max(2); B=v>max(110,0.81*v.max())
    else: B=np.abs(a-np.array(cor)).max(2)<lim
    s='';i=0;gap=0
    while i<w:
        if not B[:,i].any(): i+=1; gap+=1; continue
        best=None
        for c,m in _masc(f):
            k=m.shape[1]; col=np.flatnonzero(m.any(0)); l=col[0]
            j=i-l
            if j<0 or j+k>w: continue
            q=B[:,j:j+k]; e=(q!=m).sum()
            if e<=1 and (best is None or (m.sum()-3*e)>best[0]): best=(m.sum()-3*e,c,j+k)
        if gap>=6 and s: s+=' '
        gap=0
        if best is None: i+=1; s+='' ; continue
        s+=best[1]; i=best[2]
    return s
