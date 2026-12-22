import sys
steps=[]; f=[5]
def adv(n=3): f[0]+=n
def shot(n): steps.append((f[0],'T_SHOT',0,0,n)); adv()
def click(x,y):
    steps.append((f[0],'T_MOVE',x,y,'')); adv(2); steps.append((f[0],'T_DOWN',x,y,'')); adv(2); steps.append((f[0],'T_UP',x,y,'')); adv(2)
def typ(s): steps.append((f[0],'T_TYPE',0,0,s)); adv(4)
def key(k,m=0): steps.append((f[0],'T_KEYM',k,m,'')); adv()
def drag(pts):
    steps.append((f[0],'T_MOVE',pts[0][0],pts[0][1],'')); adv(2)
    steps.append((f[0],'T_DOWN',pts[0][0],pts[0][1],'')); adv(2)
    for p in pts[1:]: steps.append((f[0],'T_MOVE',p[0],p[1],'')); adv(2)
    steps.append((f[0],'T_UP',pts[-1][0],pts[-1][1],'')); adv(2)
S=int(sys.argv[1]) if len(sys.argv)>1 else 1
icon=lambda i:(16*S+30*S, (14+84*i)*S+22*S)
shot('01_desktop')
typ("Merhaba ABRA OS!\nTürkçe: çğıöşü ÇĞİÖŞÜ iı İI\n"); key(ord('a'),2); shot('02_notepad'); key(ord('c'),2)
click(*icon(1)); typ("12*3+4="); shot('03_calc')
click(*icon(2)); drag([(450*S,250*S),(480*S,290*S),(540*S,300*S),(600*S,260*S)]); shot('04_paint')
click(*icon(3)); typ("yardim\nhesapla (2+3)*4\nbilgi\nkaydet NOT.TXT selam dünya\nls\noku not.txt\n"); shot('05_term')
click(*icon(6)); shot('06_settings')
click(*icon(5)); key(0x104); adv(12); shot('07_snake')
click(*icon(4)); shot('08_files')
click(*icon(7)); shot('09_system')
click(130,36)
def rclick(x,y):
    steps.append((f[0],'T_MOVE',x,y,'')); adv(2); steps.append((f[0],'T_RBTN',x,y,'')); adv(2); steps.append((f[0],'T_UP',x,y,'')); adv(2)
click(314,190); rclick(560,400); click(450,300); shot('09b_mines')
tx=(306+100)*S; ty=234*S
click(tx,ty); click(tx,ty); shot('10_maxed')
drag([(tx,ty),(tx+50*S,ty+60*S)]); shot('11_dragged')
steps.append((f[0],'T_END',0,0,''))
out="static Step script[] = {\n"
for (fr,t,a,b,s) in steps:
    out+=' {%d, %s, %d, %d, "%s"},\n'%(fr,t,a,b,s.replace('\n','\\n').replace('"','\\"'))
out+="};\n"
open('host/script.h','w').write(out)
