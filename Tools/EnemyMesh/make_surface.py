# Step 1. python make_surface.py : g_full.npz, grid.npy and joints.json in ENEMY_MESH_FILES (about 20 s, 3 GB of memory).
import sys,torch,numpy as np,time
from scipy.ndimage import gaussian_filter,zoom
from skimage.measure import marching_cubes
from gaunt_shape import *
def build(h,zlo=-1.0,zhi=182.0,xhi=78.0,blur=True,ylo=-32.,yhi=19.):
    C=4; nx,ny,nz=[int(np.ceil(v/(h*C)))*C+1 for v in (xhi,yhi-ylo,zhi-zlo)]
    ax=[np.arange(nx)*h,ylo+np.arange(ny)*h,zlo+np.arange(nz)*h]
    def ev(P):
        out=np.empty(len(P),np.float32)
        for i in range(0,len(P),400000):
            with torch.no_grad(): out[i:i+400000]=field(torch.tensor(P[i:i+400000],dtype=torch.float32)).numpy()
        return out
    c=[a[::C] for a in ax]; G=np.stack(np.meshgrid(*c,indexing='ij'),-1).reshape(-1,3).astype(np.float32)
    cv=ev(G).reshape([len(a) for a in c])
    f=zoom(cv,[(len(a)-1)*C+1 for a in c] and [nx/len(c[0]),ny/len(c[1]),nz/len(c[2])],order=1,grid_mode=False)[:nx,:ny,:nz]
    band=np.abs(f)<max(1.8,h*C*1.3)
    f=f.astype(np.float32); ix=np.argwhere(band); P=np.stack([ax[k][ix[:,k]] for k in range(3)],-1).astype(np.float32)
    f[band]=ev(P)
    if blur:
        full=np.concatenate([f[1:][::-1],f],0)
        b=gaussian_filter(np.clip(full,-3,3),.42/h)
        z=ax[2]; x=np.abs(np.concatenate([-ax[0][1:][::-1],ax[0]]))
        wz=np.interp(z,[0,8,14,147,152,200],[.0,.2,1,1,.0,0])[None,None,:]; wx=np.interp(x,[0,54,62,90],[1,1,.0,0])[:,None,None]
        w=(wz*wx).astype(np.float32); np.clip(full,-3,3,out=full); b-=full; b*=w; full+=b; del b; x0=-ax[0][-1]
    else: full=np.concatenate([f[1:][::-1],f],0); x0=-ax[0][-1]
    np.save('grid.npy',full[len(full)//2:].astype(np.float16)); np.save('grid_o.npy',np.array([0,ylo,zlo,h]))
    v,t,n,_=marching_cubes(full.astype(np.float32),0,spacing=(h,h,h)); v+=np.array([x0,ylo,zlo])
    vol=np.einsum('ij,ij->i',v[t[:,0]].astype(np.float64),np.cross(v[t[:,1]],v[t[:,2]])).sum()   # outward faces
    return v,(t if vol>0 else t[:,::-1])
def biggest(v,t):
    from scipy.sparse import coo_matrix; from scipy.sparse.csgraph import connected_components
    g=coo_matrix((np.ones(len(t)*2),(np.r_[t[:,0],t[:,1]],np.r_[t[:,1],t[:,2]])),shape=(len(v),)*2); k,l=connected_components(g,False)
    c=np.bincount(l); print('parts',np.sort(c)[::-1][:8]); m=l==c.argmax(); r=np.cumsum(m)-1; tt=t[m[t[:,0]]]; return v[m],r[tt]
if __name__=='__main__':
    import os,json; os.chdir(os.environ['ENEMY_MESH_FILES'])
    json.dump({k:[float(x) for x in v] for k,v in J.items()},open('joints.json','w'))
    v,t=biggest(*build(.2)); np.savez('g_full.npz',v=v.astype(np.float32),t=t.astype(np.int32)); print(len(v),len(t))
