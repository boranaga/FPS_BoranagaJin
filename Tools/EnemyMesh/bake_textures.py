# Step 3. python bake_textures.py 4096 : T_Enemy_Gaunt_*.png (about 80 s).
# size : colour, normal and occlusion/roughness of the skin
import sys,time,numpy as np,json
from scipy.ndimage import map_coordinates,gaussian_filter,distance_transform_edt
from PIL import Image
__import__('os').chdir(__import__('os').environ['ENEMY_MESH_FILES']); S=int(sys.argv[1]); T0=time.time(); L=np.load('low.npz'); J={k:np.array(v,np.float32) for k,v in json.load(open('joints.json')).items()}
def log(*a): print('LOG',round(time.time()-T0,1),*a)
sk=L['mat']==0; ls=L['ls'][sk]; assert (L['lt'][sk]==3).all()
tri=ls[:,None]+np.arange(3); uv=L['uv'][tri]*S; uv[:,:,1]=S-uv[:,:,1]
own=np.full((S,S),-1,np.int32); BA=np.zeros((S,S,3),np.float32)
a,b,c=uv[:,0],uv[:,1],uv[:,2]; det=(b[:,0]-a[:,0])*(c[:,1]-a[:,1])-(b[:,1]-a[:,1])*(c[:,0]-a[:,0])
lo=np.floor(uv.min(1)-1).astype(int).clip(0); hi=np.ceil(uv.max(1)+1).astype(int).clip(max=S-1)
w,h=(hi-lo+1).T
key=np.maximum(w,h)
# triangles of like size together
for lo_,hi_ in ((1,6),(6,10),(10,16),(16,26),(26,45),(45,90),(90,5000)):
    ids=np.nonzero((key>=lo_)&(key<hi_)&(np.abs(det)>1e-9))[0]
    if not len(ids): continue
    k=key[ids].max(); st=max(1,4000000//(k*k))
    oy,ox=np.mgrid[0:k,0:k]
    for i in range(0,len(ids),st):
        q=ids[i:i+st]; X=lo[q,0][:,None]+ox.ravel(); Y=lo[q,1][:,None]+oy.ravel(); px=X+.5; py=Y+.5
        A,B,C=a[q],b[q],c[q]; D=det[q][:,None]
        w1=((px-A[:,:1])*(C[:,1:]-A[:,1:])-(py-A[:,1:])*(C[:,:1]-A[:,:1]))/D; w2=((B[:,:1]-A[:,:1])*(py-A[:,1:])-(B[:,1:]-A[:,1:])*(px-A[:,:1]))/D; w0=1-w1-w2
        m=(np.minimum(np.minimum(w0,w1),w2)>=-1e-4)&(X<S)&(Y<S)
        r,cc=np.nonzero(m); y_,x_=Y[r,cc],X[r,cc]; own[y_,x_]=q[r]; BA[y_,x_]=np.stack([w0[r,cc],w1[r,cc],w2[r,cc]],-1)
yy,xx=np.nonzero(own>=0); q=own[yy,xx]; ba=BA[yy,xx]; del BA; log('texels',len(q),'fill',round(len(q)/S/S,3))
def it(v): return (v[tri[q]]*ba[:,:,None]).sum(1) if v.ndim==2 else v[tri[q]][:,0]
P=(L['co'][L['vi'][tri[q]]]*ba[:,:,None]).sum(1).astype(np.float32)*100; N=it(L['nr']); Tg=it(L['tg']); bs=it(L['bs'])
G=np.load('grid.npy').astype(np.float32); o=np.load('grid_o.npy'); H=o[3]
def f(p):
    out=np.empty(len(p),np.float32)
    for i in range(0,len(p),2000000):
        z=p[i:i+2000000]; out[i:i+2000000]=map_coordinates(G,[np.abs(z[:,0])/H,(z[:,1]-o[1])/H,(z[:,2]-o[2])/H],order=1,mode='nearest')
    return out
def nz(v): return v/np.maximum(np.linalg.norm(v,axis=1,keepdims=True),1e-9)
def grad(p,e):
    return np.stack([f(p+np.eye(3,dtype=np.float32)[k]*e)-f(p-np.eye(3,dtype=np.float32)[k]*e) for k in range(3)],-1)
Nn=nz(N).astype(np.float32)
for _ in range(2): 
    g=nz(grad(P,.2)); d=f(P); ok=(np.abs(d)<.5)[:,None]; P=np.where(ok,P-g*np.clip(d,-.3,.3)[:,None],P).astype(np.float32)
n=nz(grad(P,.16)); n=np.where((n*Nn).sum(1,keepdims=True)>.15,n,Nn).astype(np.float32); log('normals agree',round(float(((n*Nn).sum(1)>.15).mean()),4))
ao=np.ones(len(P),np.float32)
for s,wt in ((.5,.22),(1.2,.26),(2.4,.34)): ao-=wt*np.clip((s-f(P+n*s))/s,0,1.2)
ao=np.clip(ao,.12,1); cav=np.clip(f(P+n*.45)/.45,0,1); con=np.clip((-f(P-n*.45))/.45,0,1); log('ao')
del G
# noise volumes, periodic, unit = 1 cell
rng=np.random.default_rng(7); V=[]
for i in range(4):
    v=gaussian_filter(rng.standard_normal((96,96,96)).astype(np.float32),.9,mode='wrap'); V.append(v/v.std())
def noise(p,cell,i=0,st=None):
    q=p/cell if st is None else (p@st.T.astype(np.float32))/cell
    return map_coordinates(V[i%4],[q[:,0]+17.3*i,q[:,1]+5.1*i,q[:,2]+9.7*i],order=1,mode='grid-wrap')
def sm(a,b,x): t=np.clip((x-a)/(b-a),0,1); return t*t*(3-2*t)
Q=P.copy(); Q[:,0]=np.abs(Q[:,0]); x,y,z=Q.T
def seg(a,b): 
    a,b=J[a],J[b]; d=b-a; l=np.linalg.norm(d); t=((Q-a)@d)/l/l; return np.linalg.norm(Q-a-np.clip(t,0,1)[:,None]*d,axis=1),t,d/l
def near(j,r): return np.exp(-(np.linalg.norm(Q-(J[j] if isinstance(j,str) else np.array(j,np.float32)),axis=1)/r)**2)
def basis(d):
    u=np.cross(d,(0,1,.1)); u/=np.linalg.norm(u); return np.stack([u,np.cross(d,u),d])
arm=x>17; leg=(z<88)&(x<40); headm=(z>157)&(x<14); hand=(x>J['hand'][0]-1)
parts=[]   # mask, direction of the limb
du,tu,dd=seg('upperarm','lowerarm'); df,tf,df_=seg('lowerarm','hand'); dt,tt,dt_=seg('thigh','calf'); dc,tc,dc_=seg('calf','foot')
parts=[(arm&(du<=df)&~hand,dd),(arm&(df<du)&~hand,df_),(leg&(dt<=dc),dt_),(leg&(dc<dt),dc_)]
fine=headm*.0
knob=np.zeros(len(P),np.float32)
for j,r in (('lowerarm',4.2),('calf',5.0),('foot',3.5),('hand',2.6)): knob+=near(j,r)
kn=np.zeros(len(P),np.float32)
for fi in ('index','middle','ring','pinky','thumb'):
    for s in ('_01','_02','_03'): kn=np.maximum(kn,near(fi+s,1.15))
tip=np.zeros(len(P),np.float32)
for fi in ('index','middle','ring','pinky','thumb'): tip=np.maximum(tip,near(fi+'_tip',2.6))
toe=sm(-9,-16,y)*(z<4); toenail=0
hd,ht,hdir=seg('hand','middle_02')
def height(p):
    """fine relief in cm"""
    h=.008*noise(p,.10,0)+.007*noise(p,.24,1)+.006*noise(p,.7,2)
    pore=np.clip(noise(p,.085,3)-1.1,0,2); h-=.012*pore
    # sinews along the limbs, folds across the joints
    for m,d in parts:
        if not m.any(): continue
        B=basis(d); s=B.copy(); s[2]*=.10; i=np.nonzero(m)[0]; pi=p[i]
        a=noise(pi,.62,1,s); b=noise(pi,.30,2,s); h[i]+=(.045*a+.014*b)*(1-np.clip(knob[i],0,1))
        s=B.copy(); s[:2]*=.13; k=noise(pi,.26,3,s); h[i]+=np.clip(knob[i],0,1)*.040*k
    i=np.nonzero(hand)[0]; B=basis(hdir); s=B.copy(); s[:2]*=.15
    h[i]+=(.010+.045*kn[i])*noise(p[i],.17,3,s)
    i=np.nonzero(~arm&~leg&~headm)[0]; s=np.diag([.35,.35,1.]); h[i]+=.008*noise(p[i],.36,0,s)     # thin loose skin, lies across
    # face: forehead lines, crow's feet
    i=np.nonzero(headm)[0]; pi=p[i]; X,Y,Z=np.abs(pi[:,0]),pi[:,1],pi[:,2]
    fo=sm(170.5,172,Z)*(1-sm(176,178,Z))*sm(-3,-6,Y)*(1-sm(4,6.2,X)); warp=.35*noise(pi,2.6,1)
    h[i]-=fo*.030*np.clip(np.cos((Z+warp*1.5+.05*X*X)*2*np.pi/1.05),0,1)**3*sm(-1.0,.9,noise(pi,1.7,2))
    s=np.diag([.3,.3,1.]); low=(1-sm(168,170,Z)); h[i]+=low*.022*noise(pi,.22,2,s.astype(np.float32))
    s=np.diag([1.,.6,.22]); lip=np.exp(-((Z-160.1)/.75)**2)*sm(-6.8,-7.6,Y)*(X<2.6); h[i]+=lip*.045*noise(pi,.16,3,s)
    return h+VE*.045
# veins: thin lines where a warped slow noise is zero
wv=np.stack([noise(P,2.2,i) for i in range(3)],-1).astype(np.float32)*.55
def veins(p):
    a=noise(p+wv,4.6,1); b=noise(p+wv*1.3,3.1,2); r=np.exp(-(a/.075)**2)+.55*np.exp(-(b/.06)**2); return np.clip(r,0,1)*sm(-.4,.6,noise(p,6,3))
vm=np.clip(arm*.9+leg*.6*(z>6)+headm*sm(4,6,x)*sm(166,169,z)*.8+(~arm&~leg&~headm)*.35,0,1); VE=0
hh=lambda p: height(p)+.045*vm*veins(p)
e=.05; h0=hh(P); log('height'); g=np.stack([hh(P+np.eye(3,dtype=np.float32)[k]*e)-h0 for k in range(3)],-1)/e; log('detail gradient')
g-=n*(g*n).sum(1,keepdims=True); amt=np.where(z>150,.85,1.0)[:,None]; m=nz(n-g*1.0*amt)
Tn=Tg; Bt=np.cross(N,Tg)*bs[:,None]
ts=nz(np.stack([(m*Tn).sum(1)/np.maximum((Tn*Tn).sum(1),1e-6),(m*Bt).sum(1)/np.maximum((Bt*Bt).sum(1),1e-6),(m*Nn).sum(1)],-1)); ts[:,2]=np.maximum(ts[:,2],.05); ts=nz(ts)
# colour
ve=vm*veins(P); big=noise(P,7,0); mid=noise(P,2.1,1); sml=noise(P,.55,2); 
col=np.array([.205,.197,.184],np.float32)*(1+.10*big+.07*mid+.05*sml)[:,None]
def mix(c,w): 
    global col; w=np.clip(w,0,1)[:,None]; col=col*(1-w)+np.array(c,np.float32)*w
mix((.150,.165,.180),.40*sm(.1,1.6,noise(P,5,2)))                # bluish patches
mix((.235,.150,.120),.38*sm(.4,1.8,noise(P,3.4,3)))              # brownish patches
mix((.21,.115,.09),.45*np.clip(knob*.7+kn,0,1)*(.6+.4*sm(-1,1,mid)))   # worn joints
mix((.105,.135,.150),.55*ve)
mix((.085,.055,.045),.80*np.clip(tip*1.15,0,1)*(.75+.25*sm(-1,1,sml)))   # dead fingers and toes
mix((.10,.065,.052),.65*toe)
es=np.exp(-(((x-3.05)/2.5)**2+((z-167.1)/1.75)**2))*(y<-3)*headm; mix((.050,.036,.034),.93*np.clip(es*1.5,0,1))
lp=np.exp(-((z-160.1)/.62)**2)*(y<-6.9)*(x<2.7)*headm; mix((.115,.070,.066),.65*lp)
mo=np.exp(-((z-160.12+.09*np.clip(x-1.2,0,2)**2)/.16)**2)*(y<-6.6)*(x<2.7)*headm; mix((.02,.012,.012),.9*mo)
no=np.exp(-((x-.55)**2+(z-162.5)**2)/.16)*(y<-7.6)*headm; mix((.02,.012,.012),.85*no)
sp=sm(1.9,2.6,noise(P,.45,1))*sm(-.3,.9,noise(P,4,0)); mix((.12,.075,.055),.55*sp)     # age spots
gr=sm(0.,2.0,noise(P,1.4,2)+1.4*(1-ao)*2-.8); mix((.07,.058,.048),.40*gr)            # dirt in the hollows
col*=(.50+.50*cav)[:,None]*(.62+.38*ao)[:,None]*(1+.22*np.clip(.9-con,0,.5))[:,None]
col=np.clip(col,0,1); srgb=np.where(col<.0031308,col*12.92,1.055*col**(1/2.4)-.055)
ro=np.clip(.60+.05*mid+.04*sml+.10*gr-.07*ve-.10*(headm&(z>168))-.12*lp,.32,.9)
log('colour')
def save(name,v,fill):
    im=np.zeros((S,S,3),np.float32)+np.array(fill,np.float32); im[yy,xx]=v
    im=im[I[0],I[1]]; Image.fromarray((np.clip(im,0,1)*255+.5).astype(np.uint8)).save(name)
I=distance_transform_edt(own<0,return_distances=False,return_indices=True)
ts[:,1]*=-1
save('T_Enemy_Gaunt_D.png',srgb,(0,0,0)); save('T_Enemy_Gaunt_N.png',ts*.5+.5,(.5,.5,1)); save('T_Enemy_Gaunt_ORM.png',np.stack([ao,ro,ro*0],-1),(1,.6,0)); log('saved')
# eye: dark, veined, a pale blind iris
E=256; v,u=np.mgrid[0:E,0:E]; r=np.hypot(u-E/2+.5,v-E/2+.5)/(E*.49); n1=gaussian_filter(rng.standard_normal((E,E)),3); n1/=n1.std()
c=np.array([.070,.050,.045])*(1+.15*n1)[...,None]; ir=1-sm(.36,.42,r); c=c*(1-ir[...,None])+np.array([.060,.062,.058])*(1+.2*n1)[...,None]*ir[...,None]; c*=1-.7*np.exp(-((r-.40)/.05)**2)[...,None]; pu=1-sm(.11,.15,r); c=c*(1-pu[...,None])+.012*pu[...,None]
c=np.clip(c,0,1); Image.fromarray((np.where(c<.0031308,c*12.92,1.055*c**(1/2.4)-.055)*255).astype(np.uint8)).save('T_Enemy_Gaunt_Eye_D.png')
