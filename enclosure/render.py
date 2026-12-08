import bpy, math, sys
from mathutils import Vector
out=sys.argv[sys.argv.index('--')+1]
sc=bpy.context.scene; sc.render.engine='BLENDER_EEVEE'
sc.render.resolution_x, sc.render.resolution_y = 1400, 900
w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; bg=w.node_tree.nodes['Background']; bg.inputs[0].default_value=(0.55,0.57,0.62,1); bg.inputs[1].default_value=1.0
def mat(name,col,rough=0.45):
    m=bpy.data.materials.new(name); m.use_nodes=True; p=m.node_tree.nodes['Principled BSDF']
    p.inputs['Base Color'].default_value=col; p.inputs['Roughness'].default_value=rough; return m
M={'tray':mat('t',(0.11,0.115,0.13,1),0.5),'cap':mat('c',(0.35,0.42,0.95,1),0.4),'btn':mat('b',(0.9,0.9,0.92,1)),'clip':mat('k',(0.75,0.75,0.78,1)),'foot':mat('f',(0.15,0.15,0.15,1),0.8)}
for o in bpy.data.objects:
    if o.type!='MESH': continue
    n=o.name
    if n=='scan': continue
    o.data.materials.clear()
    o.data.materials.append(M['tray'] if n=='tray' else M['cap'] if n.startswith('cap') else M['btn'] if n=='button' else M['foot'] if n=='foot' else M['cap'] if n.startswith('clip') else M['clip'])
L=bpy.data.lights.new('k','AREA'); L.energy=250000; L.size=300
lo=bpy.data.objects.new('k',L); sc.collection.objects.link(lo); lo.location=(-150,-250,350); lo.rotation_euler=(math.radians(35),0,math.radians(-30))
L2=bpy.data.lights.new('r','AREA'); L2.energy=90000; L2.size=200
l2=bpy.data.objects.new('r',L2); sc.collection.objects.link(l2); l2.location=(250,250,150); l2.rotation_euler=(math.radians(-60),0,math.radians(140))
cd=bpy.data.cameras.new('c'); cd.lens=60; cd.clip_end=5000
cam=bpy.data.objects.new('c',cd); sc.collection.objects.link(cam); sc.camera=cam
def shot(name, loc, target=(0,0,8), show=None, offsets=None):
    for o in bpy.data.objects:
        if o.type=='MESH': o.hide_render = show is not None and o.name not in show
    saved={}
    for n,(dx,dy,dz) in (offsets or {}).items():
        o=bpy.data.objects[n]; saved[n]=o.location.copy(); o.location=(o.location.x+dx,o.location.y+dy,o.location.z+dz)
    cam.location=loc; d=Vector(target)-Vector(loc); cam.rotation_euler=d.to_track_quat('-Z','Y').to_euler()
    sc.render.filepath=f'{out}/{name}.png'; bpy.ops.render.render(write_still=True)
    for n,v in saved.items(): bpy.data.objects[n].location=v
base=['tray','cap_batt','cap_umd','scan']
shot('assembled', (170,-260,190), show=base)
shot('exploded', (200,-300,260), show=base, offsets={'cap_batt':(0,0,30),'cap_umd':(0,0,30),'scan':(0,0,14)})
shot('empty_tray', (120,-200,260), show=['tray'])
shot('underside', (140,-220,-200), target=(0,0,0), show=['tray'])
shot('back', (40,330,90), show=base)
bpy.ops.mesh.primitive_cube_add(size=1); h=bpy.context.object; h.name='host'; h.scale=(182,83.5,18.6); h.location=(0,0,-1.6-2-9.3)
gm=mat('g',(0.05,0.05,0.06,1),0.3); h.data.materials.append(gm)
shot('clip_vita', (230,-280,60), target=(0,0,-12), show=base+['clip_vita1000','host'])
shot('top', (0,-1,330), target=(0,0,0), show=['tray','cap_batt','cap_umd','scan'])
shot('profile', (0,-330,12), target=(0,0,10), show=['tray','cap_batt','cap_umd'])
