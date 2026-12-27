"""Render the launcher emblem at platform-specific sizes."""
from pathlib import Path
from PIL import Image, ImageDraw
import math

ROOT = Path(__file__).resolve().parents[1]
image = Image.new("RGB", (512, 512), "#b67154")
pen = ImageDraw.Draw(image)
for inset in (36, 47):
    pen.rounded_rectangle((inset,inset,512-inset,512-inset),radius=49,outline="#dfad8b",width=3)
for path in [[(110,135),(340,135),(340,220)],[(110,229),(225,229),(225,367),(387,367)]]:
    for offset,color in [(9,"#8f513e"),(0,"#ffe5bc")]:
        pen.line([(x,y+offset) for x,y in path],fill=color,width=22,joint="curve")
pen.ellipse((337,251,417,331),fill="#714b3c")
pen.ellipse((344,255,410,321),fill="#526856",outline="#c5d2a5",width=6)
for y in range(273,369):
    for x in range(82,178):
        nx,ny=(x-130)/48,(y-321)/48
        if nx*nx+ny*ny>=1: continue
        z=math.sqrt(1-nx*nx-ny*ny)
        light=max(0,(-nx-ny+z)*0.57)
        c=int(78+160*light)
        image.putpixel((x,y),(c,min(255,c+4),min(255,c+3)))
image.save(ROOT/"art/icon.png")
for name,size in {"Icon":57,"Icon@2x":114,"Icon-72":72,"Icon-72@2x":144,"Icon-60@2x":120,"Icon-60@3x":180,"Icon-76":76,"Icon-76@2x":152,"Icon-83.5@2x":167,"Icon-Small":29,"Icon-Small@2x":58,"Icon-Small@3x":87,"Icon-Small-40":40,"Icon-Small-40@2x":80,"Icon-Small-40@3x":120,"Icon-Small-50":50,"Icon-Small-50@2x":100}.items():
    dest=ROOT/"build/ios-icons"
    dest.mkdir(parents=True,exist_ok=True)
    image.resize((size,size),Image.Resampling.LANCZOS).save(dest/(name+".png"))

