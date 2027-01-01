# rota.py original|f3vb prefixo dx,dy[,dx,dy...] : leva o lider por saltos (pixels da tela, relativos) usando o mini mapa, com fotos
import sys; A=sys.argv; sys.argv=[A[0],A[1],'0','/tmp/_x.txt']; exec(open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'robo.py')).read().split("kills=0;")[0])
v=[float(q) for q in A[3].split(',')]; n=0
for i in range(0,len(v),2):
    f=foto(); r=mapa(f)[3]; cx,cy=(r[0]+r[2])/2,(r[1]+r[3])/2; click(cx+v[i]*K,cy+v[i+1]*K); time.sleep(1); move(400,300); time.sleep(.3); Image.fromarray(foto().astype('uint8')).save('/tmp/%s_%d_%s.png'%(A[2],n,WHO))
    x('keydown','shift'); click(400,300); x('keyup','shift'); t0=time.time(); last=None
    while time.time()-t0<25:
        time.sleep(1.2); w=mapa(foto())[0]; r=mapa(foto())[3]
        if r and any(math.hypot(p[0]-(r[0]+r[2])/2,p[1]-(r[1]+r[3])/2)<4 for p in w): break
    im=foto(); w,rd,g,r=mapa(im); L('salto',n,'t %.1f'%(time.time()-t0),'hp',hp(im),'vermelhos',len(rd),'cinza',len(g)); n+=1
Image.fromarray(foto().astype('uint8')).save('/tmp/%s_%d_%s.png'%(A[2],n,WHO))
