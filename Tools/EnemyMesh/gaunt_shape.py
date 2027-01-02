# Shape of the gaunt enemy as a signed distance field. Units cm, front -Y, left +X, up +Z.
import torch, math, numpy as np
DEV='cpu'
OLD=dict(clavicle=(15.6,5.5,150.7),upperarm=(26.3,9.4,151.2),lowerarm=(41.0,10.3,126.5),hand=(54.2,0.1,108.8),
 index_01=(59.7,-8.2,100.1),index_02=(60.2,-10.8,96.4),index_03=(58.3,-12.0,94.3),thumb_01=(52.8,-6.5,106.9),thumb_02=(54.1,-13.1,102.6),thumb_03=(54.8,-14.6,99.0),
 middle_01=(59.4,-5.6,98.1),middle_02=(59.3,-8.4,94.4),middle_03=(57.2,-11.2,90.8),ring_01=(58.0,-2.7,97.2),ring_02=(58.0,-4.7,93.3),ring_03=(56.3,-7.2,90.2),
 pinky_01=(54.8,-0.3,97.4),pinky_02=(54.8,-2.1,94.0),pinky_03=(53.6,-4.0,92.2))
O={k:np.array(v,float) for k,v in OLD.items()}
J={}
J['clavicle']=np.array([9.0,5.0,149.3]); J['upperarm']=np.array([19.5,7.5,147.6])
def step(a,b,L):
    d=O[b]-O[a]; return J[a]+d/np.linalg.norm(d)*L
J['lowerarm']=step('upperarm','lowerarm',37.0); J['hand']=step('lowerarm','hand',37.0)
for f,p,l1,l2,l3 in (('index',12.0,7.2,5.6,5.2),('middle',12.4,7.8,6.2,5.4),('ring',11.9,7.3,5.9,5.2),('pinky',11.0,5.9,4.6,4.6),('thumb',5.5,8.6,6.2,5.4)):
    J[f+'_01']=step('hand',f+'_01',p); J[f+'_02']=step(f+'_01',f+'_02',l1); J[f+'_03']=step(f+'_02',f+'_03',l2)
    d=J[f+'_03']-J[f+'_02']; J[f+'_tip']=J[f+'_03']+d/np.linalg.norm(d)*l3
BODY=dict(pelvis=(0,3.0,91.7),spine_01=(0,.6,102.8),spine_02=(0,1.5,122.2),spine_03=(0,2.8,133.0),neck_01=(0,5.7,152.4),head=(0,2.7,159.9),
 thigh=(9.5,3.3,92.8),calf=(14.8,2.1,55.9),foot=(16.9,3.6,11.8),ball=(17.6,-6.6,2.7))
for k,v in BODY.items(): J[k]=np.array(v,float)

def T(v): return torch.tensor(np.asarray(v,dtype=np.float32),device=DEV)
def ln(p): return torch.sqrt((p*p).sum(-1)+1e-9)
KS=1.6
def smin(a,b,k):
    k=k*KS if k>.35 else k
    h=torch.clamp(k-(a-b).abs(),min=0)/k; return torch.minimum(a,b)-h*h*k*.25
def smax(a,b,k): return -smin(-a,-b,k)
def sph(p,c,r): return ln(p-T(c))-r
def ell(p,c,r,rot=None):
    q=p-T(c)
    if rot is not None: q=q@T(rot)
    r=T(r); k0=ln(q/r); k1=ln(q/(r*r)); return k0*(k0-1)/(k1+1e-6)
def cap(p,a,b,ra,rb):
    a=T(a);b=T(b);ba=b-a; pa=p-a; h=torch.clamp((pa@ba)/(ba@ba),0,1); return ln(pa-h[...,None]*ba)-(ra+(rb-ra)*h)
def tube(p,pts,rs,k=.6):
    d=None
    for i in range(len(pts)-1):
        c=cap(p,pts[i],pts[i+1],rs[i],rs[i+1]); d=c if d is None else smin(d,c,k)
    return d
def rot(ax,deg):
    a=math.radians(deg);c,s=math.cos(a),math.sin(a)
    return np.array({'x':[[1,0,0],[0,c,-s],[0,s,c]],'y':[[c,0,s],[0,1,0],[-s,0,c]],'z':[[c,-s,0],[s,c,0],[0,0,1]]}[ax],float)
def ss(a,b,x):
    t=torch.clamp((x-a)/(b-a),0,1); return t*t*(3-2*t)
def lerp(a,b,t): return np.asarray(a)*(1-t)+np.asarray(b)*t
def frame(a,b):
    """columns: across, flat, along"""
    z=(b-a)/np.linalg.norm(b-a); return z

def torso(p):
    x,y,z=p[:,0],p[:,1],p[:,2]
    d=ell(p,(0,2.6,134),(13.2,9.6,20.5))
    d=smin(d,ell(p,(0,2.8,143),(12.0,7.6,10)),5)
    # ribs: bands that fall towards the front
    th=torch.atan2(x,-(y-2.6))            # 0 front, pi back
    side=torch.sin(th/2)
    drop=11*torch.cos(th/2)**1.3-5.5*torch.exp(-(th/.42)**2)
    u=(z+drop)/3.55
    w=torch.cos(2*math.pi*u)
    m=ss(114,121,z)*(1-ss(143,149,z))*ss(.16,.42,th)*(1-ss(2.45,2.85,th))
    d=d-m*(.50*w-.10*(1-w*w))*(.75+.25*side)
    d=smax(d,-ell(p,(0,-9.2,111),(9.0,6.4,13.5)),3.0)       # hollow under the ribs
    d=smin(d,ell(p,(0,3.1,107),(8.9,5.9,15)),4.5)            # waist
    # flat stomach muscles
    for zz in (104.5,111.5,118.0): d=smin(d,ell(p,(2.6,-1.9,zz),(2.3,1.3,3.6)),1.5)
    d=smin(d,ell(p,(0,3.6,94),(11.0,6.9,8.2)),4.0)           # pelvis
    d=smin(d,tube(p,[(9.0,-3.0,97.0),(10.4,.6,100.6),(9.0,5.2,101.4),(4.0,8.6,98.6)],[.8,1.0,1.0,.7],1.),3.6)
    d=smin(d,ell(p,(5.4,7.7,88.3),(5.2,4.5,6.8)),2.5)        # seat
    d=smax(d,-cap(p,(0,13.6,82),(0,12.6,95),1.3,.5),1.6)
    d=smin(d,ell(p,(0,2.4,87.0),(4.2,3.6,3.4)),3.5)
    # breast bone, chest muscles, collar bones
    d=smin(d,tube(p,[(0,-3.6,147.6),(0,-6.6,140),(0,-7.4,128)],[.9,1.0,.7]),2.6)
    d=smin(d,ell(p,(7.0,-4.7,138.6),(6.0,2.0,4.6),rot('z',18)@rot('y',-28)),2.4)
    d=smin(d,tube(p,[(1.5,-4.4,148.2),(6.5,-4.6,149.4),(12.0,.2,150.6),(17.6,4.3,150.2)],[1.0,.75,.75,.9],.8),1.2)
    d=smax(d,-ell(p,(7.6,-1.8,152.9),(4.6,2.6,2.0)),1.6)     # pit above the collar bone
    # shoulder blades
    d=smin(d,ell(p,(9.4,10.0,135.5),(4.8,1.7,8.0),rot('z',-22)@rot('y',10)),2.2)
    d=smin(d,tube(p,[(6.4,12.0,142.6),(12.5,11.4,146.8),(18.4,6.6,149.8)],[.6,.7,.9]),2.0)
    d=smin(d,tube(p,[(6.3,11.9,142.6),(7.0,12.2,134.5),(9.8,11.4,127.0)],[.45,.5,.4]),2.0)
    # trapezius and neck
    d=smin(d,tube(p,[(2.4,6.6,158.5),(5.0,7.4,151.4),(14.5,7.2,149.0)],[2.0,2.2,1.5],2),3.0)
    d=smin(d,cap(p,(0,5.6,148),(0,3.2,162.5),4.0,4.0),2.5)
    d=smin(d,tube(p,[(5.3,3.6,164.0),(3.6,.4,156.5),(1.3,-3.8,149.0)],[1.05,1.05,.75]),.6)
    d=smin(d,tube(p,[(0,-1.0,160),(0,.2,155.5),(0,-2.3,150)],[1.5,1.5,1.1]),.8)
    d=smin(d,ell(p,(0,-1.5,157.0),(1.0,1.1,1.3)),.8)
    d=smin(d,tube(p,[(4.6,2.2,155),(6.3,2.4,151.5),(9.5,2.6,149.8)],[.7,.7,.6]),1.0)
    # back: muscles beside the spine, then the spine
    d=smax(d,-cap(p,(0,14.6,102),(0,14.8,138),2.6,2.3),2.6)
    for i in range(17):
        t=i/16.; zz=99+t*53; yy=np.interp(zz,[99,107,116,128,138,146,152],[9.1,8.3,9.6,12.0,12.3,11.0,9.3])
        d=smin(d,ell(p,(0,yy,zz),(.75,.9,1.2)),1.3)
    return d

def leg(p):
    hip,kn,an=J['thigh'],J['calf'],J['foot']
    d=tube(p,[hip+(-1.1,.2,-3),lerp(hip,kn,.45),lerp(hip,kn,.9)],[6.0,4.5,3.1],2)
    d=smin(d,ell(p,lerp(hip,kn,.46)+(.6,-2.2,0),(3.3,2.7,15.5),rot('y',-7)),1.7)
    d=smin(d,ell(p,lerp(hip,kn,.66)+(-2.1,-1.6,0),(1.7,1.8,7),rot('y',-6)),1.0)
    d=smin(d,ell(p,lerp(hip,kn,.60)+(2.4,-1.5,0),(1.5,1.9,9),rot('y',-9)),1.0)
    d=smin(d,ell(p,lerp(hip,kn,.5)+(-.4,2.6,0),(2.9,2.4,14.5),rot('y',-8)),1.4)
    d=smin(d,tube(p,[hip+(.8,-4.4,1.5),hip+(-1.8,-4.0,-12),lerp(hip,kn,.86)+(-3.2,-.2,0)],[.5,.7,.5],2),2.2)
    # knee
    d=smin(d,ell(p,kn+(0,-.2,.8),(3.8,3.6,3.6)),1.6)
    d=smin(d,ell(p,kn+(.1,-3.9,1.6),(1.8,1.1,2.2)),.8)
    d=smin(d,cap(p,kn+(.1,-3.7,-1),kn+(.1,-3.0,-6),.7,.9),.9)
    for s in (-2.9,2.9): d=smin(d,sph(p,kn+(s,.2,.6),1.25),.9)
    for s in (-2.3,2.3): d=smin(d,tube(p,[kn+(s*.6,.6,14),kn+(s,2.3,5),kn+(s*.95,1.9,-4)],[.6,.6,.5],2),1.5)
    d=smax(d,-ell(p,kn+(0,4.7,0),(1.5,1.6,4.2)),1.2)
    # shin and calf
    d=smin(d,tube(p,[kn+(0,-.6,-3),lerp(kn,an,.5)+(-.3,-.8,0),an+(0,-.3,3)],[2.9,2.2,1.75],1.5),1.8)
    d=smin(d,tube(p,[kn+(-.4,-2.8,-6),lerp(kn,an,.5)+(-.6,-2.6,0),an+(-.6,-1.7,5)],[.8,.65,.6]),.8)
    d=smin(d,ell(p,lerp(kn,an,.30)+(-1.0,2.3,0),(2.1,2.2,11)),2.0)
    d=smin(d,ell(p,lerp(kn,an,.28)+(1.4,2.1,0),(1.8,2.0,10)),1.6)
    d=smin(d,tube(p,[lerp(kn,an,.42)+(.1,1.8,0),lerp(kn,an,.68)+(0,2.6,0),an+(0,3.0,3),an+(0,3.7,-5)],[1.2,.8,.6,1.0],1.5),1.3)
    # ankle and foot
    d=smin(d,tube(p,[an+(0,-.3,3),an+(0,-.2,-.5),an+(0,-.8,-5.5)],[1.8,2.15,2.3],1.5),1.4)
    d=smin(d,sph(p,an+(-2.1,-.6,.1),1.05),.8); d=smin(d,sph(p,an+(2.0,.4,-1.0),1.05),.8)
    f=cap(p,(17.0,6.2,2.7),(17.0,4.6,6.0),2.35,1.9)
    f=smin(f,cap(p,(17.0,4.0,5.2),(17.3,-5.5,3.4),2.2,1.5),2.2)
    f=smin(f,cap(p,(18.8,4.0,2.0),(20.0,-5.0,1.6),1.5,1.2),1.6)
    toes=[((15.6,1.0,6.5),(15.0,-8.4,2.3),(14.6,-13.2,1.55),(14.4,-17.0,1.15),1.05,.95),((16.7,.8,6.8),(16.9,-9.2,2.2),(16.8,-13.6,2.3),(16.8,-17.9,.9),.78,.64),
          ((17.7,.8,6.4),(18.5,-8.6,2.0),(18.8,-12.6,2.15),(19.0,-16.6,.85),.74,.6),((18.5,1.0,5.7),(20.0,-7.5,1.8),(20.6,-11.0,1.95),(21.0,-14.5,.8),.7,.57),((19.2,1.2,4.7),(21.3,-5.9,1.5),(22.2,-9.0,1.6),(22.8,-12.0,.75),.66,.54)]
    for a,b,c,e,r,rt in toes:
        f=smin(f,cap(p,a,b,.55,.95),.8)
        t=tube(p,[b,c,e],[.95 if r<1 else 1.2,r,rt],.4); t=smin(t,sph(p,c,r*1.13),.35)
        f=smin(f,t,.45)
    d=smin(d,f,1.6)
    return torch.maximum(d,.05-p[:,2])

def arm(p):
    sh,el,wr=J['upperarm'],J['lowerarm'],J['hand']
    d=ell(p,sh+(-.2,.2,-.4),(3.7,3.9,3.9))
    d=smin(d,sph(p,sh+(-.6,-1.2,2.0),1.5),1.2)
    d=smin(d,tube(p,[sh,lerp(sh,el,.5),lerp(sh,el,.93)],[3.1,2.35,2.0],2),2)
    al=(el-sh)/np.linalg.norm(el-sh)
    R=np.stack([np.cross((0,1,0),al)/np.linalg.norm(np.cross((0,1,0),al)),np.cross(al,np.cross((0,1,0),al)/np.linalg.norm(np.cross((0,1,0),al))),al],1)
    d=smin(d,ell(p,lerp(sh,el,.17)+(1.6,.1,0),(2.0,2.8,6.5),R),1.4)            # deltoid
    d=smin(d,ell(p,lerp(sh,el,.55)+(-.4,-1.6,-.2),(1.6,1.6,8.5),R),1.0)         # biceps
    d=smin(d,ell(p,lerp(sh,el,.50)+(.3,1.6,0),(1.8,1.6,10),R),1.0)
    d=smin(d,tube(p,[lerp(sh,el,.75)+(.3,1.7,0),el+(.4,2.0,1)],[.7,.7]),.8)
    # elbow
    d=smin(d,ell(p,el,(2.5,2.3,2.6),R),1.2)
    d=smin(d,sph(p,el+(.7,2.0,.1),1.05),.8); d=smin(d,sph(p,el+(-2.0,.4,-.5),.95),.8); d=smin(d,sph(p,el+(1.9,.1,.8),.85),.8)
    # forearm
    fd=(wr-el)/np.linalg.norm(wr-el); across=np.cross(fd,(0,0,1)); across/=np.linalg.norm(across); flat=np.cross(across,fd)
    k=O['index_01']-O['pinky_01']; k=k-fd*(k@fd); k/=np.linalg.norm(k); back=np.cross(k,fd); 
    if back[0]<0: back=-back
    d=smin(d,tube(p,[el,lerp(el,wr,.45),wr-fd*1.5],[2.2,1.65,1.3],2),1.4)
    R2=np.stack([k,back,fd],1)
    d=smin(d,ell(p,lerp(el,wr,.24)+k*1.2,(1.5,1.7,8.5),R2),1.1)
    d=smin(d,ell(p,lerp(el,wr,.27)-k*1.1-back*.4,(1.5,1.6,9.5),R2),1.1)
    d=smin(d,tube(p,[el+back*1.2-k*.6,lerp(el,wr,.5)+back*.8-k*1.2,wr-fd*1.2+back*.5-k*1.3],[.8,.7,.8],1),.8)
    d=smin(d,tube(p,[lerp(el,wr,.35)+k*1.3,wr-fd*1.0+k*1.2],[.8,.95],1),.8)
    d=smin(d,sph(p,wr-fd*1.4-k*1.45+back*.8,.8),.6)
    for s in (-.45,.45): d=smin(d,tube(p,[lerp(el,wr,.55)-back*.9+k*s,wr-back*1.05+k*s*.7],[.35,.38]),.5)
    # hand
    d=smin(d,ell(p,wr+fd*.6,(1.75,1.2,1.9),R2),1.0)
    palm=None
    for f in ('index','middle','ring','pinky'):
        a=wr+fd*1.0+(J[f+'_01']-wr)*.05; b=J[f+'_01']
        c=cap(p,a,b,.95,.85); palm=c if palm is None else smin(palm,c,.9)
        palm=smin(palm,cap(p,lerp(a,b,.1)+back*.55,b+back*.42,.32,.38),.45)     # tendons on the back
    t1=J['thumb_01']; palm=smin(palm,tube(p,[wr+fd*.3,lerp(wr+fd*.3,t1,.6),t1],[1.25,1.15,.95],1),1.2)
    palm=smin(palm,cap(p,lerp(wr,t1,.8),lerp(wr,J['index_01'],.6),.75,.7),1.6)
    palm=smin(palm,ell(p,lerp(wr,J['pinky_01'],.45)-back*.6,(1.1,.9,3.6),R2),1.2)
    fin=None
    for f,r in (('index',.92),('middle',.96),('ring',.91),('pinky',.80),('thumb',1.0)):
        a,b,c,e=[J[f+s] for s in ('_01','_02','_03','_tip')]
        t=tube(p,[a,lerp(a,b,.5),b,lerp(b,c,.5),c,e],[r*1.05,r*.76,r*.92,r*.68,r*.8,r*.5],.25)
        t=smin(t,sph(p,a+back*.25,r*1.12),.45); t=smin(t,sph(p,b+back*.1,r*1.08),.4); t=smin(t,sph(p,c,r*.93),.35)
        dd=(e-c)/np.linalg.norm(e-c); nb=back-dd*(back@dd); nb/=np.linalg.norm(nb)
        nail=cap(p,e-dd*1.9+nb*r*.42,e+dd*.75+nb*.02,r*.40,.10)
        t=smin(t,nail,.12)
        fin=t if fin is None else smin(fin,t,.18)
    h=smin(palm,fin,.35)
    return smin(d,h,.9)

def eyeballs(p): return sph(p,EYE,1.22)
EYE=(3.05,-5.0,167.3)
def head(p):
    x,y,z=p[:,0],p[:,1],p[:,2]
    d=ell(p,(0,2.0,171.3),(7.1,9.0,8.6))
    d=smin(d,ell(p,(0,-2.6,171.3),(5.9,5.6,6.6)),2.5)
    d=smin(d,ell(p,(0,-1.2,163.5),(5.0,6.0,6.0)),2.5)
    d=smax(d,-ell(p,(8.9,-3.6,169.8),(2.4,3.9,3.6)),1.8)                      # temples
    d=smin(d,tube(p,[(0,-7.2,169.2),(2.6,-7.35,169.75),(5.0,-5.7,169.6),(6.0,-4.0,168.2)],[.6,.65,.6,.45],.8),1.5)
    d=smin(d,tube(p,[(2.4,-6.9,164.6),(4.7,-5.8,164.5),(6.3,-3.0,165.2),(6.9,.8,166.2)],[.7,.95,.7,.4],1),1.7)  # cheek bone
    # jaw
    d=smin(d,tube(p,[(6.0,1.7,166),(5.4,1.0,160.8),(3.9,-3.6,157.7),(1.4,-7.0,156.0),(0,-7.3,155.9)],[.8,1.0,.9,1.0,1.1],1.2),2.2)
    d=smin(d,ell(p,(0,-5.0,160.7),(3.1,3.5,4.2)),1.6)
    d=smin(d,sph(p,(.7,-7.55,156.3),1.0),.9)
    d=smax(d,-ell(p,(6.1,-3.7,161.2),(1.9,3.2,2.6),rot('x',25)),1.7)            # hollow cheeks
    # eye sockets
    d=smax(d,-ell(p,(3.1,-8.3,167.2),(2.45,3.2,1.85),rot('y',6)),1.0)
    # nose
    d=smin(d,tube(p,[(0,-7.2,168.4),(0,-8.7,165.8),(0,-9.45,163.7)],[.55,.6,.72],.5),.9)
    d=smin(d,ell(p,(1.0,-8.2,163.25),(.66,1.0,.62)),.6); d=smin(d,sph(p,(0,-9.35,163.65),.85),.6)
    d=smax(d,-ell(p,(.55,-9.1,162.45),(.30,.55,.40)),.3)
    # lids round the eye balls
    e=T(EYE); q=p-e; lid=ln(q)-1.40
    open_=torch.maximum((q[:,2]-.12+.10*q[:,0].abs()*q[:,0].abs()).abs()-.42+.16*q[:,0]**2,q[:,1]+.2)
    lid=smax(lid,-open_,.12); lid=torch.maximum(lid,-(ln(q)-1.24))
    d=torch.minimum(smin(d,torch.where(q[:,1]<.4,lid,lid+1),.45),d+9)
    d=smax(d,-(ln(q)-1.23),.03)
    d=smax(d,-tube(p,[(1.4,-7.4,165.6),(3.0,-7.4,165.0),(4.6,-6.4,165.5)],[.12,.2,.1]),.6)   # bags
    # mouth
    d=smin(d,tube(p,[(0,-8.75,160.75),(1.1,-8.55,160.7),(2.3,-7.6,160.1)],[.30,.27,.15],.3),.7)
    d=smin(d,tube(p,[(0,-8.45,159.45),(1.0,-8.3,159.45),(2.2,-7.5,159.8)],[.36,.30,.15],.3),.7)
    d=smax(d,-tube(p,[(0,-9.05,160.12),(1.2,-8.75,160.12),(2.3,-7.95,159.75),(2.9,-7.3,159.2)],[.20,.18,.12,.05],.2),.30)
    d=smax(d,-tube(p,[(1.5,-8.7,163.5),(2.7,-7.7,161.2),(3.0,-6.9,158.6)],[.10,.2,.08],.4),.7)  # fold beside the mouth
    d=smax(d,-tube(p,[(0,-8.9,157.9),(1.3,-8.4,158.1)],[.35,.1]),.8)
    # ear
    R=rot('z',-22)@rot('x',-8); c=np.array([6.75,2.3,165.6])
    q=(p-T(c))@T(R)
    q=q*1.13; out=ln(torch.stack([q[:,1]/1.75,(q[:,2]-.2)/3.1],-1))
    e1=torch.maximum((out-1)*1.75,(q[:,0]-.35-.25*out).abs()-.22)
    rim=ln(torch.stack([(out-.93)*1.7,q[:,0]-.72],-1))-.27
    ear=smin(e1,rim,.3)
    ear=smin(ear,tube(q,[(.45,.7,-1.6),(.75,.35,.2),(.6,-.1,1.4)],[.25,.3,.2]),.3)
    ear=smin(ear,ell(q,(.35,-.7,-2.6),(.4,.8,.8)),.4)
    d=smin(d,ear,.5)
    d=smax(d,-ell(p,c+(.5,-.5,-.4),(.9,.5,.7)),.4)
    return d

def field(P,eyes=False):
    """P (n,3) on the device"""
    p=P.clone(); p[:,0]=torch.sqrt(p[:,0]**2+.01)
    out=torch.full((len(p),),6.0,device=DEV)
    def part(f,m,cur,k):
        i=m.nonzero()[:,0]
        if len(i): 
            v=f(p[i]); cur[i]=smin(cur[i],v,k) if k else torch.minimum(cur[i],v)
    x,z=p[:,0],p[:,2]; big=lambda:torch.full((len(p),),40.0,device=DEV)
    a=big(); part(torso,(z>70)&(z<172)&(x<34),a,0)
    part(leg,(z<108)&(x<32),a,3.0)
    part(arm,(x>8)&(z>40)&(z<162),a,2.2)
    part(head,(z>146),a,1.6)
    return a
