"""UMD-USB enclosure for a trimmed PSP-2000 (UMD door up, LCD facing the desk, USB out the back).
Slim version: 1.6 mm floor, the tray flush with the back shell, 1.6 mm caps over each end, so the
UMD door sits in a full-width channel between them.

Run headless:  blender -b -P case.py -- --out <dir> [--scan scan-back-mm.blend]
Writes one STL per part into <dir>/stl and the assembled scene to <dir>/umd-usb-case.blend.

Coordinates (mm): X along the device (battery end -X, UMD end +X), Y front (-) to back (+, the
PSP's top edge with the mini-USB), Z up from the LCD face (Z = 0) to the back shell (Z = DEV_T).

Parts
  tray        floor with the LCD window and bumper recesses, walls rounded like the PSP's own edges
  cap_batt    the plate over the battery bay; a 12x12 mm tact switch snaps in underneath, its plunger is the button
  cap_umd     a 1.6 mm plate over the UMD end, flush with the top; holds the device down
  clip_*      back plates that snap into grooves in the end walls and hook onto another handheld
  fit_test    a 4 mm slice of the tray walls, to check the footprint first
"""
import bpy, bmesh, math, os, sys
from mathutils import Matrix

argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
def arg(n, d=None):
    return argv[argv.index(n) + 1] if n in argv else d
OUT = arg('--out', os.path.dirname(os.path.abspath(__file__)))
SCAN = arg('--scan')

# ------------------------------------------------------------------ parameters (measure yours!)
DEV_L, DEV_W, DEV_T = 115.5, 71.6, 18.7   # trimmed PSP: length, depth (front-back), thickness (from the scan)
DEV_R = 4.0                               # device corner radius
CLR = 0.6                                 # clearance around the device
WALL_SIDE, WALL_END = 2.4, 4.2            # front/back walls; end walls (they take the cap screws)
FLOOR = 1.6                               # under the LCD
LID = 1.6                                 # the top sits this far above the back shell
EDGE_TOP, EDGE_BOT = 1.2, 2.0             # outer edge roundings (top edges of the tray and caps; underside)
LCD_W, LCD_H, LCD_R = 97.0, 56.0, 3.0     # LCD window (the 4.3" panel's visible area plus a little)
LCD_X, LCD_Y = 0.0, 0.0
DOOR_X0, DOOR_X1 = -37.0, 34.0            # UMD door extent along X: the caps stop short of it
CAP_GAP = 0.8                             # cap edge to door edge
USB_X, USB_W, USB_Z0 = -3.0, 14.0, 4.0   # moved 3 mm toward the battery end after the test print     # mini-USB notch in the back wall (open from the top)
BUMP_D, BUMP_DEPTH = 8.4, 0.6             # recesses for 8 mm stick-on silicone bumpers
SCREW_CLEAR, SCREW_CSK, SCREW_PILOT = 2.3, 4.0, 1.7   # M2 countersunk self-tappers hold the caps on
SW12, SW_TOTAL, SW_ACT = 12.1, 7.7, 6.7   # 12x12 mm tact switch: pocket width, height to the plunger top, plunger diameter
SW_PROUD = 0.4                            # how far the plunger stands above the cap
SLV_T, SLV_LIP, SLV_W = 1.0, 0.5, 9.0     # sleeve walls under the cap: thickness, snap lip, width
BTN_Y = 0.0
BTN_X = -48.35                            # power button position on the battery cap
BAY_FLOOR = 8.3                           # the battery bay's floor (from the scan, 7.9) plus clearance
EXTRA_Y = 1.0                             # extra room each side front/back (the test print clipped the back wall)
FLEX_GAP = 3.5                            # gap at the battery end for the flex to come up and bend over into the bay
FLEX_RELIEF, FLEX_HW = 0.8, 21.0          # relief under the battery cap where the flex bends over the shell's end
POCKET_R = 1.5                            # the trimmed battery end has square corners, so the pocket corners are tight

IXL, IXR = DEV_L / 2 + FLEX_GAP, DEV_L / 2 + CLR   # pocket ends (battery end, UMD end)
# The board's mounting ear (the one marked (1)) sticks out past the shell at the UMD end, so that
# end of the case is longer: its wall is thicker and hides a pocket for the ear.
EAR_EXTRA = 6.5
XL, XR = -(IXL + WALL_END), IXR + WALL_END + EAR_EXTRA             # outer ends (battery end, UMD end)
OCX, OHW = (XL + XR) / 2, (XR - XL) / 2   # outline centre and half-length
IY = DEV_W / 2 + CLR + EXTRA_Y             # pocket half depth
HY = IY + WALL_SIDE
OUT_R = DEV_R + CLR + WALL_SIDE + 2.0     # outer corner radius
TOP = DEV_T + LID                         # the flat top
Z0 = -FLOOR                               # the underside
SCREW_XL, SCREW_XR, SCREW_Y = -(IXL + WALL_END / 2), IXR + WALL_END / 2, DEV_W / 2 - 8.0
XB = DOOR_X0 - CAP_GAP - 3.0              # battery cap's inner edge (3 mm back: the test print blocked the door)
XU = DOOR_X1 + CAP_GAP                    # UMD cap's inner edge
EPS = 0.01

# ------------------------------------------------------------------ helpers
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'; sc.unit_settings.scale_length = 0.001; sc.unit_settings.length_unit = 'MILLIMETERS'

def coll(name):
    c = bpy.data.collections.new(name); sc.collection.children.link(c); return c
PARTS = coll('parts'); CUT = coll('cutters'); REF = coll('reference')

def rr_loop(cx, cy, hw, hh, r, z, seg=12):
    r = max(0.05, min(r, hw - 0.01, hh - 0.01))
    pts = []
    for (qx, qy, a0) in ((hw - r, hh - r, 0), (-hw + r, hh - r, 90), (-hw + r, -hh + r, 180), (hw - r, -hh + r, 270)):
        for i in range(seg + 1):
            a = math.radians(a0 + 90 * i / seg)
            pts.append((cx + qx + r * math.cos(a), cy + qy + r * math.sin(a), z))
    return pts

def loft(name, loops, col=PARTS):
    """A closed solid through stacked loops of equal length (bottom to top)."""
    bm = bmesh.new()
    rings = [[bm.verts.new(p) for p in L] for L in loops]
    n = len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    bm.faces.new(list(reversed(rings[0]))); bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new(name, me); col.objects.link(ob)
    return ob

def rbox(name, cx, cy, hw, hh, r, z0, z1, rb=0.0, rt=0.0, col=PARTS, seg=12, steps=6):
    """Rounded-rectangle prism from z0 to z1 with rounded bottom (rb) and top (rt) edges."""
    lv = []
    if rb:
        for i in range(steps + 1):
            a = math.pi / 2 * i / steps            # quarter circle from the bottom face up
            lv.append((rb * (1 - math.sin(a)), z0 + rb * (1 - math.cos(a))))
    else:
        lv.append((0, z0))
    if rt:
        for i in range(steps + 1):
            a = math.pi / 2 * i / steps
            lv.append((rt * (1 - math.cos(a)), z1 - rt + rt * math.sin(a)))
    else:
        lv.append((0, z1))
    return loft(name, [rr_loop(cx, cy, hw - i, hh - i, r - i, z, seg) for i, z in lv], col)

def cyl(name, x, y, d, z0, z1, col=CUT, seg=40, d1=None):
    bpy.ops.mesh.primitive_cone_add(vertices=seg, radius1=d / 2, radius2=(d1 if d1 else d) / 2, depth=z1 - z0, location=(x, y, (z0 + z1) / 2))
    ob = bpy.context.object; ob.name = name
    for c in ob.users_collection: c.objects.unlink(ob)
    col.objects.link(ob); return ob

def box(name, x0, x1, y0, y1, z0, z1, col=CUT):
    return rbox(name, (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2, 0.05, z0, z1, col=col, seg=1)

def boolean(target, cutter, op='DIFFERENCE'):
    m = target.modifiers.new('b', 'BOOLEAN'); m.operation = op; m.solver = 'EXACT'; m.object = cutter
    bpy.context.view_layer.objects.active = target
    bpy.ops.object.modifier_apply(modifier=m.name)
    for c in list(cutter.users_collection):
        c.objects.unlink(cutter)
    CUT.objects.link(cutter)

def text_solid(name, body, size, x, y, z, depth, rot=(0, 0, 0)):
    cu = bpy.data.curves.new(name, 'FONT'); cu.body = body; cu.size = size
    cu.align_x = 'CENTER'; cu.align_y = 'CENTER'; cu.extrude = depth / 2
    ob = bpy.data.objects.new(name, cu); CUT.objects.link(ob)
    ob.location = (x, y, z); ob.rotation_euler = rot
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True)
    bpy.ops.object.convert(target='MESH')
    return bpy.context.object

def prism_x(name, pts_yz, x0, x1, col=CUT):
    """A prism along X from a YZ polygon."""
    bm = bmesh.new()
    a = [bm.verts.new((x0, y, z)) for y, z in pts_yz]
    b = [bm.verts.new((x1, y, z)) for y, z in pts_yz]
    n = len(a)
    bm.faces.new(a); bm.faces.new(list(reversed(b)))
    for i in range(n):
        bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new(name, me); col.objects.link(ob); return ob

def prism_y(name, pts_xz, y0, y1, col=CUT):
    bm = bmesh.new()
    a = [bm.verts.new((x, y0, z)) for x, z in pts_xz]
    b = [bm.verts.new((x, y1, z)) for x, z in pts_xz]
    n = len(a)
    bm.faces.new(a); bm.faces.new(list(reversed(b)))
    for i in range(n):
        bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new(name, me); col.objects.link(ob); return ob

def outline(name, z0, z1, rb=EDGE_BOT, rt=EDGE_TOP, col=PARTS):
    return rbox(name, OCX, 0, OHW, HY, OUT_R, z0, z1, rb=rb, rt=rt, col=col)

# ------------------------------------------------------------------ the body, before it's split into parts
body = outline('body', Z0, DEV_T)           # the tray is flush with the back shell
boolean(body, rbox('pocket', (IXR - IXL) / 2, 0, (IXR + IXL) / 2, IY, POCKET_R, 0, TOP + 5, col=CUT))

# ------------------------------------------------------------------ tray (everything up to the caps)
tray = body
tray.name = 'tray'
# LCD window, chamfered outward
boolean(tray, loft('lcd', [rr_loop(LCD_X, LCD_Y, LCD_W / 2 + 1.2, LCD_H / 2 + 1.2, LCD_R + 1.2, Z0 - EPS), rr_loop(LCD_X, LCD_Y, LCD_W / 2, LCD_H / 2, LCD_R, Z0 + 1.2), rr_loop(LCD_X, LCD_Y, LCD_W / 2, LCD_H / 2, LCD_R, 1)], CUT))
# bumper recesses
BY = HY - 8.0
for bx in (XL + 8.5, XR - EAR_EXTRA - 8.5):
    for sy in (-1, 1):
        boolean(tray, cyl('bump', bx, sy * BY, BUMP_D, Z0 - 1, Z0 + BUMP_DEPTH))
# mini-USB notch, open from the top
boolean(tray, rbox('usb', USB_X, HY - WALL_SIDE / 2, USB_W / 2, WALL_SIDE + 2, 1.5, USB_Z0, TOP + 5, col=CUT))
TAB_Y, TAB_W, TAB_Z = 22.0, 13.0, (2.5, 11.5)   # the ear's pocket inside the UMD end wall (from the scan)
boolean(tray, box('tab', IXR - 0.1, XR - 1.4, TAB_Y - TAB_W / 2, TAB_Y + TAB_W / 2, TAB_Z[0], TAB_Z[1]))
# cap screw pilots in the end walls
for sxv in (SCREW_XL, SCREW_XR):
    for sy in (-1, 1):
        boolean(tray, cyl('pilot', sxv, sy * SCREW_Y, SCREW_PILOT, DEV_T - 9, DEV_T + 1))
# clip grooves on the outside of the end walls, near the bottom
CLIP_GY, CLIP_Z = 12.0, (0.6, 2.6)   # clear of the pod
for sx in (-1, 1):
    xe = XR if sx > 0 else XL
    boolean(tray, box('cgroove', xe - 1.0, xe + 1.0, -CLIP_GY, CLIP_GY, CLIP_Z[0], CLIP_Z[1]))
# styling: two fine lines along the front and back, and the label
for z in (5.5, 8.5):
    for x0, x1 in ((XL + 8, -24), (24, XR - 8)):
        boolean(tray, box('line', x0, x1, -HY - 1, -HY + 0.5, z - 0.35, z + 0.35))
    for x0, x1 in ((XL + 8, USB_X - USB_W / 2 - 5), (USB_X + USB_W / 2 + 5, XR - 8)):
        boolean(tray, box('line', x0, x1, HY - 0.5, HY + 1, z - 0.35, z + 0.35))
boolean(tray, text_solid('label', 'UMD ▸ USB', 3.6, 0, -HY + 0.25, 7.0, 1.0, rot=(math.radians(90), 0, 0)))

# fit test: a 4 mm slice of the walls
fit = tray.copy(); fit.data = tray.data.copy(); fit.name = 'fit_test'; PARTS.objects.link(fit)
boolean(fit, box('slice', XL - 2, XR + 2, -HY - 2, HY + 2, 6.0, 10.0), 'INTERSECT')

# ------------------------------------------------------------------ caps: LID mm plates over each end
def cap(name, x0, x1):
    c = outline(name, DEV_T, TOP, rb=0.0)
    boolean(c, box('keep', x0, x1, -HY - 2, HY + 2, DEV_T - 1, TOP + 2), 'INTERSECT')
    return c

cap_umd = cap('cap_umd', XU, XR + 2)
cap_batt = cap('cap_batt', XL - 2, XB)
# The door edges: a 45-degree bevel on each cap's edge facing the door, so the door has room to
# swing open. The door hinges along the front and lifts from the back (USB) edge; its fingernail
# notch is at the back corner next to the battery bay, so a rounded dip through the back wall
# there (tray and battery cap together) lets a fingernail reach it.
for c, xe, sgn in ((cap_batt, XB, -1), (cap_umd, XU, 1)):
    boolean(c, prism_y('bevel', [(xe - sgn * 0.01, DEV_T - 0.01), (xe + sgn * LID, TOP + 0.01), (xe - sgn * 1.0, TOP + 0.01), (xe - sgn * 1.0, DEV_T - 0.01)], -HY - 2, HY + 2))
NAIL_X, NAIL_R, NAIL_DIP = DOOR_X0 + 2.0, 8.0, 4.0  # wider, so it still finds the notch if it's 2-3 mm off   # centre of the dip along X, its radius, depth below the shell
def nail_cutter():
    cz = DEV_T - NAIL_DIP + NAIL_R
    arc = [(NAIL_X + NAIL_R * math.cos(math.radians(a)), cz + NAIL_R * math.sin(math.radians(a))) for a in range(180, 361, 10)]
    zt = max(TOP + 2, cz + 1)
    pts = arc + [(NAIL_X + NAIL_R, zt), (NAIL_X - NAIL_R, zt)]
    return prism_y('nail', pts, IY - 1.5, HY + 2)
for target in (tray, cap_batt):
    boolean(target, nail_cutter())
# under the battery cap: two stops resting just above the bay's front rim and back block (from the
# scan: ~16 mm at the front edge, ~17 mm at the back), so the device can't lift; the open middle of
# the bay (floor ~7.5 mm) stays free for the rolled flex. Sand them if they bind.
for y0, y1, zt in ((-IY + 1.0, -29.0, 16.4), (22.0, IY - 1.0, 17.4)):
    stop = box('stop', -DEV_L / 2 + 1.5, XB - 1.0, y0, y1, zt, DEV_T + 0.01, col=PARTS)
    boolean(cap_batt, stop, 'UNION')
# the flex comes up through the gap at the battery end and bends over the shell's end wall into the
# bay: a shallow relief under the cap there so the fold isn't crushed
boolean(cap_batt, box('flex', -IXL - 0.01, BTN_X - SW12 / 2 - SLV_T - 0.3, -FLEX_HW, FLEX_HW, DEV_T - 1, DEV_T + FLEX_RELIEF))
# countersunk screws
for c, sxv in ((cap_batt, SCREW_XL), (cap_umd, SCREW_XR)):
    for sy in (-1, 1):
        boolean(c, cyl('clear', sxv, sy * SCREW_Y, SCREW_CLEAR, DEV_T - 1, TOP + 1))
        boolean(c, cyl('csk', sxv, sy * SCREW_Y, SCREW_CLEAR, TOP - (SCREW_CSK - SCREW_CLEAR) / 2, TOP + EPS, d1=SCREW_CSK))
# UMD cap: a light pocket underneath where it doesn't touch the shell edge, and the mark on top
boolean(cap_umd, text_solid('mark', 'iokig', 3.6, (XU + XR) / 2 + 1.5, 0, TOP - 0.25, 0.8, rot=(0, 0, math.radians(90))))
# power button: a 12x12 mm tact switch whose own round plunger comes up through the cap and is the
# button. It clicks up into a sleeve under the cap: two walls (the ends facing the door and the
# battery end) flex out and their lips catch under the switch body, so pressing can't push it out.
# The other two sides are open for the switch's legs. Its plunger sits SW_PROUD above the cap.
zc = DEV_T                                 # cap underside
z_body = TOP + SW_PROUD - SW_TOTAL         # the switch body's flat underside
SLV_X0, SLV_X1 = BTN_X - SW12 / 2 - SLV_T, BTN_X + SW12 / 2 + SLV_T
boolean(cap_batt, cyl('btn_hole', BTN_X, BTN_Y, SW_ACT + 0.4, zc - 1, TOP + 1))
boolean(cap_batt, cyl('btn_ring', BTN_X, BTN_Y, SW_ACT + 3.5, TOP - 0.5, TOP + 1))
for sx in (-1, 1):
    xo, xi = (SLV_X0, SLV_X0 + SLV_T) if sx < 0 else (SLV_X1, SLV_X1 - SLV_T)
    lip = xi - sx * SLV_LIP                 # the lip's inner edge
    zb = z_body - 0.1                       # the lip's top, just under the switch body
    # flat top on the lip holds the switch; the chamfer under it lets the switch push in past it
    pts = [(xo, zc + 0.01), (xi, zc + 0.01), (xi, zb), (lip, zb), (xi, zb - 1.0), (xo, zb - 1.0)]
    wall = prism_y('slv', pts, BTN_Y - SLV_W / 2, BTN_Y + SLV_W / 2, col=PARTS)
    boolean(cap_batt, wall, 'UNION')

# ------------------------------------------------------------------ clip-on back plates
CLIPS = {
    # name: (host height along our Y, host thickness at the hooked edges, hook X positions)
    'clip_vita1000': (83.5, 18.6, (-34, 34)),
    'clip_vita2000': (85.1, 15.0, (-34, 34)),
    'clip_pspgo':    (69.0, 16.5, (-30, 30)),
    'clip_generic':  (80.0, 12.0, (-34, 34)),   # set to the AYN Thor top half (height, thickness) once measured
}
PLATE_T, ARM_T, ARM_W, LIP, EAR_T = 2.0, 2.6, 18.0, 3.2, 1.8
def clip(name, host_h, host_t, hooks):
    z1 = Z0; z0 = z1 - PLATE_T
    p = rbox(name, OCX, 0, OHW, HY, OUT_R, z0, z1, rb=0.8, col=PARTS)
    # ears that snap into the end-wall grooves
    for sx in (-1, 1):
        xe = XR if sx > 0 else XL
        xo = xe + sx * 0.15
        ear = box('ear', min(xo, xo + sx * EAR_T), max(xo, xo + sx * EAR_T), -CLIP_GY + 1, CLIP_GY - 1, z0, CLIP_Z[1] - 0.2, col=CUT)
        boolean(p, ear, 'UNION')
        lip_x = sorted((xo, xe - sx * 0.8))
        boolean(p, box('earlip', lip_x[0], lip_x[1], -CLIP_GY + 1, CLIP_GY - 1, CLIP_Z[0] + 0.2, CLIP_Z[1] - 0.2), 'UNION')
    reach = host_h / 2 + 0.4
    for hx in hooks:
        for sy in (-1, 1):
            y_in, y_out = sy * reach, sy * (reach + ARM_T)
            ya, yb = sorted((y_in, y_out))
            if reach + ARM_T > HY - 2:
                ya2, yb2 = sorted((sy * (HY - 6), y_out))
                boolean(p, box('strut', hx - ARM_W / 2, hx + ARM_W / 2, ya2, yb2, z0, z1), 'UNION')
            boolean(p, box('arm', hx - ARM_W / 2, hx + ARM_W / 2, ya, yb, z0 - host_t - ARM_T, z1), 'UNION')
            la, lb = sorted((y_in, y_in - sy * LIP))
            boolean(p, box('lip', hx - ARM_W / 2, hx + ARM_W / 2, la, lb, z0 - host_t - ARM_T, z0 - host_t), 'UNION')
    boolean(p, rbox('win', LCD_X, LCD_Y, LCD_W / 2 - 4, LCD_H / 2 - 4, LCD_R, z0 - 1, z1 + 1, col=CUT))
    return p
for n, v in CLIPS.items():
    clip(n, *v)

# ------------------------------------------------------------------ reference: the scan in the tray
if SCAN and os.path.exists(SCAN):
    with bpy.data.libraries.load(SCAN) as (src, dst):
        dst.objects = [n for n in src.objects if n == 'scan']
    for ob in dst.objects:
        REF.objects.link(ob)
        # measured placement: X = -x_scan - 11, Y = -y_scan - 1.5
        ob.matrix_world = Matrix(((-1, 0, 0, -11.0), (0, -1, 0, -1.5), (0, 0, 1, 0), (0, 0, 0, 1)))

# ------------------------------------------------------------------ export
for ob in list(CUT.objects):
    bpy.data.objects.remove(ob, do_unlink=True)
stl_dir = os.path.join(OUT, 'stl'); os.makedirs(stl_dir, exist_ok=True)
for f in os.listdir(stl_dir):
    if f.endswith('.stl'):
        os.remove(os.path.join(stl_dir, f))
report = []
for ob in PARTS.objects:
    if ob.type != 'MESH':
        continue
    bm = bmesh.new(); bm.from_mesh(ob.data)
    nm = sum(1 for e in bm.edges if not e.is_manifold)
    vol = bm.calc_volume(); bm.free()
    d = ob.dimensions
    report.append(f'{ob.name:16s} {d.x:6.1f} x {d.y:6.1f} x {d.z:5.1f} mm  {abs(vol)/1000:6.1f} cm3  non-manifold edges: {nm}')
    bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.wm.stl_export(filepath=os.path.join(stl_dir, ob.name + '.stl'), export_selected_objects=True, global_scale=1.0, apply_modifiers=True)
print('\n'.join(report))
open(os.path.join(OUT, 'parts.txt'), 'w').write('\n'.join(report) + '\n')
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'umd-usb-case.blend'))
