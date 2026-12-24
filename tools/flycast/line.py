# per-instruction hot spots of one function: line.py PROF ELF SYMBOL [n]
import numpy as np,subprocess,sys,re
d=np.fromfile(sys.argv[1]+'.bin','<u4').reshape(2,-1).astype('u8');n=int(sys.argv[4]) if len(sys.argv)>4 else 30
o=subprocess.run(['sh4-linux-gnu-objdump','-d','--no-show-raw-insn','--disassemble='+sys.argv[3],sys.argv[2]],capture_output=True,text=True).stdout.splitlines()
L=[]
for l in o:
    m=re.match(r'\s*([0-9a-f]{8}):\s*(.*)',l)
    if m: a=int(m[1],16);i=(a&0xffffff)>>1;L.append((int(d[0][i]),int(d[1][i]),a,m[2]))
t=sum(x[0] for x in L);print('total ms',t/200e3)
for x in sorted(L,reverse=True)[:n]: print('%5.1f%% n=%d %x %s'%(100*x[0]/t,x[1],x[2],x[3]))
