#!/usr/bin/env python3
"""Generate the original NS2xN64 Prism 64 KaiHEN tile."""
from pathlib import Path
from math import hypot
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

root=Path(__file__).resolve().parents[1]
font=root/"assets/fonts/OpenSans-Semibold.ttf"
n=512
bg=Image.new("RGB",(n,n))
p=bg.load()
for y in range(n):
    for x in range(n):
        glow=max(0,1-hypot(x-373,(y-90)*1.3)/530)
        p[x,y]=(round(12+29*glow),round(9+15*glow),round(29+67*glow))
d=ImageDraw.Draw(bg)
d.rounded_rectangle((36,36,476,476),radius=81,fill=(28,19,58),outline=(116,86,203),width=4)
d.rounded_rectangle((43,43,469,469),radius=74,outline=(57,45,103),width=2)
d.arc((46,45,466,465),204,278,fill=(172,132,236),width=2)

face=Image.new("L",(n,n))
fd=ImageDraw.Draw(face)
f=ImageFont.truetype(str(font),260)
box=fd.textbbox((0,0),"64",font=f,stroke_width=5)
fd.text((244-(box[2]+box[0])/2,242-(box[3]+box[1])/2),"64",font=f,fill=255,stroke_width=5,stroke_fill=255)

shadow=ImageChops.offset(face,18,24).filter(ImageFilter.GaussianBlur(12))
bg.paste((7,4,20),(0,0),shadow)
for step in range(25,1,-1):
    edge=ImageChops.offset(face,round(step*.72),step)
    t=step/25
    tone=(int(87+38*t),int(53+122*t),int(166+41*t))
    bg.paste(tone,(0,0),edge)

gradient=Image.new("RGB",(n,n))
g=gradient.load()
for y in range(n):
    for x in range(n):
        t=max(0,min(1,(y-135)/230))
        diagonal=(x-y)/512
        g[x,y]=(int(242-92*t+6*diagonal),int(233-121*t+8*diagonal),int(255-19*t))
gd=ImageDraw.Draw(gradient)
gd.polygon([(0,237),(510,144),(510,178),(0,331)],fill=(190,154,252))
gd.polygon([(0,124),(511,0),(511,106),(0,211)],fill=(247,235,255))
gd.polygon([(244,375),(512,226),(512,340),(335,400)],fill=(145,105,229))
bg.paste(gradient,(0,0),face)
rim=ImageChops.subtract(face,ImageChops.offset(face,2,3))
bg.paste((212,255,243),(0,0),rim)
d=ImageDraw.Draw(bg)
d.rounded_rectangle((169,392,343,398),radius=3,fill=(126,242,212))
d.text((256,419),"NS2xN64",font=ImageFont.truetype(str(font),29),fill=(234,222,255),anchor="mt")
result=bg.resize((256,256),Image.Resampling.LANCZOS)
result.save(root/"assets/icon.jpg",quality=95,subsampling=0,optimize=True)
