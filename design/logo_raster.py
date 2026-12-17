# Rasterize the SEIRO symbol (two polygons from SEIRO_Symbol_*.svg) onto an 8x8 grid.
from PIL import Image, ImageDraw
TOP = [(264,48),(617,48),(508,155),(285,155),(161,269),(116,186)]
BOT = [(40,399),(154,291),(378,291),(497,178),(544,260),(398,399)]
def raster(scale, ox, oy, ss=64):
    W=8*ss; img=Image.new('L',(W,W),0); d=ImageDraw.Draw(img)
    for poly in (TOP,BOT):
        d.polygon([((x-40)*scale*ss+ox*ss,(y-48)*scale*ss+oy*ss) for x,y in poly], fill=255)
    small=img.resize((8,8),Image.BOX)
    return [[small.getpixel((x,y)) for x in range(8)] for y in range(8)]
def show(g,title):
    print(title)
    for row in g: print(' '.join('%3d'%v for v in row))
for w in (8.0, 7.6, 8.6):
    s=w/577; h=351*s
    g=raster(s,(8-w)/2,(8-h)/2); show(g,f'width {w:.1f}px height {h:.2f}px')
