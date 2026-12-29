"""Blender batch retarget of the user-supplied death clips.
Run: blender -b -t 2 --python retarget-clips.py -- addon-parent enemy_1.khm source.fbx output-project groundpain|neckknee|flail|roll
No source assets are modified. Runtime uses bounded additive local rotations; the KHM is also registered for inspection.
"""
import bpy,sys,math,pathlib,json
from mathutils import Matrix,Vector,Quaternion
args=sys.argv[sys.argv.index('--')+1:]
sys.path.insert(0,args[0]);from blender.import_khm import LoadModel
from blender.export_khm import SaveModel
from blender.khm_objects import sModelDefinition,sHeader,sAnimation,sNodeAnimation,sNodeTransform
target=LoadModel(args[1]);out=pathlib.Path(args[3]); label=args[4] if len(args)>4 else "groundpain"
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=args[2])
a=next(o for o in bpy.context.scene.objects if o.type=='ARMATURE' and o.animation_data and o.animation_data.action)
action=a.animation_data.action; first,last=action.frame_range;fps=bpy.context.scene.render.fps
assert len(target.lBones)==43
# Source faces opposite the target rest orientation (left shoulder is -X vs +X).
align=Matrix.Rotation(math.pi,3,'Z').to_quaternion()
rest={b.name:(a.matrix_world@b.matrix_local).to_quaternion() for b in a.data.bones}
mapping={'Bip001 Pelvis':'b_ch_pelvis','Bip001 Spine':'b_ch_spine1','Bip001 Spine1':'b_ch_spine4','Bip001 Neck':'b_ch_neck','Bip001 Head':'b_ch_head'}
for side in ('L','R'):
 for t,s in [('Thigh','thigh'),('Calf','calf'),('Foot','foot'),('Toe0','toe'),('Clavicle','clavicle'),('UpperArm','upperarm'),('Forearm','forearm'),('Hand','hand'),('Finger0','finger_thumb1'),('Finger01','finger_thumb2'),('Finger1','finger_index1'),('Finger11','finger_index2'),('Finger2','finger_middle1'),('Finger21','finger_middle2')]:
  mapping['Bip001 '+side+' '+t]='b_ch_'+side.lower()+'_'+s
assert set(mapping.values())<=set(rest), (set(mapping.values())-set(rest),list(rest))
bones=target.lBones
# Native clips have Prop_R at animation node 43; use its exact bind helper transform.
prop=next(h for h in target.lHelpers if h.szName=='Prop_R')
nodes=[(b.szName,b.uiParentId,b.matGlobal.copy()) for b in bones]+[('Prop_R',prop.uiParentId,prop.matGlobal.copy())]
local=[(nodes[p][2].inverted()@m if p>=0 else m.copy()) for _,p,m in nodes]
frames=[]; globals_all=[]
for i in range(round((last-first)/fps*30)+1):
 f=first+i*fps/30
 bpy.context.scene.frame_set(math.floor(f),subframe=f%1)
 ae=a.evaluated_get(bpy.context.evaluated_depsgraph_get())
 gl=[];ll=[]
 for j,(name,parent,bind) in enumerate(nodes):
  if name in mapping:
   src=mapping[name];q=(ae.matrix_world@ae.pose.bones[src].matrix).to_quaternion()
   rot=(align@q@rest[src].inverted()@align.inverted()@bind.to_quaternion()).normalized()
  else:
   rot=(gl[parent].to_quaternion()@local[j].to_quaternion()).normalized() if parent>=0 else bind.to_quaternion()
  if name=='Bip001 Pelvis':
   pos=align@(ae.matrix_world@ae.pose.bones[mapping[name]].head)
  else:pos=gl[parent]@local[j].translation if parent>=0 else bind.translation
  g=Matrix.LocRotScale(pos,rot,Vector((1,1,1)));gl.append(g)
  ll.append(gl[parent].inverted()@g if parent>=0 else g)
 frames.append(ll);globals_all.append(gl)
# The standing initial section of NeckKnee must never be played on a corpse.
if label=="neckknee":
    start=next(i for i,g in enumerate(globals_all) if i>len(frames)//2 and g[1].translation.z<.23 and abs(g[41].translation.z-g[1].translation.z)<.22)
    frames=frames[start:];globals_all=globals_all[start:]
if label in ("flail","roll"):
    # These are in-place upright source clips. For the inspection KHM, anchor
    # their local rotational deltas to the already retargeted grounded first pose.
    grounded=LoadModel(str(out/'mod/animations/khm/ewbs/groundpain.khm')).pAnimation
    baseline=[]
    for j in range(len(nodes)):
        t=grounded.pNodeTransforms[j*grounded.numNodeFrames]
        baseline.append(Matrix.LocRotScale(t.vTrans,t.qRot,t.vScale))
    original=frames
    frames=[]
    for f in original:
        frames.append([Matrix.LocRotScale(baseline[j].translation,
          (baseline[j].to_quaternion()@original[0][j].to_quaternion().inverted()@f[j].to_quaternion()).normalized()
          if name in mapping and name!='Bip001 Pelvis' else baseline[j].to_quaternion(),Vector((1,1,1)))
          for j,(name,_,_) in enumerate(nodes)])
globals_all=[]
for f in frames:
    gl=[]
    for j,(_,parent,_) in enumerate(nodes):
        gl.append(gl[parent]@f[j] if parent>=0 else f[j])
    globals_all.append(gl)
n=len(frames);assert n>10
# Write standard animation-only KHM with the same node ordering as the reference.
model=sModelDefinition();anim=sAnimation();model.pAnimation=anim
anim.numNodes=len(nodes);anim.numNodeFrames=n;anim.startTimeS=0.;anim.endTimeS=(n-1)/30.;anim.frameDurationMs=1000/30
for j,(name,_,_) in enumerate(nodes):
 na=sNodeAnimation();na.szNodeName=name;na.uiNodeId=j;anim.pNodeAnimations.append(na);old=None
 for f in frames:
  t=sNodeTransform();t.vTrans,t.qRot,t.vScale=f[j].decompose()
  if old is not None and old.dot(t.qRot)<0:t.qRot.negate()
  old=t.qRot.copy();anim.pNodeTransforms.append(t)
path=(out/'mod/animations/khm/ewbs'/f'{label}.khm');path.parent.mkdir(parents=True,exist_ok=True)
with path.open('wb') as stream:sHeader.export(stream);SaveModel(stream,model)
check=LoadModel(str(path));assert check.pAnimation.numNodes==44 and check.pAnimation.numNodeFrames==n
# Additive local rotations relative to first frame. Preserve root, pelvis and bone offsets.
# Convert quaternion from Blender Z-up to game Y-up, same as exporter.
def qgame(q):return (q.w,q.x,q.z,-q.y)
def fstr(v):return ('%.8f'%v)+'f'
driven=[j for j,(name,p,m) in enumerate(nodes) if name in mapping and name!='Bip001 Pelvis']
h=out/'src/death'/f'{label}.generated.h'
with h.open('w') as fh:
 fh.write(f'// Generated from supplied {label} FBX. 30 Hz.\n#pragma once\nnamespace ewbs::death::{label} {{\n')
 fh.write(f'inline constexpr int kFrames={n},kFps=30,kJoints={len(driven)};\n')
 fh.write('inline constexpr const char* kNames[kJoints]={'+','.join(json.dumps(nodes[j][0]) for j in driven)+'};\n')
 fh.write('inline constexpr float kReference[kJoints][4]={'+','.join('{'+','.join(fstr(v) for v in qgame(frames[0][j].to_quaternion()))+'}' for j in driven)+'};\n')
 fh.write('inline constexpr float kDelta[kFrames][kJoints][4]={\n')
 for f in frames:
  qs=[]
  for j in driven:
   q=(frames[0][j].to_quaternion().inverted()@f[j].to_quaternion()).normalized()
   if q.w<0:q.negate()
   qs.append('{'+','.join(fstr(v) for v in qgame(q))+'}')
  fh.write('{'+','.join(qs)+'},\n')
 fh.write('};\n}\n')
print('RETARGET',n,'frames',len(driven),'driven joints',path.stat().st_size,'bytes',flush=True)
# Grounded sanity check for absolute export
for i in [0,n//2,n-1]:
 print('POSECHECK',i,'pelvis',tuple(round(x,3) for x in globals_all[i][1].translation),'head',tuple(round(x,3) for x in globals_all[i][41].translation),flush=True)
