import os, re, sys, struct, numpy as np
from PIL import Image, ImageDraw, ImageFont
# Animation count comes from the firmware source of truth (anim_pack.h) so the
# preview never drifts when new animations are added to the AnimId enum.
_HDR=os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","firmware","idf","main","anim_pack.h")
def _anim_count():
    s=open(_HDR,encoding="utf-8").read()
    m=re.search(r"AN_COUNT\s*=\s*(\d+)",s)
    if m: return int(m.group(1))
    body=s.split("enum AnimId",1)[1].split("};",1)[0]
    return len([i for i in re.findall(r"\bAN_[A-Z0-9]+\b",body) if i not in ("AN_NONE","AN_COUNT")])
NAN=_anim_count()
os.makedirs("preview",exist_ok=True)
d=open(sys.argv[1],'rb').read(); R=8+8192; N=len(d)//R
fr=[(struct.unpack_from('<ii',d,i*R), np.frombuffer(d,np.uint8,8192,i*R+8).reshape(64,128)) for i in range(N)]
NAMES=["scan","loading","wifi","heartbeat","dizzy","glitch","sleep","stars","peek","clock","alarm"]
RO=["SCAN - cand face poza (ce vezi?)","LOADING - asteapta raspunsul AI","WIFI - conectare WiFi","HEARTBEAT - te iubesc / bravo","DIZZY - erori API repetate / limita",
 "GLITCH - pica WiFi / cheie respinsa","SLEEP - noapte / nimeni 10 min (CRT off)","STARS - setari salvate / felicitari","PEEK - s-a intors cineva (camera)","CLOCK - cat e ceasul","ALARM - timer / alarma expirata",
 "MIC - te asculta (dupa Hi ESP)","PING - tocmai a auzit Hi ESP","IDEA - am o idee","MUSIC - canta / muzica / danseaza","CONFETTI - la multi ani / petrecere","HOURGLASS - timer pornit","GEARS - mod setup","BORED - 4 min fara nimeni",
 "RAIN - ploua / vreme rea","WAVE - salut / buna","COUNTDOWN - ultimele 3 secunde din timer"]
S=3
def im(f):
    a=np.where(f[...,None]>0,np.array([215,238,255],np.uint8),np.array([0,0,8],np.uint8)).astype(np.uint8)
    return Image.fromarray(a).resize((128*S,64*S),Image.NEAREST)
try: F=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",13)
except: F=ImageFont.load_default()
by={i:[(t,f) for (a,t),f in fr if a==i] for i in range(NAN)}
# gif: all animations in sequence with caption
frames=[]
for i in range(NAN):
    fs=by[i]
    for k in range(0,len(fs),2):
        t,f=fs[k]; c=Image.new("RGB",(128*S,64*S+26),(14,17,20)); c.paste(im(f),(0,0))
        ImageDraw.Draw(c).text((6,64*S+5),"%d/%d  %s   %.1fs"%(i+1,NAN,RO[i],t/1000),fill=(160,215,195),font=F); frames.append(c)
frames[0].save("preview/anim_pack.gif",save_all=True,append_images=frames[1:],duration=50,loop=0,optimize=True)
# sheet: each anim a row of 6 frames
cols=6; W,H=128*2,64*2; PAD=18
sh=Image.new("RGB",(cols*(W+6),NAN*(H+PAD+4)),(14,17,20)); dr=ImageDraw.Draw(sh)
for i in range(NAN):
    fs=by[i]; idx=np.linspace(0,len(fs)-1,cols).astype(int)
    dr.text((4,i*(H+PAD+4)+2),RO[i],fill=(160,215,195),font=F)
    for c,k in enumerate(idx):
        sh.paste(im(fs[k][1]).resize((W,H),Image.NEAREST),(c*(W+6),i*(H+PAD+4)+PAD))
sh.save("preview/anim_sheet.png"); print(sh.size,len(frames))
