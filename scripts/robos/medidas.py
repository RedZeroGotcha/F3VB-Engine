# medidas.py original|f3vb : mede a velocidade (parado em pe, correndo e andando), pelo quanto o mini mapa anda por segundo
import sys; sys.argv=[sys.argv[0],sys.argv[1],'0','/tmp/_x.txt']
exec(open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'robo.py')).read().split("kills=0;")[0])
def desl(a,b):
    A=a[MY0:MY1,MX0:MX1,1]*(a[MY0:MY1,MX0:MX1,0]<60); B=b[MY0:MY1,MX0:MX1,1]*(b[MY0:MY1,MX0:MX1,0]<60)
    F=np.fft.fft2(A)*np.conj(np.fft.fft2(B)); c=np.real(np.fft.ifft2(F/(abs(F)+1e-3))); y,x_=np.unravel_index(np.argmax(c),c.shape); H,W=c.shape
    return ((x_+W//2)%W-W//2,(y+H//2)%H-H//2)
def anda(px,py,n=8,run=False):
    if run: x('keydown','shift')
    f0=foto(); t=[time.time()]; click(px,py); 
    if run: x('keyup','shift')
    F=[f0]
    for _ in range(n): F.append(foto()); t.append(time.time()); time.sleep(.25)
    # posicao do branco relativo + deslocamento acumulado
    P=[]; ax=ay=0
    for i,f in enumerate(F):
        if i: d=desl(F[i-1],f); ax+=d[0]; ay+=d[1]
        w=mapa(f)[0]; w=min(w,key=lambda p:math.hypot(p[0]-116,p[1]-535)) if w else (0,0); P.append((round(t[i]-t[0],2),round((w[0]+ax)/K),round((w[1]+ay)/K)))
    return P

for nome_,args in (('simples',(130,150)),('Shift',(130,150)),('simples',(650,330)),('Shift',(650,330)),('simples',(130,150)),('Shift',(650,330))):
    P=anda(*args,n=9,run='Shift' in nome_); v=[(b[0],math.hypot(b[1]-a[1],(b[2]-a[2])*2)/(b[0]-a[0])) for a,b in zip(P,P[2:]) if b[0]>a[0]]; print(WHO,nome_,args,'px/s (tela, y x2):',[round(q[1]) for q in v]); time.sleep(3)
