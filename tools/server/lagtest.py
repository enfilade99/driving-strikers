#!/usr/bin/env python3
"""lagtest.py ONE_WAY_MS JITTER_MS LOSS% SECONDS [players] : server + test players through a bad connection"""
import subprocess,sys,os,threading,socket,time,random,heapq,re,statistics as st
lag,jit,loss,secs=map(float,sys.argv[1:5]); n=int(sys.argv[5]) if len(sys.argv)>5 else 1
G='/home/claude/srv'; env=dict(os.environ,HOME=G+'/home',LD_LIBRARY_PATH='/home/claude/simlinux/build/simulant'); exe='/home/claude/dslinux/build/driving-strikers'
srv=subprocess.Popen([exe,'--dc99-port','30140'],cwd=G,env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=open("/tmp/srv.err","w"),text=True,bufsize=1)
def wait(p,w):
    for l in p.stdout:
        if w in l: return l
wait(srv,'DC99 READY')
q=[];cv=threading.Condition()
def later(sock,data,to):
    if random.random()*100<loss: return
    t=time.time()+(lag+random.expovariate(1/jit) if jit else lag)/1000
    with cv: heapq.heappush(q,(t,random.random(),sock,data,to)); cv.notify()
def pump():
    while True:
        with cv:
            while not q or q[0][0]>time.time(): cv.wait(max(0.0005,q[0][0]-time.time()) if q else None)
            _,_,s,d,to=heapq.heappop(q)
        s.sendto(d,to)
threading.Thread(target=pump,daemon=True).start()
front=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); front.bind(('127.0.0.1',31140)); backs={}
def back(s,cl):
    while True: later(front,s.recv(2000),cl)
def fr():
    while True:
        d,a=front.recvfrom(2000)
        if a not in backs:
            s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(('127.0.0.1',0)); backs[a]=s; threading.Thread(target=back,args=(s,a),daemon=True).start()
        later(backs[a],d,('127.0.0.1',30140))
threading.Thread(target=fr,daemon=True).start()
ps=[]
for i in range(n):
    srv.stdin.write(f'TOKEN r{i} 127.0.0.1:31140 {"p".encode().hex()}3{i}\n'); h=wait(srv,f'TOKEN r{i}').split()[-1]
    open(f'/tmp/tok{i}','wb').write(bytes.fromhex(h))
    ps.append(subprocess.Popen(['stdbuf','-oL',exe,'--dc99-join',f'/tmp/tok{i}'],cwd=G,env=env,stdout=open(f'/tmp/p{i}.log','w'),stderr=subprocess.DEVNULL)); time.sleep(.3)
threading.Thread(target=lambda:[open("/tmp/srv.log","a").write(l) for l in srv.stdout if "DC99" in l],daemon=True).start()
time.sleep(secs)
for p in ps+[srv]: p.kill()
for i in range(n):
    L=[l for l in open(f'/tmp/p{i}.log',errors='replace') if 'DC99NET' in l][3:]
    m=[re.search(r'ping (\d+) .*lost (\d+).*lead (\d+)  off ([\d.]+)/([\d.]+)',l) for l in L]; m=[x for x in m if x]
    if not m: print('no data'); continue
    f=lambda k:[float(x[k]) for x in m]; o,b=sorted(f(4)),sorted(f(5)); pc=lambda v,p:v[int(len(v)*p)]
    print(f'player {i}: ping {st.mean(f(1)):.0f} lost {st.mean(f(2)):.0f}% lead {st.mean(f(3)):.0f} | worst error each second, own car: median {pc(o,.5):.1f} p90 {pc(o,.9):.1f} max {o[-1]:.1f} | ball: median {pc(b,.5):.1f} p90 {pc(b,.9):.1f} max {b[-1]:.1f}  ({len(m)} s)')
