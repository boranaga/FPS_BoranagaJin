"""Lens material of the magnified optics (M_ScopeLens, MI_ScopeLens_*). Run headless, safe to run again:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -unattended -RenderOffscreen -AllowCommandletRendering
"""
import unreal
EL=unreal.EditorAssetLibrary; ME=unreal.MaterialEditingLibrary; T=unreal.AssetToolsHelpers.get_asset_tools()
D='/Game/BORANAGA/Items/Optic'
def log(*a): unreal.log('SUP '+' '.join(map(str,a)))
P=D+'/M_ScopeLens'
if EL.does_asset_exist(P): m=EL.load_asset(P); ME.delete_all_material_expressions(m)
else: m=T.create_asset('M_ScopeLens',D,unreal.Material,unreal.MaterialFactoryNew())
m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_OPAQUE); m.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
for k,v in [('has_pixel_animation',True),('used_with_nanite',True)]:
    try: m.set_editor_property(k,v); log(k,'ok')
    except Exception as e: log(k,str(e)[:150])
def add(c,x,y,**k):
    e=ME.create_material_expression(m,c,x,y)
    for n,v in k.items(): e.set_editor_property(n,v)
    return e
pos=add(unreal.MaterialExpressionLocalPosition,-900,-300)
cen=add(unreal.MaterialExpressionVectorParameter,-900,-150,parameter_name='LensCenter',default_value=unreal.LinearColor(-7.66,0,3.191,0))
rad=add(unreal.MaterialExpressionScalarParameter,-900,0,parameter_name='LensRadius',default_value=1.606)
amt=add(unreal.MaterialExpressionScalarParameter,-900,80,parameter_name='ImageAmount',default_value=0.0)
glow=add(unreal.MaterialExpressionVectorParameter,-900,160,parameter_name='ReticleGlow',default_value=unreal.LinearColor(0,0,0,0))
gr=add(unreal.MaterialExpressionScalarParameter,-900,300,parameter_name='ReticleGlowRadius',default_value=0.3)
bri=add(unreal.MaterialExpressionScalarParameter,-900,380,parameter_name='ReticleBrightness',default_value=1.0)
sc=add(unreal.MaterialExpressionScalarParameter,-900,460,parameter_name='ImageScale',default_value=1.0)
blk=EL.load_asset('/Engine/EngineResources/Black') 
tint=add(unreal.MaterialExpressionVectorParameter,-1100,160,parameter_name='ReticleColor',default_value=unreal.LinearColor(0,0,0,0))
edge=add(unreal.MaterialExpressionScalarParameter,-900,480,parameter_name='ReticleOutline',default_value=1.0)
img=add(unreal.MaterialExpressionTextureObjectParameter,-900,540,parameter_name='ScopeImage',texture=blk,sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
ret=add(unreal.MaterialExpressionTextureObjectParameter,-900,740,parameter_name='Reticle',texture=EL.load_asset('/Game/Imports/AdvanceWeaponPack/Texture/T_SpecterRetical'),sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
exp=add(unreal.MaterialExpressionEyeAdaptationInverse,-900,940)
one=add(unreal.MaterialExpressionConstant,-1100,940,r=1.0)
wh=add(unreal.MaterialExpressionConstant3Vector,-1100,1000,constant=unreal.LinearColor(1,1,1,1))
log('expo inputs',ME.get_material_expression_input_names(exp))
code='''// The rear lens has X below the centre of the body, the front lens only shows dark glass.
if (Pos.x > Center.x + 3.0 || Amount <= 0.0) return float3(0, 0, 0);
float2 Offset = float2(Pos.y - Center.y, Center.z - Pos.z) / Radius;
float Distance = length(Offset);
float2 UV = Offset * 0.5 + 0.5;
float3 Color = Texture2DSampleLevel(ScopeImage, ScopeImageSampler, UV, 0).rgb * ImageScale;
Color *= smoothstep(1.0, 0.88, Distance);
float4 Mark = Texture2DSample(Reticle, ReticleSampler, UV);
// ReticleColor replaces the color of the texture, alpha = how much.
float3 MarkColor = (lerp(Mark.rgb, Tint, TintAmount) + Glow.rgb * smoothstep(GlowRadius, GlowRadius * 0.7, Distance)) * Brightness * InverseExposure;
// A dark edge around the lit part keeps it readable on bright walls and in the one color of the night vision goggles.
float Edge = 0.0;
for (int i = 0; i < 8; ++i)
{
    float2 Step;
    sincos(i * 0.7853982, Step.y, Step.x);
    Edge = max(Edge, max(Texture2DSample(Reticle, ReticleSampler, UV + Step * 0.004).a, Texture2DSample(Reticle, ReticleSampler, UV + Step * 0.008).a));
}
Mark.a = smoothstep(0.0, 0.5, Mark.a); // Thin lines are half transparent in the texture.
Color *= 1.0 - Outline * smoothstep(0.05, 0.35, Edge) * max(TintAmount, smoothstep(GlowRadius, GlowRadius * 0.7, Distance) * any(Glow.rgb));
return lerp(Color, MarkColor, Mark.a) * Amount;'''
c=add(unreal.MaterialExpressionCustom,-300,0,code=code,output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,description='ScopeLens')
ins=[]
names=[('Pos',pos),('Center',cen),('Radius',rad),('Amount',amt),('Glow',glow),('GlowRadius',gr),('Brightness',bri),('ImageScale',sc),('Tint',tint),('TintAmount',(tint,'A')),('Outline',edge),('ScopeImage',img),('Reticle',ret),('InverseExposure',exp)]
for n,_ in names:
    i=unreal.CustomInput(); i.set_editor_property('input_name',n); ins.append(i)
c.set_editor_property('inputs',ins)
en=[str(x) for x in ME.get_material_expression_input_names(exp)]
ME.connect_material_expressions(wh,'',exp,en[0]); 
if len(en)>1: ME.connect_material_expressions(one,'',exp,en[1])
for n,e in names: log(n,ME.connect_material_expressions(e[0] if isinstance(e,tuple) else e,e[1] if isinstance(e,tuple) else '',c,n))
MP=unreal.MaterialProperty
ME.connect_material_property(c,'',MP.MP_EMISSIVE_COLOR)
ME.recompile_material(m); log('saved',EL.save_asset(P,False)); st=ME.get_statistics(m); log(st.num_pixel_shader_instructions)
def inst(n,center,r,ret,glow,gr,b,color=(0,0,0,0)):
    p=D+'/'+n
    i=EL.load_asset(p) if EL.does_asset_exist(p) else T.create_asset(n,D,unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew())
    ME.set_material_instance_parent(i,m)
    ME.set_material_instance_vector_parameter_value(i,'LensCenter',unreal.LinearColor(*center,0)); ME.set_material_instance_scalar_parameter_value(i,'LensRadius',r)
    ME.set_material_instance_texture_parameter_value(i,'Reticle',EL.load_asset(ret)); ME.set_material_instance_vector_parameter_value(i,'ReticleGlow',unreal.LinearColor(*glow,0))
    ME.set_material_instance_scalar_parameter_value(i,'ReticleGlowRadius',gr); ME.set_material_instance_scalar_parameter_value(i,'ReticleBrightness',b)
    ME.set_material_instance_vector_parameter_value(i,'ReticleColor',unreal.LinearColor(*color))
    ME.update_material_instance(i); log(n,EL.save_asset(p,False))
inst('MI_ScopeLens_Specter',(-7.66,0,3.191),1.606,'/Game/Imports/AdvanceWeaponPack/Texture/T_SpecterRetical',(0,0,0),0.3,1,(1,.05,.02,1))
inst('MI_ScopeLens_UTC',(-7.7,0,3.061),1.745,'/Game/Imports/AdvanceWeaponPack/FirstPersonContent/Textures/T_UCTRetical',(1,.05,.02),0.36,1)
