# Step 2. blender -b --factory-startup -P rig_blender.py : fewer triangles, skin weights, UVs. Needs fbx/SK_Monster_B.fbx (exported from Unreal) for the skeleton.
import bpy,json,math,numpy as np,time
from mathutils import Vector
D=__import__("os").environ["ENEMY_MESH_FILES"].rstrip("/\\")+"/"; J=json.load(open(D+'joints.json')); T0=time.time()
def log(*a): print("LOG",round(time.time()-T0,1),*a)
bpy.ops.wm.read_factory_settings(use_empty=True); sc=bpy.context.scene
bpy.ops.import_scene.fbx(filepath=D+"fbx/SK_Monster_B.fbx",automatic_bone_orientation=False)
arm=[o for o in bpy.data.objects if o.type=='ARMATURE'][0]
for o in [o for o in bpy.data.objects if o.type=='MESH']: bpy.data.objects.remove(o)
for m in list(bpy.data.materials): bpy.data.materials.remove(m)
top=arm.parent; log('arm',arm.name,top and top.name,arm.matrix_world)
def act(o,mode='OBJECT'):
    if bpy.context.object and bpy.context.object.mode!='OBJECT': bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active=o; bpy.ops.object.mode_set(mode=mode)
# joints: move the arms, keep the directions of the bones
act(arm,'EDIT'); MI=arm.matrix_world.inverted(); eb=arm.data.edit_bones; new={}
def target(n):
    s=n[-2:]; b=n[:-2]
    if s in('_l','_r') and b in J and b not in('thigh','calf','foot','ball'):
        v=Vector(J[b])*.01; v.x*=1 if s=='_l' else -1; return MI@v
    return None
def walk(b,shift):
    t=target(b.name); h=b.head.copy()
    if b.name.startswith('lowerarm_twist'): 
        a=target('lowerarm'+b.name[-2:]); c=target('hand'+b.name[-2:]); t=(a+c)/2
    d=(t-h) if t is not None else shift
    new[b.name]=d
    for c in b.children: walk(c,d)
for s in 'lr': walk(eb['clavicle_'+s],Vector())
for b in eb: b.use_connect=False
for n,d in new.items(): eb[n].head+=d; eb[n].tail+=d
bpy.ops.object.mode_set(mode='OBJECT')
# mesh
d=np.load(D+'g_full.npz'); v,t=d['v']*.01,d['t'].copy(); m=bpy.data.meshes.new('Gaunt')
m.vertices.add(len(v)); m.vertices.foreach_set('co',v.ravel()); m.loops.add(t.size); m.loops.foreach_set('vertex_index',t.ravel().astype(np.int32)); m.polygons.add(len(t)); m.polygons.foreach_set('loop_start',np.arange(0,t.size,3,dtype=np.int32)); m.update(calc_edges=True)
ob=bpy.data.objects.new('Gaunt',m); sc.collection.objects.link(ob); act(ob)
x,y,z=np.abs(v[:,0])*100,v[:,1]*100,v[:,2]*100
imp=np.clip(np.interp(z,[154,158],[0,1])*np.interp(y,[-2,3],[.8,.2])+(x>54)*.35+(z<9)*.35,0,1)
g=ob.vertex_groups.new(name='keep')
for q in np.unique(np.round(imp,1)):
    ix=np.nonzero(np.round(imp,1)==q)[0]
    if q>0: g.add(ix.tolist(),float(q),'REPLACE')
dm=ob.modifiers.new('d','DECIMATE'); dm.ratio=90000/len(t);  dm.use_symmetry=False
bpy.ops.object.modifier_apply(modifier='d'); log('low',len(ob.data.vertices),len(ob.data.polygons))
ob.vertex_groups.clear()
c=np.empty(len(ob.data.vertices)*3); ob.data.vertices.foreach_get('co',c); c=c.reshape(-1,3); log('tris head',int((c[:,2]>1.56).sum()),'hands',int((np.abs(c[:,0])>.56).sum()),'torso',int(((np.abs(c[:,0])<.2)&(c[:,2]>.9)&(c[:,2]<1.5)).sum()),'feet',int((c[:,2]<.09).sum()))
for p in ob.data.polygons: p.use_smooth=True
# weights from straight bones
hd=bpy.data.armatures.new('H'); ho=bpy.data.objects.new('H',hd); sc.collection.objects.link(ho); act(ho,'EDIT')
S=[('pelvis','spine_01'),('spine_01','spine_02'),('spine_02','spine_03'),('spine_03','neck_01'),('neck_01','head'),('head',(0,1,177))]
for s in 'lr':
    for a,b in [('clavicle','upperarm'),('upperarm','lowerarm'),('lowerarm','hand'),('hand','middle_01'),('thigh','calf'),('calf','foot'),('foot','ball'),('ball',(18.5,-16.5,1.3))]+[(f+a,f+b) for f in('index','middle','ring','pinky','thumb') for a,b in(('_01','_02'),('_02','_03'),('_03','_tip'))]: S.append((a+'_'+s,b))
for n,e in S:
    sd=-1 if n.endswith('_r') else 1; a=J[n[:-2] if n[-2:] in('_l','_r') else n]; e=J[e] if isinstance(e,str) else e
    b=hd.edit_bones.new(n); b.head=Vector((a[0]*sd,a[1],a[2]))*.01; b.tail=Vector((e[0]*sd,e[1],e[2]))*.01
bpy.ops.object.mode_set(mode='OBJECT'); bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); ho.select_set(True); bpy.context.view_layer.objects.active=ho
# heat needs bigger numbers than metres
for o in (ob,ho): o.scale=(10,10,10)
bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
bpy.ops.object.parent_set(type='ARMATURE_AUTO'); log('groups',len(ob.vertex_groups))
ob.parent=None; ob.modifiers.clear(); 
bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); bpy.context.view_layer.objects.active=ob; ob.scale=(.1,.1,.1); bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
bpy.data.objects.remove(ho)
none=[q.index for q in ob.data.vertices if sum(g.weight for g in q.groups)<.5]; log('no weight',len(none))
# head stays rigid, weights are cut to 4 bones and evened out
names={g.index:g.name for g in ob.vertex_groups}; N=len(ob.data.vertices); G=len(ob.vertex_groups); W=np.zeros((N,G),np.float32)
for q in ob.data.vertices:
    for g in q.groups: W[q.index,g.group]=g.weight
idx={n:i for i,n in names.items()}
c=np.empty(N*3); ob.data.vertices.foreach_get('co',c); c=c.reshape(-1,3)*100
hw=np.clip(np.interp(c[:,2]-(c[:,1]*-.45),[158,166],[0,1]),0,1); hw=np.where(c[:,2]>150,hw,0)
hv=np.zeros(G); hv[idx['head']]=1; nk=np.zeros(G); nk[idx['neck_01']]=1
up=(c[:,2]>158)[:,None]; W=np.where(up,W*0+nk,W)
W=W*(1-hw[:,None])+hv*hw[:,None]
E=np.empty(len(ob.data.edges)*2,np.int32); ob.data.edges.foreach_get('vertices',E); E=E.reshape(-1,2)
deg=np.bincount(E.ravel(),minlength=N)[:,None]
body=((np.abs(c[:,0])<54)&(c[:,2]>9))[:,None]
for i in range(6):
    A=np.zeros_like(W); np.add.at(A,E[:,0],W[E[:,1]]); np.add.at(A,E[:,1],W[E[:,0]]); W=np.where(body,.5*W+.5*A/np.maximum(deg,1),W)
o4=np.sort(W,1)[:,-4][:,None]; W[W<np.maximum(o4,.01)]=0; W/=np.maximum(W.sum(1,keepdims=True),1e-6)
ob.vertex_groups.clear()
for i in range(G):
    g=ob.vertex_groups.new(name=names[i])
    for k in np.nonzero(W[:,i])[0]: g.add([int(k)],float(W[k,i]),'REPLACE')
# uv
act(ob,'EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.smart_project(angle_limit=math.radians(80),island_margin=.0,area_weight=.3,scale_to_bounds=False); bpy.ops.uv.select_all(action='SELECT'); bpy.ops.uv.pack_islands(rotate=True,rotate_method='ANY',scale=True,margin_method='FRACTION',margin=.0008,shape_method='CONCAVE')
bpy.ops.object.mode_set(mode='OBJECT'); log('uv')
ob.data.materials.append(bpy.data.materials.new('Skin'))
# eyes, their poles look ahead
for s in (1,-1):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=24,ring_count=14,radius=.0122,location=(.0305*s,-.050,1.673),rotation=(math.pi/2+math.radians(4),0,0),calc_uvs=True)
    e=bpy.context.object; bpy.ops.object.transform_apply(location=False); bpy.ops.object.shade_smooth(); 
    if s==1: em=bpy.data.materials.new('Eye')
    e.data.materials.append(em); e.data.uv_layers[0].name=ob.data.uv_layers[0].name
    # uv = flat picture seen from ahead
    for l in e.data.loops:
        q=e.data.vertices[l.vertex_index].co; e.data.uv_layers[0].data[l.index].uv=(.5+q.x/.0122*.49*s,.5+q.z/.0122*.49)
    g=e.vertex_groups.new(name='head'); g.add(list(range(len(e.data.vertices))),1,'REPLACE')
    bpy.ops.object.select_all(action='DESELECT'); e.select_set(True); ob.select_set(True); bpy.context.view_layer.objects.active=ob; bpy.ops.object.join()
ob.name='SK_Enemy_Gaunt'; ob.data.name='SK_Enemy_Gaunt'
ob.parent=arm; ob.matrix_parent_inverse=arm.matrix_world.inverted()
md=ob.modifiers.new('Armature','ARMATURE'); md.object=arm
me=ob.data; me.calc_tangents(uvmap=me.uv_layers[0].name); n=len(me.loops)
def fg(c,k,w,ty=np.float32):
    a=np.empty(n*w if c is me.loops else len(c)*w,ty); c.foreach_get(k,a); return a.reshape(-1,w) if w>1 else a
np.savez(D+'low.npz',vi=fg(me.loops,'vertex_index',1,np.int32),nr=fg(me.loops,'normal',3),tg=fg(me.loops,'tangent',3),bs=fg(me.loops,'bitangent_sign',1),uv=fg(me.uv_layers[0].data,'uv',2),co=fg(me.vertices,'co',3),mat=fg(me.polygons,'material_index',1,np.int32),ls=fg(me.polygons,'loop_start',1,np.int32),lt=fg(me.polygons,'loop_total',1,np.int32))
me.free_tangents()
bpy.ops.wm.save_as_mainfile(filepath=D+'gaunt.blend'); log('done',len(ob.data.vertices),len(ob.data.polygons),[m.name for m in ob.data.materials])
