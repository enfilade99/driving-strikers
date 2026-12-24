import numpy as np,subprocess,sys,re,bisect
f=sys.argv[1]; elf=sys.argv[2]; top=int(sys.argv[3]) if len(sys.argv)>3 else 45
d=np.fromfile(f+'.bin','<u4').reshape(2,-1).astype('u8')
syms=[]
for l in subprocess.run(['sh4-linux-gnu-nm','-C','--defined-only',elf],capture_output=True,text=True).stdout.splitlines():
    m=re.match(r'([0-9a-f]{8}) [tTwWvV] (.*)',l)
    if m: syms.append((int(m[1],16),m[2]))
syms=sorted(set(syms)); addr=np.array([s[0] for s in syms]); 
idx=(addr&0xffffff)>>1
cc=np.r_[0,np.cumsum(d[0])]; cn=np.r_[0,np.cumsum(d[1])]
# frames: calls of glKosSwapBuffers entry
def ent(n):
    for a,s in syms:
        if s.split('(')[0]==n or s.lstrip('_')==n: return int(d[1][(a&0xffffff)>>1])
    return 0
fr=[int(d[1][(a&0xffffff)>>1]) for a,s in syms if 'Application9run_frame' in s or 'Application::run_frame' in s or s.endswith('11Application9run_frameEv')]; fr=(fr or [1])[0] or 1
print('frames',fr,'total ms/frame %.2f'%(cc[-1]/fr/200e3))
ends=np.r_[idx[1:],idx[-1]+2]
rows=[((cc[e]-cc[i])/fr/200e3,(cn[e]-cn[i])/fr,d[1][i]/fr,s[1]) for i,e,s in zip(idx,ends,syms) if cc[e]>cc[i]]
for r in sorted(rows,reverse=True)[:top]: print('%6.3f ms %8.0f ins %8.1f calls  %s'%(r[0],r[1],r[2],r[3][:110]))
