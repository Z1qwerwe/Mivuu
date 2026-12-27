"""Zeichnet alle Grafiken von Mivuu in Geraete-Pixeln (eigene Motive, keine Nintendo-Assets)."""
import math, random, os
import numpy as np, cairo
from PIL import Image, ImageFilter, ImageChops
OUT = os.path.dirname(os.path.abspath(__file__)); S = 4
names = []
def layer(w, h, draw):                       # 4x gezeichnet, dann sauber verkleinert
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, w*S, h*S); c = cairo.Context(s); c.scale(S, S); draw(c); s.flush()
    a = np.ndarray((h*S, w*S, 4), np.uint8, s.get_data()).copy()
    return Image.fromarray(a[..., [2,1,0,3]], "RGBa").resize((w, h), Image.BOX).convert("RGBA")
def rr(c, x, y, w, h, r):
    c.new_sub_path()
    for cx, cy, a in ((x+w-r,y+r,-90),(x+w-r,y+h-r,0),(x+r,y+h-r,90),(x+r,y+r,180)): c.arc(cx,cy,r,math.radians(a),math.radians(a+90))
    c.close_path()
def grad(x0,y0,x1,y1,*st):
    g = cairo.LinearGradient(x0,y0,x1,y1)
    for o, col in st: g.add_color_stop_rgba(o, *[v/255 for v in col[:3]], col[3]/255 if len(col)>3 else 1)
    return g
def over(*ims):
    o = ims[0].copy()
    for i in ims[1:]: o.alpha_composite(i)
    return o
def shadow(im, blur, dy, col, k):            # weicher farbiger Schatten der Form
    a = ImageChops.offset(im.getchannel("A"), 0, dy).filter(ImageFilter.GaussianBlur(blur)).point(lambda v: int(min(255, v*k)))
    o = Image.new("RGBA", im.size, col); o.putalpha(a); return o
def save(im, n, sheet=True):
    im.save(f"{OUT}/{n}.png"); sheet and names.append(n)
LAV = (120,118,165)
IRI = ((0,(70,214,255)),(.35,(98,140,255)),(.65,(176,108,255)),(1,(255,116,196)))
IRI2 = ((0,(255,140,190)),(.35,(190,120,255)),(.65,(96,170,255)),(1,(90,236,225)))
def cards(tag, w, h, r, b, m=10):
    W, H = w+2*m, h+2*m
    def body(c): rr(c,m,m,w,h,r); c.set_source(grad(0,m,0,m+h,(0,(255,255,255)),(1,(240,240,249)))); c.fill()
    base = layer(W,H,body)
    save(over(shadow(base,5,3,LAV,.50), shadow(base,1.2,1,LAV,.35), base), "card"+tag)
    def frame(c):
        c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
        rr(c,m,m,w,h,r); rr(c,m+b,m+b,w-2*b,h-2*b,r-b+.6); c.set_source(grad(0,m,0,m+h,(0,(255,255,255)),(1,(238,238,248)))); c.fill()
        rr(c,m+.4,m+.4,w-.8,h-.8,r-.4); c.set_line_width(.8); c.set_source_rgba(1,1,1,1); c.stroke()
        rr(c,m+b,m+b,w-2*b,h-2*b,r-b+.6); c.set_line_width(.9); c.set_source(grad(0,m,0,m+h,(0,(60,60,110,95)),(.5,(60,60,110,40)),(1,(255,255,255,150)))); c.stroke()
        rr(c,m+b+1,m+b+1,w-2*b-2,h-2*b-2,r-b); c.set_line_width(1.1); c.set_source(grad(0,m,0,m+h,(0,(255,255,255,120)),(.35,(255,255,255,20)),(1,(255,255,255,70)))); c.stroke()
    save(layer(W,H,frame), "frame"+tag)
    for n, st in (("ringA",IRI),("ringB",IRI2)):
        def ring(c): rr(c,m-1.2,m-1.2,w+2.4,h+2.4,r+1.2); c.set_line_width(3.6); c.set_source(grad(m,m,m+w,m+h,*st)); c.stroke()
        rg = layer(W,H,ring); glow = layer(W,H,lambda c:(c.rectangle(0,0,W,H),c.set_source(grad(m,m,m+w,m+h,*st)),c.fill())); glow.putalpha(rg.getchannel('A').filter(ImageFilter.GaussianBlur(3)).point(lambda v:int(min(255,v*1.1)))); save(over(glow, rg), n+tag)
cards("T",64,64,13,4); cards("W",134,64,13,4); cards("D",36,36,10,3)
# Panel hinter den Kacheln: linke Kappe, streckbare Mitte
def panel(c): rr(c,10,8,120,154,20); c.set_source(grad(0,8,0,162,(0,(255,255,255)),(.12,(249,249,253)),(1,(232,231,243)))); c.fill()
p = layer(140,172,panel); hl = layer(140,172,lambda c: (rr(c,10.7,8.7,118.6,152.6,19.3), c.set_line_width(1.4), c.set_source(grad(0,8,0,162,(0,(255,255,255)),(1,(255,255,255,190)))), c.stroke()))
p = over(shadow(p,5,2,LAV,.38), p, hl); save(p.crop((0,0,40,172)),"panelL"); save(p.crop((60,0,68,172)),"panelM"); save(p.crop((100,0,140,172)),"panelR")
# ---------------------------------------------------------------- Hintergrund unten
def bg_lines(c):
    c.rectangle(0,0,320,240); c.set_source(grad(0,0,320,240,(0,(246,247,250)),(.5,(241,242,247)),(1,(233,233,243)))); c.fill()
    for y in range(3,240,6):
        for x in range(3+(y//6%2)*3,320,6): c.arc(x,y,.62,0,7); c.set_source_rgba(.70,.71,.80,.36); c.fill()
def pill(x,w,y=5,h=25):
    def d(c): rr(c,x,y,w,h,h/2); c.set_source(grad(x,0,x+w,0,(0,(255,255,255)),(.55,(247,246,252)),(1,(226,224,241)))); c.fill()
    i = layer(320,240,d); e = layer(320,240,lambda c:(rr(c,x+.6,y+.6,w-1.2,h-1.2,h/2-.6),c.set_line_width(1.3),c.set_source_rgba(1,1,1,1),c.stroke()))
    return over(shadow(i,3.5,2,LAV,.42), i, e)
save(over(layer(320,240,bg_lines), pill(-20,112), pill(100,246)), "bottom", False)
# ---------------------------------------------------------------- Oberer Screen
def stripes(c):
    c.rectangle(0,0,400,240); c.set_source(grad(0,0,400,240,(0,(247,247,252)),(.5,(236,235,247)),(1,(222,226,245)))); c.fill()
    for x,w,a in ((-30,46,.5),(40,16,.35),(78,60,.55),(170,22,.4),(214,74,.5),(318,18,.35),(352,60,.5)):
        c.move_to(x+46,0); c.line_to(x+46+w,0); c.line_to(x+w-10,240); c.line_to(x-10,240); c.close_path(); c.set_source_rgba(1,1,1,a); c.fill()
save(layer(400,240,stripes),"top",False)
# Schleier ueber dem Artwork: hell in der Mitte und an den Raendern, damit Logo und Schrift klar stehen
yy,xx=np.mgrid[0:240,0:400].astype(np.float32)
v=.40+.24*np.exp(-((xx-200)/150)**2-((yy-108)/66)**2)+.42*np.clip((yy-120)/120,0,1)**1.5+.30*np.clip((46-yy)/46,0,1)
v+=np.where(((xx+yy*.24)//5)%2==0,.022,0)                 # feine Schraegstreifen
w=np.zeros((240,400,4),np.uint8); w[...,0]=250; w[...,1]=249; w[...,2]=255; w[...,3]=(np.clip(v,0,.93)*255).astype(np.uint8)
def tpill(w,h,m=8):
    b=layer(w+2*m,h+2*m,lambda c:(rr(c,m,m,w,h,h/2),c.set_source(grad(0,m,0,m+h,(0,(255,255,255)),(1,(236,235,247)))),c.fill()))
    e=layer(w+2*m,h+2*m,lambda c:(rr(c,m+.6,m+.6,w-1.2,h-1.2,h/2-.6),c.set_line_width(1.2),c.set_source_rgba(1,1,1,1),c.stroke())); return over(shadow(b,3.5,2,LAV,.45),b,e)
def topui(veil,look):
    q=w.copy(); q[...,:3]=veil; ui=Image.fromarray(q,"RGBA")
    for im,x,y in ((tpill(200,24),212,8),(tpill(150,40),262,192)): ui.alpha_composite(look(im).crop((0,0,min(im.width,400-x+8),im.height)),(x-8,y-8))
    return ui
save(topui((250,249,255),lambda i:i),"topui",False)
save(tpill(170,24),"trackpill")
cards("B",84,84,17,5,12)
# Avatar: kleine Kapuzen-Figur
def folk(c, hood, dark, skin, pose):
    c.set_line_cap(cairo.LINE_CAP_ROUND); X=16
    c.set_source_rgba(.35,.42,.47,.28); c.save(); c.translate(X,45); c.scale(9,2.4); c.arc(0,0,1,0,7); c.restore(); c.fill()
    c.set_line_width(4.2); c.set_source_rgb(*dark)
    l = ((-3.4,44),(3.4,44)) if pose!=1 else ((-6,42),(5,44))
    for dx,y in l: c.move_to(X+dx*.7,35); c.line_to(X+dx,y); c.stroke()
    c.set_line_width(3.8); c.set_source_rgb(*hood)
    for s in (-1,1):
        c.move_to(X+s*5,27); c.line_to(X+s*(12 if pose==2 else 9.5), 15 if pose==2 else (33 if pose==0 else 31+s*3)); c.stroke()
        c.save(); c.set_source_rgb(*skin); c.arc(X+s*(12.6 if pose==2 else 9.8), 13.6 if pose==2 else (34 if pose==0 else 32+s*3),2,0,7); c.fill(); c.restore()
    c.move_to(X-6,24); c.curve_to(X-8,39,X-6,40,X,40); c.curve_to(X+6,40,X+8,39,X+6,24); c.close_path(); c.set_source(cairo.SolidPattern(*hood)); c.fill()
    c.arc(X,15,10.4,0,7); c.set_source_rgb(*hood); c.fill()
    for s in (-1,1): c.arc(X+s*7,6.5,3.4,0,7); c.fill()                     # Kapuzen-Ohren
    c.save(); c.translate(X,16.5); c.scale(1,.9); c.arc(0,0,7.6,0,7); c.restore(); c.set_source_rgb(*skin); c.fill()
    c.set_source_rgb(.2,.18,.24)
    for s in (-1,1): c.arc(X+s*2.9,16,1.15,0,7); c.fill()
    c.set_line_width(1.1); c.arc(X,18.4,1.9 if pose!=2 else 2.3,.3,math.pi-.3); c.stroke()
    c.arc(X-4,9.5,2.6,0,7); c.set_source_rgba(1,1,1,.28); c.fill()
av=layer(32,48,lambda c: folk(c,(.45,.55,.95),(.25,.25,.45),(1,.87,.74),0)).crop((4,2,28,26)).resize((30,30),Image.LANCZOS)
disc_=layer(40,40,lambda c:(c.arc(20,20,15,0,7),c.set_source(grad(5,5,35,35,(0,(214,232,255)),(1,(236,214,255)))),c.fill()))
mask=layer(40,40,lambda c:(c.arc(20,20,14.2,0,7),c.set_source_rgb(1,1,1),c.fill())).getchannel("A")
hd=Image.new("RGBA",(40,40)); hd.paste(av,(5,7)); hd.putalpha(ImageChops.multiply(hd.getchannel("A"),mask))
ring_=layer(40,40,lambda c:(c.arc(20,20,14.6,0,7),c.set_line_width(2),c.set_source_rgb(1,1,1),c.stroke()))
save(over(disc_,ring_),"avatarbg")
save(over(disc_,hd,layer(40,40,lambda c:(c.arc(20,20,14.6,0,7),c.set_line_width(2),c.set_source_rgb(1,1,1),c.stroke()))),"avatar")
# ---------------------------------------------------------------- System-Motive (formatfuellend, pastellig)
def clear(c): c.set_operator(cairo.OPERATOR_CLEAR)
def notes(c):
    c.translate(50,50); c.rotate(-.12); rr(c,-20,-26,40,52,8); c.fill(); clear(c); c.set_line_width(4.6)
    for y,w in ((-12,22),(0,22),(12,12)): c.move_to(-11,y); c.line_to(-11+w,y); c.stroke()
def friends(c):
    c.arc(66,38,10,0,7); c.fill(); c.arc(66,72,18,math.pi,0); c.close_path(); c.fill()
    clear(c); c.arc(42,38,16.5,0,7); c.fill(); c.arc(42,80,27,math.pi,0); c.close_path(); c.fill(); c.set_operator(cairo.OPERATOR_OVER)
    c.arc(42,38,12.6,0,7); c.fill(); c.arc(42,78,22,math.pi,0); c.close_path(); c.fill()
def bell(c):
    c.move_to(26,66); c.curve_to(36,58,31,28,50,28); c.curve_to(69,28,64,58,74,66); c.close_path(); c.fill(); c.arc(50,71,7,0,math.pi); c.fill(); c.arc(50,26,5,0,7); c.fill()
def web(c):
    c.set_line_width(5); c.arc(50,50,26,0,7); c.stroke(); c.save(); c.translate(50,50); c.scale(.45,1); c.arc(0,0,26,0,7); c.restore(); c.stroke()
    for y,d in ((50,26),(37,22),(63,22)): c.move_to(50-d,y); c.line_to(50+d,y); c.stroke()
def talk(c):
    rr(c,22,27,56,37,15); c.fill(); c.move_to(36,60); c.line_to(34,77); c.line_to(53,61); c.close_path(); c.fill(); clear(c)
    for x in (37,50,63): c.arc(x,45.5,4.2,0,7); c.fill()
def cards(c):
    c.save(); c.translate(40,50); c.rotate(-.3); rr(c,-17,-25,34,50,7); c.fill(); c.restore()
    c.save(); c.translate(59,52); c.rotate(.16); clear(c); rr(c,-22,-30,44,60,10); c.fill(); c.set_operator(cairo.OPERATOR_OVER); rr(c,-18,-26,36,52,7); c.fill(); clear(c)
    c.arc(0,-8,7,0,7); c.fill(); c.arc(0,14,11.5,math.pi,0); c.close_path(); c.fill(); c.restore()
def symbol(size,fn,st):                      # weisses Symbol als Maske, darunter der Verlauf
    k=size/100
    m=layer(size,size,lambda c:(c.scale(k,k),c.set_line_cap(cairo.LINE_CAP_ROUND),c.set_source_rgb(1,1,1),fn(c))).getchannel("A")
    g=layer(size,size,lambda c:(c.rectangle(0,0,size,size),c.set_source(grad(size*.2,size*.2,size*.8,size*.8,*st)),c.fill())); g.putalpha(m)
    bg=layer(size,size,lambda c:(c.rectangle(0,0,size,size),c.set_source(grad(0,0,size,size,(0,(252,252,255)),(1,(229,227,243)))),c.fill()))
    return over(bg,g)
for n,a,b,fn in (("notes",(255,186,92),(255,112,120),notes),("friends",(255,132,160),(196,96,240),friends),("news",(70,206,255),(92,120,255),bell),("web",(104,140,255),(170,96,250),web),("miiverse",(80,220,170),(60,170,240),talk),("carduu",(255,170,80),(236,84,190),cards)):
    save(symbol(96,fn,((0,a),(1,b))),"sys_"+n); save(symbol(30,fn,((0,a),(1,b))),"sml_"+n)
# ---------------------------------------------------------------- Musik-Widget und Kleinteile
def disc(c):
    c.rectangle(0,0,56,56); c.set_source(grad(0,0,56,56,(0,(190,170,255)),(.5,(255,170,214)),(1,(255,206,160)))); c.fill()
    for q,al in ((30,.16),(22,.18),(14,.22)): c.arc(28,28,q,0,7); c.set_source_rgba(1,1,1,al); c.fill()
    c.set_source_rgb(1,1,1); c.set_line_width(3); c.move_to(24,37); c.line_to(24,19); c.line_to(37,16); c.line_to(37,34); c.stroke()
    for x,y in ((20.5,37.5),(33.5,34.5)): c.save(); c.translate(x,y); c.scale(5,3.9); c.arc(0,0,1,0,7); c.restore(); c.fill()
save(layer(56,56,disc),"disc")
def btn(w,h):
    b=layer(w+8,h+8,lambda c:(rr(c,4,4,w,h,h/2),c.set_source(grad(0,4,0,4+h,(0,(255,255,255)),(1,(231,231,243)))),c.fill())); return over(shadow(b,2,1,LAV,.6),b)
save(btn(30,18),"button"); save(btn(104,18),"tag")
INK=(.29,.29,.34)
save(layer(12,12,lambda c:(c.set_source_rgb(*INK),c.set_line_join(cairo.LINE_JOIN_ROUND),c.set_line_width(1.6),c.move_to(3,2),c.line_to(10,6),c.line_to(3,10),c.close_path(),c.fill_preserve(),c.stroke())),"play")
save(layer(12,12,lambda c:(c.set_source_rgb(*INK),rr(c,2,1.5,3,9,1),rr(c,7,1.5,3,9,1),c.fill())),"pause")
save(layer(12,12,lambda c:(c.set_source_rgb(*INK),c.move_to(1.5,1.5),c.line_to(8,6),c.line_to(1.5,10.5),c.close_path(),c.fill(),rr(c,8.4,1.5,2.2,9,.8),c.fill())),"next")
def ab(c):
    c.arc(7,7,5.7,0,7); c.set_line_width(1.5); c.set_source_rgb(*INK); c.stroke(); c.set_line_width(1.4); c.set_line_join(cairo.LINE_JOIN_ROUND); c.move_to(4.6,9.8); c.line_to(7,4); c.line_to(9.4,9.8); c.stroke(); c.move_to(5.5,8); c.line_to(8.5,8); c.stroke()
save(layer(14,14,ab),"abtn")
def sheet_(c): rr(c,12,10,236,120,18); c.set_source(grad(0,10,0,130,(0,(255,255,255)),(1,(240,239,249)))); c.fill()
b=layer(260,142,sheet_); b=over(shadow(b,6,3,LAV,.75),b); save(b.crop((0,0,260,40)),"menuT"); save(b.crop((0,60,260,68)),"menuM"); save(b.crop((0,102,260,142)),"menuB")
def hl(c): rr(c,3,3,214,22,11); c.set_source(grad(3,0,217,0,(0,(196,232,255)),(.5,(216,212,255)),(1,(255,214,238)))); c.fill()
b=layer(220,28,hl); save(over(shadow(b,1.5,1,LAV,.5),b),"hilite")
def key(l):
    def d(c):
        c.arc(8,8,6.6,0,7); c.set_source_rgb(*INK); c.fill(); c.set_source_rgb(1,1,1); c.set_line_width(1.5); c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND)
        P={"A":((5.6,10.8),(8,5),(10.4,10.8)),"X":((5.8,5.4),(10.2,10.6)),"Y":((5.8,5.2),(8,8),(10.2,5.2)),"B":((6.3,5.2),(6.3,10.8))}[l]
        c.move_to(*P[0]); [c.line_to(*q) for q in P[1:]]; c.stroke()
        if l=="A": c.move_to(6.6,9.2); c.line_to(9.4,9.2); c.stroke()
        if l=="X": c.move_to(10.2,5.4); c.line_to(5.8,10.6); c.stroke()
        if l=="Y": c.move_to(8,8); c.line_to(8,10.9); c.stroke()
        if l=="B": c.move_to(6.3,5.2); c.curve_to(10.4,5,10.2,8,6.3,7.9); c.curve_to(11,7.8,10.8,11,6.3,10.8); c.stroke()
    return layer(16,16,d)
for l in "ABXY": save(key(l),"key"+l)
for q in range(4):
    def wifi(c,q=q):
        c.set_line_width(1.9); c.set_line_cap(cairo.LINE_CAP_ROUND)
        for i,r in enumerate((0,4.2,7.8)):
            c.set_source_rgba(*INK,1 if i<q else .22)
            if not r: c.arc(9,13,1.5,0,7); c.fill()
            else: c.arc(9,13,r,math.radians(-135),math.radians(-45)); c.stroke()
    save(layer(18,16,wifi),f"wifi{q}")
def clockbg(c): c.rectangle(0,0,126,56); c.set_source(grad(0,0,126,56,(0,(200,236,255)),(.5,(222,214,255)),(1,(255,216,236)))); c.fill(); [(c.arc(x,y,r,0,7),c.set_source_rgba(1,1,1,.22),c.fill()) for x,y,r in ((108,4,34),(12,60,30))]
save(layer(126,56,clockbg),"clockbg")
def foot(c):
    for dx,dy,k in ((0,6,1),(15,-1,1)):
        c.save(); c.translate(9+dx,15+dy); c.rotate(.18); c.scale(4.6,7); c.arc(0,0,1,0,7); c.restore(); c.fill(); c.arc(7.4+dx,26.2+dy,3.4,0,7); c.fill()
m=layer(34,38,lambda c:(c.set_source_rgb(1,1,1),foot(c))).getchannel("A"); g=layer(34,38,lambda c:(c.rectangle(0,0,34,38),c.set_source(grad(0,0,34,38,(0,(80,214,190)),(1,(80,150,255)))),c.fill())); g.putalpha(m); save(g,"foot")
save(layer(24,24,lambda c:(c.set_source_rgb(.60,.58,.78),c.set_line_width(3),c.set_line_cap(cairo.LINE_CAP_ROUND),c.move_to(12,4),c.line_to(12,20),c.move_to(4,12),c.line_to(20,12),c.stroke())),"plus")
# --- Kachelgroesse: viele kleine oder eine grosse Kachel
def sizebtn(big):
    k=btn(28,20); w,h=k.size
    def g(c):
        c.set_source_rgb(*INK)
        for x,y,q in ([(-6,-6,12)] if big else [(-6.5+a*4.7,-6.5+b*4.7,3.6) for a in range(3) for b in range(3)]): rr(c,w/2+x,h/2+y,q,q,3 if big else 1.1); c.fill()
    return over(k,layer(w,h,g))
save(sizebtn(0),"smaller"); save(sizebtn(1),"bigger")
# --- Akku: Huelle, Fuellungen (werden je nach Stand abgeschnitten), Blitz
def batt(c):
    rr(c,1.8,1.8,26.4,12.4,4.6); c.set_source_rgba(*INK,.06); c.fill_preserve(); c.set_source_rgb(*INK); c.set_line_width(1.5); c.stroke()
    c.arc(29.4,8,2.6,-math.pi/2,math.pi/2); c.close_path(); c.fill()
save(layer(32,16,batt),"battery")
def batfill(*st): return layer(22,8,lambda c:(rr(c,0,0,22,8,2.6),c.set_source(grad(0,0,0,8,*st)),c.fill()))
save(batfill((0,(128,232,160)),(1,(52,190,128))),"batgreen"); save(batfill((0,(255,146,146)),(1,(240,70,96))),"batred")
def batbolt(c):
    [c.line_to(x,y) for x,y in ((7.6,1.6),(2.4,9),(5.6,9),(4.6,14.4),(9.8,7),(6.5,7))]; c.close_path(); c.set_line_join(cairo.LINE_JOIN_ROUND)
    c.set_source_rgb(.227,.227,.282); c.set_line_width(2.6); c.stroke_preserve(); c.set_source_rgb(1,1,1); c.fill()
save(layer(12,16,batbolt),"batbolt")
# --- Listenzeilen, Ordner-Symbole
def rowbg(c): rr(c,8,5,284,30,11); c.set_source(grad(0,5,0,35,(0,(255,255,255)),(1,(243,242,250)))); c.fill()
b=layer(300,42,rowbg); save(over(shadow(b,2.2,1,LAV,.45),b),"row")
def rowhi(c): rr(c,8,5,284,30,11); c.set_source(grad(8,0,292,0,(0,(190,228,255)),(.5,(214,210,255)),(1,(255,212,238)))); c.fill()
b=layer(300,42,rowhi); save(over(shadow(b,2.6,1,LAV,.6),b),"rowsel")
def star(c):
    for i in range(10): a=-math.pi/2+i*math.pi/5; r=34 if i%2==0 else 15; c.line_to(50+r*math.cos(a),52+r*math.sin(a))
    c.close_path(); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_width(8); c.stroke_preserve(); c.fill()
def heart(c): c.move_to(50,82); c.curve_to(6,52,16,18,36,20); c.curve_to(45,21,50,30,50,33); c.curve_to(50,30,55,21,64,20); c.curve_to(84,18,94,52,50,82); c.fill()
def bolt(c): [c.line_to(x,y) for x,y in ((56,12),(24,54),(46,54),(40,88),(76,42),(53,42))]; c.close_path(); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_width(6); c.stroke_preserve(); c.fill()
def pad(c):
    rr(c,12,30,76,42,21); c.fill(); clear(c); rr(c,24,47,20,7,2); c.fill(); rr(c,30.5,40.5,7,20,2); c.fill()
    for x,y in ((64,56),(73,46)): c.arc(x,y,5,0,7); c.fill()
def crown(c): [c.line_to(x,y) for x,y in ((16,34),(34,50),(50,24),(66,50),(84,34),(76,74),(24,74))]; c.close_path(); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_width(7); c.stroke_preserve(); c.fill()
def leaf(c): c.move_to(20,80); c.curve_to(10,30,50,16,84,18); c.curve_to(86,56,64,88,26,74); c.close_path(); c.fill(); clear(c); c.set_line_width(4.5); c.move_to(24,78); c.curve_to(36,58,50,46,66,36); c.stroke()
def flame(c): c.move_to(52,10); c.curve_to(56,34,82,42,76,66); c.curve_to(72,88,28,90,24,64); c.curve_to(22,50,34,46,36,32); c.curve_to(44,38,46,46,46,46); c.curve_to(54,36,54,22,52,10); c.fill()
def gem(c): [c.line_to(x,y) for x,y in ((30,22),(70,22),(88,44),(50,84),(12,44))]; c.close_path(); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_width(5); c.stroke_preserve(); c.fill(); clear(c); c.set_line_width(4); c.move_to(14,45); c.line_to(86,45); c.stroke()
FS=((star,(255,206,84),(255,140,90)),(heart,(255,130,160),(240,80,130)),(bolt,(255,220,90),(255,150,60)),(pad,(110,150,255),(170,100,250)),(crown,(255,214,110),(240,160,60)),(leaf,(120,226,150),(50,180,150)),(flame,(255,170,90),(245,80,90)),(gem,(110,220,255),(90,130,255)))
for i,(fn,a_,b_) in enumerate(FS):
    m=layer(48,48,lambda c:(c.scale(.48,.48),c.set_line_cap(cairo.LINE_CAP_ROUND),c.set_source_rgb(1,1,1),fn(c))).getchannel("A")
    g=layer(48,48,lambda c:(c.rectangle(0,0,48,48),c.set_source(grad(8,6,40,44,(0,a_),(1,b_))),c.fill())); g.putalpha(m); save(g,f"fold{i}")
# --- Steckplatz: Kachel in Form einer Spielkarte. cartbg liegt unter dem Cover (leeres Fenster), cart als Rahmen darueber.
def cart(tag, w, m=10):
    k=w/64; W=w+2*m
    def body(c): rr(c,0,0,64,64,12)
    def window(c,g=0): rr(c,9-g,13-g,46+2*g,46+2*g,7+g*.7)
    def place(fn): return layer(W,W,lambda c:(c.translate(m,m),c.scale(k,k),fn(c)))
    def fill(c): c.set_source(grad(0,0,64,64,(0,(128,186,255)),(.55,(150,150,250)),(1,(190,136,246))))
    def base(c): c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD); body(c); fill(c); c.fill()
    def slot(c):                                    # vertieftes Fenster mit kleiner Karte als Zeichen
        window(c); c.set_source(grad(0,13,0,59,(0,(52,46,96)),(1,(84,76,140)))); c.fill()
        c.set_source_rgba(1,1,1,.42); c.set_line_width(2.4); c.set_line_join(cairo.LINE_JOIN_ROUND)
        c.move_to(23,27); c.line_to(37,27); c.line_to(41,31); c.line_to(41,47); c.line_to(23,47); c.close_path(); c.stroke()
        rr(c,27,36,10,7,1.6); c.fill()
    hole=place(lambda c:(body(c),c.fill(),clear(c),c.arc(32,-6,10,0,7),c.fill())).getchannel("A")   # Griffmulde oben
    b=place(base); b.putalpha(ImageChops.multiply(b.getchannel("A"),hole)); save(over(shadow(b,5,3,LAV,.50),shadow(b,1.2,1,LAV,.35),b,place(slot)),"cartbg"+tag)
    def frame(c):
        c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD); body(c); window(c); fill(c); c.fill()
        c.set_line_width(1.2); c.set_source(grad(0,0,0,64,(0,(255,255,255,190)),(.5,(255,255,255,60)),(1,(255,255,255,20)))); rr(c,.8,.8,62.4,62.4,11.4); c.save(); c.clip_preserve(); c.restore(); c.stroke()
        window(c,.4); c.set_line_width(1.1); c.set_source(grad(0,13,0,59,(0,(40,30,90,150)),(1,(255,255,255,140)))); c.stroke()
        c.set_source_rgba(1,1,1,.62)
        for x in (11,15,19,43,47,51): rr(c,x,5,2,5,1); c.fill()   # Rillen
    f=place(frame)
    f.putalpha(ImageChops.multiply(f.getchannel("A"),hole)); save(f,"cart"+tag)
cart("T",64); cart("B",84,12)
ic=over(layer(48,48,lambda c:(c.rectangle(0,0,48,48),c.set_source(grad(0,0,48,48,(0,(250,250,254)),(1,(222,220,240)))),c.fill())),layer(48,48,lambda c:[(rr(c,x,y,14,14,4),c.set_source(grad(8,8,40,40,*IRI)),c.fill()) for x,y in ((9,9),(25,9),(9,25),(25,25))]))
save(ic,"icon",False)
# ---------------------------------------------------------------- Dark Mode: neutrale Toene umrechnen, Farben behalten
def dark(im):
    a=np.asarray(im.convert("RGBA")).astype(np.float32); rgb=a[...,:3]; mx=rgb.max(-1); mn=rgb.min(-1); L=rgb.mean(-1)
    sat=(mx-mn)/np.maximum(mx,1)
    card=np.interp(L,[0,100,200,225,241,255],[238,226,120,24,38,60])       # dunkle Schrift wird hell, helle Flaechen dunkel
    neutral=np.stack([card*.93,card*.93,np.minimum(card*1.16,255)],-1)
    keep=np.clip((sat-.16)/.14,0,1)[...,None]
    out=neutral*(1-keep)+rgb*keep
    sh=((np.abs(rgb-np.array(LAV)).max(-1)<26)|((a[...,3]<215)&(L<205)&(sat<.35)))[...,None]; out=np.where(sh,np.array([6,6,14]),out)
    a[...,:3]=np.clip(out,0,255); return Image.fromarray(a.astype(np.uint8),"RGBA")
os.makedirs(f"{OUT}/dark",exist_ok=True)
SOFT_=("clockbg","disc","hilite","rowsel")                              # Pastellflaechen kraeftiger abdunkeln
for n in names+["top","bottom","topui"]:
    im=Image.open(f"{OUT}/{n}.png").convert("RGBA")
    if n in SOFT_:
        a=np.asarray(im).astype(np.float32).copy(); a[...,:3]=np.clip((a[...,:3]-170)*1.25+48,20,190); d=Image.fromarray(a.astype(np.uint8),"RGBA")
    elif n in ("avatar","batbolt") or n.startswith("cart"): d=im
    elif n=="topui": d=topui((20,20,32),dark)
    elif n=="battery": d=Image.new("RGBA",im.size,(226,226,240)); d.putalpha(im.getchannel("A"))   # dark() wuerde die Kanten ausfransen
    else: d=dark(im)
    d.save(f"{OUT}/dark/{n}.png")
for d in ("","dark/"): open(f"{OUT}/{d}sheet.t3s","w").write("--atlas -f rgba8888 -z auto --border transparent\n"+"".join(n+".png\n" for n in names))
