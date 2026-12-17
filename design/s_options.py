import sys; sys.path.insert(0,'.')
from intro_model import frame_image
from PIL import Image, ImageDraw
L={'.':0,'#':255,'+':90,'o':150}
OPT={
 "A":[
  "........",
  ".######+",
  "##......",
  "+######.",
  ".######+",
  "......##",
  "+######.",
  "........"],
 "B":[
  ".######+",
  "########",
  "##......",
  "+######.",
  ".######+",
  "......##",
  "########",
  "+######."],
 "C":[
  "........",
  "...#####",
  "..##....",
  "..#####.",
  ".#####..",
  "....##..",
  "#####...",
  "........"],
 "D":[
  "..######",
  ".#######",
  ".##.....",
  ".######.",
  ".######.",
  ".....##.",
  "#######.",
  "######.."],
}
cell=30; W=8*cell+cell
sheet=Image.new("RGB",(len(OPT)*(W+20)+20, W+60),(30,30,34)); d=ImageDraw.Draw(sheet)
for k,(name,rows) in enumerate(OPT.items()):
    px=[(L[c],L[c],L[c]) for r in rows for c in r]
    sheet.paste(frame_image(px,cell=cell),(20+k*(W+20),20))
    d.text((20+k*(W+20)+W//2-4,W+30),name,fill=(230,230,230))
sheet.save("s_options.png"); print("ok")
