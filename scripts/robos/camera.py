# mede quanto o mundo anda na tela quando o lider anda (dx,dy) : camera segue?
import subprocess,sys,time,io,os
import numpy as np
from PIL import Image
D,OX,OY=(':20',113,33) if sys.argv[1]=='original' else (':21',0,0); os.environ['DISPLAY']=D
def foto():
    b=subprocess.run(['import','-window','root','-crop','800x600+%d+%d'%(OX,OY),'+repage','png:-'],capture_output=True).stdout
    return np.asarray(Image.open(io.BytesIO(b)).convert('L')).astype(float)
def sh(a,b):
    A=a[0:470]-a[0:470].mean(); B=b[0:470]-b[0:470].mean(); f=np.fft.ifft2(np.fft.fft2(A)*np.conj(np.fft.fft2(B))).real; y,x=np.unravel_index(f.argmax(),f.shape); return (x if x<400 else x-800, y if y<235 else y-470)
p=foto(); Image.fromarray(p.astype('uint8')).save('/tmp/c_%s_0.png'%sys.argv[1])
for k,(x,y) in enumerate(eval(sys.argv[2])):
    for c in (['mousemove',str(OX+x),str(OY+y)],['mousedown','1'],['mouseup','1']): subprocess.run(['xdotool',*c]); time.sleep(.15)
    subprocess.run(['xdotool','mousemove',str(OX+400),str(OY+235)])
    for t in (0.5,1,2.5):
        time.sleep(t if t<1 else 1 if t==1 else 1.5); q=foto(); print(k,(x,y),'t',t,'mundo andou',sh(p,q))
    p=q
Image.fromarray(p.astype('uint8')).save('/tmp/c_%s_1.png'%sys.argv[1])
