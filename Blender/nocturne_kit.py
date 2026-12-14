# Nocturne City kit builder. Run inside Blender:  exec(open(path).read()); build_all(outdir)
# Units: metres, Z up. Building modules: origin at base centre, core footprint 24 x 24 m.
import bpy, bmesh, math, os, json
from mathutils import Matrix, Vector

F = 12.0
PREVIEW = {
    "Facade": (0.16, 0.17, 0.20, 0), "Stone": (0.07, 0.07, 0.08, 0), "Roof": (0.03, 0.05, 0.05, 0),
    "Glow": (1.0, 0.62, 0.25, 4), "Metal": (0.03, 0.03, 0.035, 0), "Beacon": (1.0, 0.05, 0.03, 8),
    "Brick": (0.12, 0.06, 0.05, 0), "Lamp": (1.0, 0.7, 0.35, 12), "Neon": (1.0, 0.1, 0.45, 10),
    "Road": (0.02, 0.02, 0.022, 0), "CarPaint": (0.02, 0.02, 0.03, 0), "CarGlass": (0.01, 0.015, 0.02, 0),
    "Tire": (0.01, 0.01, 0.01, 0), "Head": (1.0, 0.9, 0.7, 15), "Tail": (1.0, 0.03, 0.02, 8),
    "HeroSuit": (0.015, 0.016, 0.02, 0), "HeroCoat": (0.10, 0.015, 0.02, 0), "HeroGlow": (0.1, 1.0, 0.85, 10),
    "Coat": (0.22, 0.18, 0.13, 0), "Skin": (0.45, 0.32, 0.25, 0), "Hat": (0.03, 0.03, 0.03, 0),
    "Trousers": (0.03, 0.03, 0.035, 0), "Shoe": (0.01, 0.01, 0.01, 0), "Umbrella": (0.01, 0.01, 0.012, 0),
    "Rain": (0.6, 0.7, 0.8, 0),
}

def get_mat(name):
    m = bpy.data.materials.get(name)
    if m: return m
    m = bpy.data.materials.new(name)
    c = PREVIEW.get(name, (0.5, 0.5, 0.5, 0))
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (c[0], c[1], c[2], 1)
        bsdf.inputs["Roughness"].default_value = 0.45
        if c[3] > 0:
            for key in ("Emission Color", "Emission"):
                if key in bsdf.inputs:
                    bsdf.inputs[key].default_value = (c[0], c[1], c[2], 1); break
            if "Emission Strength" in bsdf.inputs: bsdf.inputs["Emission Strength"].default_value = c[3]
    m.diffuse_color = (c[0], c[1], c[2], 1)
    return m

class B:
    def __init__(s, name):
        s.name = name; s.v = []; s.f = []; s.fm = []; s.fs = []; s.mats = []
        s.M = Matrix.Identity(4); s.stack = []; s.recalc = True
    def mat(s, n):
        if n not in s.mats: s.mats.append(n)
        return s.mats.index(n)
    def push(s, M): s.stack.append(s.M.copy()); s.M = s.M @ M
    def pop(s): s.M = s.stack.pop()
    def add(s, pts, faces, m, smooth=False):
        base = len(s.v)
        for p in pts: s.v.append(tuple(s.M @ Vector(p)))
        mi = s.mat(m)
        for f in faces:
            s.f.append([base + i for i in f]); s.fm.append(mi); s.fs.append(smooth)
    def frustum(s, cx, cy, z0, sx0, sy0, sx1, sy1, h, m, ox=0.0, oy=0.0):
        sx1 = max(sx1, 0.02); sy1 = max(sy1, 0.02)
        p = [(cx-sx0, cy-sy0, z0), (cx+sx0, cy-sy0, z0), (cx+sx0, cy+sy0, z0), (cx-sx0, cy+sy0, z0),
             (cx+ox-sx1, cy+oy-sy1, z0+h), (cx+ox+sx1, cy+oy-sy1, z0+h), (cx+ox+sx1, cy+oy+sy1, z0+h), (cx+ox-sx1, cy+oy+sy1, z0+h)]
        s.add(p, [(0,3,2,1), (4,5,6,7), (0,1,5,4), (1,2,6,5), (2,3,7,6), (3,0,4,7)], m)
    def box(s, cx, cy, z0, sx, sy, h, m): s.frustum(cx, cy, z0, sx, sy, sx, sy, h, m)
    def lathe(s, cx, cy, prof, n, m, smooth=True, caps=True):
        prof = [(max(r, 0.01), z) for r, z in prof]
        pts = []
        for r, z in prof:
            for i in range(n):
                a = 2*math.pi*i/n
                pts.append((cx + r*math.cos(a), cy + r*math.sin(a), z))
        faces = []
        for k in range(len(prof)-1):
            for i in range(n):
                j = (i+1) % n
                faces.append((k*n+i, k*n+j, (k+1)*n+j, (k+1)*n+i))
        s.add(pts, faces, m, smooth)
        if caps:
            r, z = prof[0]; bot = [(cx + r*math.cos(2*math.pi*i/n), cy + r*math.sin(2*math.pi*i/n), z) for i in range(n)]
            s.add(bot, [tuple(reversed(range(n)))], m)
            r, z = prof[-1]; top = [(cx + r*math.cos(2*math.pi*i/n), cy + r*math.sin(2*math.pi*i/n), z) for i in range(n)]
            s.add(top, [tuple(range(n))], m)
    def cyl(s, cx, cy, z0, r0, r1, h, n, m, smooth=True): s.lathe(cx, cy, [(r0, z0), (r1, z0+h)], n, m, smooth)
    def dome(s, cx, cy, z0, r, hs, n, rings, m):
        s.lathe(cx, cy, [(r*math.cos(math.pi/2*k/rings), z0 + r*hs*math.sin(math.pi/2*k/rings)) for k in range(rings+1)], n, m)
    def ball(s, cx, cy, cz, rx, rz, n, rings, m):
        s.lathe(cx, cy, [(rx*math.sin(math.pi*k/rings), cz - rz*math.cos(math.pi*k/rings)) for k in range(rings+1)], n, m)
    def prism(s, prof, axis, a, b, m):
        n = len(prof)
        def P(u, v, t):
            return (u, t, v) if axis == 'y' else ((t, u, v) if axis == 'x' else (u, v, t))
        pts = [P(u, v, a) for u, v in prof] + [P(u, v, b) for u, v in prof]
        fa = tuple(range(n)); fb = tuple(range(n, 2*n))
        faces = []
        if axis == 'y':
            faces += [fa, tuple(reversed(fb))]
            for i in range(n):
                j = (i+1) % n; faces.append((j, i, n+i, n+j))
        else:
            faces += [tuple(reversed(fa)), fb]
            for i in range(n):
                j = (i+1) % n; faces.append((i, j, n+j, n+i))
        s.add(pts, faces, m)
    def build(s):
        me = bpy.data.meshes.new(s.name)
        me.from_pydata(s.v, [], s.f)
        for n in s.mats: me.materials.append(get_mat(n))
        me.polygons.foreach_set("material_index", s.fm)
        me.polygons.foreach_set("use_smooth", s.fs)
        me.update()
        if s.recalc:
            bm = bmesh.new(); bm.from_mesh(me)
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
            bm.to_mesh(me); bm.free()
        uv = me.uv_layers.new(name="UVMap")
        for poly in me.polygons:
            nx, ny, nz = (abs(c) for c in poly.normal)
            for li in poly.loop_indices:
                co = me.vertices[me.loops[li].vertex_index].co
                if nz >= nx and nz >= ny: uv.data[li].uv = (co.x*0.25, co.y*0.25)
                elif nx >= ny: uv.data[li].uv = (co.y*0.25, co.z*0.25)
                else: uv.data[li].uv = (co.x*0.25, co.z*0.25)
        me.validate()
        old = bpy.data.objects.get(s.name)
        if old: bpy.data.objects.remove(old, do_unlink=True)
        ob = bpy.data.objects.new(s.name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob

def sides(b, n=4):
    for k in range(n):
        b.push(Matrix.Rotation(math.pi/2*k, 4, 'Z')); yield k; b.pop()

def arch_prof(x, z0, w, h, seg=5):
    zs = z0 + h - 0.866*w
    pts = [(x - w/2, z0), (x + w/2, z0)]
    for i in range(seg+1):
        t = math.radians(60*i/seg); pts.append((x - w/2 + w*math.cos(t), zs + w*math.sin(t)))
    for i in range(1, seg+1):
        t = math.radians(120 + 60*i/seg); pts.append((x + w/2 + w*math.cos(t), zs + w*math.sin(t)))
    return pts

def arch(b, x, z0, w, h, y, depth, m, frame=None, fw=0.35):
    if frame:
        b.prism(arch_prof(x, z0, w + 2*fw, h + fw*1.4), 'y', y - depth*0.6, y + 0.05, frame)
    b.prism(arch_prof(x, z0, w, h), 'y', y - depth, y + 0.05, m)

def pinnacle(b, x, y, z0, s, h, m="Stone"):
    b.box(x, y, z0, s, s, h*0.4, m)
    b.frustum(x, y, z0 + h*0.4, s*1.25, s*1.25, s*1.25, s*1.25, h*0.06, m)
    b.frustum(x, y, z0 + h*0.46, s, s, 0, 0, h*0.54, m)

def crenel(b, z0, half, n, hh, t, m="Stone"):
    seg = 2*half/n
    for _ in sides(b):
        for i in range(0, n, 2):
            b.box(-half + (i+0.5)*seg, -half + t, z0, seg*0.5, t, hh, m)

def cornice(b, z, half, out, h, m="Stone"):
    b.frustum(0, 0, z, half + out*0.2, half + out*0.2, half + out, half + out, h*0.6, m)
    b.box(0, 0, z + h*0.6, half + out, half + out, h*0.4, m)

# ---------------------------------------------------------------- building modules
def base_arcade():
    b = B("SM_Base_Arcade"); b.box(0, 0, 0, F, F, 12, "Stone"); b.box(0, 0, 0, F+0.45, F+0.45, 1.0, "Stone")
    for _ in sides(b):
        for i in range(5):
            x = -9.2 + i*4.6
            arch(b, x, 1.0, 3.0, 7.6, -F, 0.3, "Glow", "Stone")
        for i in range(6):
            x = -11.5 + i*4.6
            b.box(x, -F - 0.3, 1.0, 0.42, 0.3, 9.6, "Stone")
            b.frustum(x, -F - 0.3, 10.6, 0.42, 0.3, 0.7, 0.5, 0.5, "Stone")
    cornice(b, 10.9, F, 0.9, 1.1); return b.build()

def base_deco():
    b = B("SM_Base_Deco"); b.box(0, 0, 0, F, F, 12, "Stone"); b.box(0, 0, 0, F+0.35, F+0.35, 0.8, "Stone")
    for _ in sides(b):
        for k, (w, hh, d) in enumerate([(4.2, 10.0, 0.35), (3.3, 9.0, 0.6), (2.4, 8.0, 0.85)]):
            b.box(0, -F - d/2, 0.8, w, d/2, hh, "Stone")
        b.box(0, -F - 0.9, 0.8, 1.6, 0.06, 6.4, "Glow")
        for x in (-8.6, -6.0, 6.0, 8.6):
            b.box(x, -F - 0.12, 2.2, 0.75, 0.12, 7.4, "Glow")
            b.box(x, -F - 0.2, 9.6, 1.0, 0.2, 0.5, "Stone"); b.box(x, -F - 0.2, 1.6, 1.0, 0.2, 0.6, "Stone")
        for x in (-11.2, -7.3, -4.7, 4.7, 7.3, 11.2):
            b.frustum(x, -F - 0.3, 0.8, 0.4, 0.3, 0.3, 0.2, 10.6, "Stone")
    for z, o in ((11.0, 0.3), (11.5, 0.6)): b.box(0, 0, z, F+o, F+o, 0.5, "Stone")
    return b.build()

def mid_buttress():
    b = B("SM_Mid_Buttress"); b.box(0, 0, 0, F, F, 16, "Facade")
    for _ in sides(b):
        b.frustum(-F + 0.5, -F + 0.5, 0, 1.3, 1.3, 1.0, 1.0, 16, "Stone")
        for x in (-4.0, 4.0):
            b.frustum(x, -F - 0.3, 0, 0.5, 0.45, 0.4, 0.25, 15.2, "Stone")
            b.frustum(x, -F - 0.25, 15.2, 0.55, 0.4, 0.05, 0.05, 0.8, "Stone")
        b.box(0, -F - 0.15, 0, F, 0.15, 0.45, "Stone")
    return b.build()

def mid_plain():
    b = B("SM_Mid_Plain"); b.box(0, 0, 0, F, F, 16, "Facade")
    for _ in sides(b):
        for i in range(8):
            b.box(-F + 0.45, -F + 0.45, i*2.0 + 0.1, 0.75 if i % 2 else 0.6, 0.75 if i % 2 else 0.6, 1.8, "Stone")
        b.box(0, -F - 0.2, 15.4, F, 0.2, 0.6, "Stone")
        b.box(0, -F - 0.1, 7.6, F, 0.1, 0.3, "Stone")
    return b.build()

def mid_deco():
    b = B("SM_Mid_Deco"); b.box(0, 0, 0, F, F, 16, "Facade")
    for _ in sides(b):
        b.box(0, -F - 0.4, 0, 4.2, 0.4, 16, "Facade")
        for x in (-10.8, -7.8, -4.6, 4.6, 7.8, 10.8):
            b.box(x, -F - 0.28, 0, 0.28, 0.28, 16, "Stone")
        for x in (-1.4, 1.4): b.box(x, -F - 0.95, 0, 0.22, 0.18, 16, "Stone")
        b.box(-F + 0.3, -F + 0.3, 0, 0.9, 0.9, 16, "Stone")
    return b.build()

def setback():
    b = B("SM_Setback"); b.box(0, 0, 0, F, F, 2.6, "Stone"); cornice(b, 1.6, F, 1.0, 1.0)
    b.box(0, 0, 2.6, F*0.75, F*0.75, 3.4, "Facade")
    crenel(b, 2.6, F + 0.8, 14, 1.1, 0.3)
    for _ in sides(b):
        pinnacle(b, -F - 0.1, -F - 0.1, 2.6, 0.75, 7.5)
        b.frustum(0, -F - 0.9, 1.3, 0.35, 0.5, 0.2, 1.3, 0.7, "Stone", 0, -0.9)
    return b.build()

def crown_parapet():
    b = B("SM_Crown_Parapet"); b.box(0, 0, 0, F, F, 1.2, "Stone"); b.box(0, 0, 1.2, F - 0.7, F - 0.7, 0.05, "Roof")
    crenel(b, 1.2, F, 12, 0.9, 0.35)
    for _ in sides(b): b.box(-F + 0.6, -F + 0.6, 1.2, 0.7, 0.7, 1.6, "Stone")
    for dx, dy in ((-1, -1), (1, -1), (1, 1), (-1, 1)): b.cyl(-5 + dx*1.7, 4 + dy*1.7, 1.2, 0.12, 0.12, 2.6, 6, "Metal")
    b.cyl(-5, 4, 3.8, 2.4, 2.4, 3.4, 12, "Roof"); b.cyl(-5, 4, 7.2, 2.6, 0.1, 1.5, 12, "Roof")
    b.box(5, -3, 1.2, 2.4, 3.0, 3.2, "Stone"); b.box(5, -6.05, 1.2, 0.7, 0.06, 2.2, "Glow")
    b.cyl(6.5, 6.5, 1.2, 0.09, 0.05, 10, 6, "Metal"); b.box(6.5, 6.5, 8.0, 0.9, 0.04, 0.04, "Metal")
    return b.build()

def crown_spire():
    b = B("SM_Crown_Spire")
    b.box(0, 0, 0, F*0.8, F*0.8, 8, "Facade"); cornice(b, 7.3, F*0.8, 0.6, 0.7)
    b.box(0, 0, 8, F*0.55, F*0.55, 7, "Facade"); cornice(b, 14.4, F*0.55, 0.5, 0.6)
    for _ in sides(b):
        pinnacle(b, -F*0.8 + 0.2, -F*0.8 + 0.2, 8, 0.6, 6.5); pinnacle(b, -F*0.55 + 0.2, -F*0.55 + 0.2, 15, 0.5, 6)
        arch(b, 0, 9.0, 2.2, 5.0, -F*0.55, 0.25, "Glow", "Stone", 0.25)
    b.cyl(0, 0, 15, 4.6, 4.6, 5, 8, "Stone", False)
    for k in range(8):
        b.push(Matrix.Rotation(math.pi/4*k + math.pi/8, 4, 'Z')); b.box(4.3, 0, 16, 0.08, 0.55, 3.0, "Glow"); b.pop()
    b.cyl(0, 0, 20, 5.0, 4.4, 0.6, 8, "Stone", False)
    b.cyl(0, 0, 20.6, 4.4, 0.18, 25, 8, "Roof", False); b.cyl(0, 0, 45.6, 0.12, 0.03, 6.4, 6, "Metal")
    return b.build()

def crown_gable():
    b = B("SM_Crown_Gable"); b.box(0, 0, 0, F, F, 1.0, "Stone"); cornice(b, 0.5, F, 0.6, 0.6)
    b.frustum(0, 0, 1.1, F + 0.5, F + 0.5, F*0.55, 0.15, 12.5, "Roof")
    for sx in (-1, 1):
        for x in (-5.0, 5.0):
            b.push(Matrix.Rotation(0 if sx < 0 else math.pi, 4, 'Z'))
            b.box(x, -F*0.72, 2.5, 1.2, 1.6, 2.6, "Stone"); b.box(x, -F*0.72 - 1.62, 2.9, 0.75, 0.05, 1.8, "Glow")
            b.prism([(x - 1.5, 5.1), (x + 1.5, 5.1), (x, 7.2)], 'y', -F*0.72 - 1.8, -F*0.72 + 2.6, "Roof")
            b.pop()
    b.box(-6.5, 0, 9, 0.8, 1.1, 6.5, "Stone"); b.box(6.5, 2, 9, 0.8, 1.1, 5.5, "Stone")
    b.cyl(0, 0, 13.4, 0.1, 0.02, 4, 6, "Metal")
    return b.build()

def crown_deco():
    b = B("SM_Crown_Deco"); z = 0
    for sc, h, m in ((0.85, 6, "Facade"), (0.65, 6, "Facade"), (0.45, 5, "Facade"), (0.28, 4, "Stone")):
        hf = F*sc; b.box(0, 0, z, hf, hf, h, m); b.box(0, 0, z + h - 0.4, hf + 0.25, hf + 0.25, 0.4, "Stone")
        for _ in sides(b):
            b.frustum(-hf, -hf, z, 0.6, 0.6, 0.35, 0.35, h + 1.5, "Stone")
            b.frustum(0, -hf - 0.2, z, 0.9, 0.25, 0.5, 0.15, h + 1.0, "Stone")
        z += h
    b.cyl(0, 0, z, 0.9, 0.5, 2, 8, "Stone", False); b.cyl(0, 0, z + 2, 0.32, 0.08, 12, 8, "Metal")
    b.ball(0, 0, z + 14.2, 0.28, 0.28, 8, 4, "Beacon")
    return b.build()

def crown_dome():
    b = B("SM_Crown_Dome"); b.box(0, 0, 0, F, F, 1.5, "Stone"); cornice(b, 0.8, F, 0.5, 0.7)
    r = F*0.72; b.cyl(0, 0, 1.5, r, r, 5, 16, "Stone")
    for k in range(16):
        b.push(Matrix.Rotation(math.pi/8*k + math.pi/16, 4, 'Z')); b.box(r - 0.02, 0, 2.3, 0.08, 0.5, 3.2, "Glow"); b.pop()
    b.cyl(0, 0, 6.5, r + 0.4, r + 0.1, 0.5, 16, "Stone"); b.dome(0, 0, 7, r, 1.1, 16, 6, "Roof")
    top = 7 + r*1.1; b.cyl(0, 0, top - 0.3, 1.5, 1.5, 3.0, 8, "Glow", False); b.cyl(0, 0, top + 2.7, 1.9, 0.05, 3.2, 8, "Roof", False)
    b.cyl(0, 0, top + 5.9, 0.07, 0.02, 3.5, 6, "Metal")
    for _ in sides(b): pinnacle(b, -F + 0.9, -F + 0.9, 1.5, 0.7, 6)
    return b.build()

def crown_clock():
    b = B("SM_Crown_Clock"); hf = F*0.7
    b.box(0, 0, 0, F, F, 1.2, "Stone"); cornice(b, 0.5, F, 0.5, 0.7)
    b.box(0, 0, 1.2, hf, hf, 17, "Stone"); cornice(b, 17.2, hf, 0.7, 1.0)
    for _ in sides(b):
        pts = [(5.2*math.cos(2*math.pi*i/20), 10.2 + 5.2*math.sin(2*math.pi*i/20)) for i in range(20)]
        b.prism(pts, 'y', -hf - 0.25, -hf + 0.05, "Stone")
        pts = [(4.6*math.cos(2*math.pi*i/20), 10.2 + 4.6*math.sin(2*math.pi*i/20)) for i in range(20)]
        b.prism(pts, 'y', -hf - 0.4, -hf, "Glow")
        b.push(Matrix.Translation((0, -hf - 0.45, 10.2)))
        b.push(Matrix.Rotation(math.radians(35), 4, 'Y')); b.box(0, 0, -0.3, 0.14, 0.04, 3.0, "Metal"); b.pop()
        b.push(Matrix.Rotation(math.radians(-70), 4, 'Y')); b.box(0, 0, -0.3, 0.1, 0.04, 4.1, "Metal"); b.pop()
        b.pop()
        pinnacle(b, -hf - 0.2, -hf - 0.2, 18.2, 0.8, 9)
        arch(b, -4.6, 2.2, 1.5, 4.2, -hf, 0.2, "Glow", "Stone", 0.2); arch(b, 4.6, 2.2, 1.5, 4.2, -hf, 0.2, "Glow", "Stone", 0.2)
    b.frustum(0, 0, 18.2, hf*0.92, hf*0.92, 0, 0, 15, "Roof"); b.cyl(0, 0, 33, 0.1, 0.02, 4, 6, "Metal")
    return b.build()

# ---------------------------------------------------------------- landmarks and industry
def cathedral():
    b = B("SM_Cathedral")   # footprint x:[-22,22], y:[-45,45]; front faces -Y
    b.box(0, 5, 0, 13, 38, 30, "Stone")
    b.prism([(-13.6, 30), (13.6, 30), (0, 46)], 'y', -33, 43.5, "Roof")
    b.box(0, 12, 0, 22, 8, 26, "Stone"); b.prism([(-8, 26), (8, 26), (0, 36)], 'x', -22.4, 22.4, "Roof")
    for sx in (-1, 1):
        b.prism([(p[0] + 12, p[1]) for p in arch_prof(0, 6, 5, 15)], 'x', sx*22.0 - 0.2, sx*22.0 + 0.2, "Glow")
        for y in range(-24, 41, 9):
            if 2 < y < 22: continue
            x = sx*13
            b.box(x + sx*4.6, y, 0, 1.0, 1.1, 20, "Stone"); pinnacle(b, x + sx*4.6, y, 20, 0.8, 9)
            n = 5
            for i in range(n):
                t = i/(n - 1); b.box(x + sx*(0.4 + 3.6*(1 - t)), y, 17 + 6*t, 0.75, 0.4, 1.1, "Stone")
            b.box(x + sx*0.1, y, 0, 0.5, 0.9, 30, "Stone")
        for y in range(-20, 40, 9):
            if y in (7, 16): continue
            b.prism([(p[0] + y + 0.5, p[1]) for p in arch_prof(0, 6, 3.2, 17)], 'x', sx*13 - 0.15, sx*13 + 0.15, "Glow")
        # west towers
        tx = sx*15.0
        b.box(tx, -38, 0, 7, 7, 62, "Stone")
        for z in (20, 40, 61): b.box(tx, -38, z, 7.5, 7.5, 0.9, "Stone")
        for dx, dy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            b.frustum(tx + dx*6.6, -38 + dy*6.6, 0, 1.3, 1.3, 0.9, 0.9, 62, "Stone"); pinnacle(b, tx + dx*6.4, -38 + dy*6.4, 62, 1.0, 13)
        b.lathe(tx, -38, [(6.6, 62), (6.0, 63), (0.25, 96)], 8, "Roof", False); b.cyl(tx, -38, 96, 0.14, 0.03, 6, 6, "Metal")
        for z in (24, 44):
            arch(b, tx, z, 2.6, 11, -45, 0.3, "Glow", "Stone", 0.3)
            b.prism([(p[0] - 38, p[1]) for p in arch_prof(0, z, 2.6, 11)], 'x', tx + sx*7 - 0.2, tx + sx*7 + 0.2, "Glow")
    b.box(0, -38, 0, 8.5, 5.5, 34, "Stone")
    b.prism([(-8.5, 34), (8.5, 34), (0, 44)], 'y', -44, -32.5, "Stone")
    pts = [(7.0*math.cos(2*math.pi*i/24), 24 + 7.0*math.sin(2*math.pi*i/24)) for i in range(24)]
    b.prism(pts, 'y', -43.9, -43.4, "Stone")
    pts = [(6.2*math.cos(2*math.pi*i/24), 24 + 6.2*math.sin(2*math.pi*i/24)) for i in range(24)]
    b.prism(pts, 'y', -44.1, -43.5, "Glow")
    for k in range(8):
        b.push(Matrix.Translation((0, -44.15, 24)) @ Matrix.Rotation(math.pi/4*k, 4, 'Y')); b.box(0, 0, 0, 0.16, 0.06, 6.2, "Stone"); b.pop()
    for x, w, h in ((0, 4.2, 12), (-5.6, 2.2, 8), (5.6, 2.2, 8)): arch(b, x, 0, w, h, -43.5, 0.5, "Glow", "Stone", 0.5)
    b.cyl(0, 12, 36, 2.6, 2.4, 6, 8, "Stone", False); b.cyl(0, 12, 42, 2.8, 0.12, 30, 8, "Roof", False)
    b.lathe(0, 43.5, [(13, 0), (13, 26), (0.3, 36)], 10, "Stone", False)
    return b.build()

def warehouse():
    b = B("SM_Warehouse")    # 40 x 24 x 11 core, x:[-20,20] y:[-12,12]
    b.box(0, 0, 0, 20, 12, 11, "Brick"); b.box(0, 0, 0, 20.3, 12.3, 0.8, "Stone"); b.box(0, 0, 10.4, 20.25, 12.25, 0.6, "Stone")
    for i in range(4):
        x0 = -20 + i*10
        b.prism([(x0, 11), (x0 + 10, 11), (x0 + 2.2, 15.5)], 'y', -12, 12, "Roof")
        b.push(Matrix.Translation((x0 + 1.1, 0, 13.25)) @ Matrix.Rotation(math.atan2(2.2, 4.5), 4, 'Y'))
        b.box(-0.12, 0, -1.7, 0.06, 10.5, 3.4, "Glow"); b.pop()
    for x in (-13, 0, 13):
        b.box(x, -12.1, 0.8, 3.2, 0.12, 5.6, "Metal"); b.box(x, -12.2, 6.4, 3.6, 0.2, 0.5, "Stone")
        b.box(x, -12.15, 7.6, 0.6, 0.1, 0.5, "Glow")
    for x in range(-18, 19, 4):
        b.box(x, 12.08, 6.5, 1.1, 0.08, 1.4, "Glow"); b.box(x + 2, -12.1, 0, 0.35, 0.25, 11, "Brick")
    return b.build()

def smokestack():
    b = B("SM_Smokestack"); b.box(0, 0, 0, 4.2, 4.2, 5, "Brick")
    b.lathe(0, 0, [(3.3, 5), (2.2, 68), (2.5, 68.6), (2.5, 70)], 14, "Brick")
    for z in (30, 50, 66): b.cyl(0, 0, z, 3.5 - (z - 5)*0.0175 + 0.12, 3.5 - (z - 5)*0.0175 + 0.1, 0.5, 14, "Metal")
    for k in range(4):
        b.push(Matrix.Rotation(math.pi/2*k, 4, 'Z')); b.ball(2.65, 0, 69.5, 0.3, 0.3, 8, 4, "Beacon"); b.pop()
    return b.build()

def crane():
    b = B("SM_Crane")
    for x in (-8, 8):
        for y in (-6, 6): b.frustum(x, y, 0, 0.8, 0.8, 0.5, 0.5, 30, "Metal", -x*0.12, 0)
        b.box(x*0.88, 0, 14, 0.4, 6, 0.8, "Metal"); b.box(x*0.88, 0, 29, 0.5, 6.4, 1.0, "Metal")
    b.box(0, 0, 30, 8, 1.6, 1.6, "Metal"); b.box(10, 0, 30.2, 30, 1.2, 1.4, "Metal"); b.box(-14, 0, 30.2, 8, 2.2, 2.6, "Stone")
    b.box(4, 0, 27, 2.2, 1.8, 2.8, "Stone"); b.box(6.25, 0, 28, 0.05, 1.4, 1.2, "Glow")
    b.frustum(0, 0, 31.8, 1.2, 1.2, 0.3, 0.3, 14, "Metal")
    for xa in (36, -20):
        L = math.hypot(xa, 14); ang = math.atan2(14, abs(xa))
        b.push(Matrix.Translation((xa, 0, 31.6)) @ Matrix.Rotation((-1 if xa > 0 else 1)*(math.pi/2 - ang), 4, 'Y'))
        b.box(0, 0, 0, 0.12, 0.12, L, "Metal"); b.pop()
    b.cyl(30, 0, 12, 0.06, 0.06, 18, 6, "Metal"); b.box(30, 0, 10.5, 0.9, 0.9, 1.5, "Metal")
    b.ball(0, 0, 46.2, 0.35, 0.35, 8, 4, "Beacon"); b.ball(39.5, 0, 32, 0.3, 0.3, 8, 4, "Beacon")
    return b.build()

def bridge():
    b = B("SM_Bridge")    # 60 m span along X, deck top at z=0, 22 m wide
    b.box(0, 0, -1.6, 30, 11, 1.6, "Road"); b.box(0, 0, -3.4, 30, 9, 1.8, "Metal")
    for sy in (-1, 1):
        b.box(0, sy*9.6, 0, 30, 1.4, 0.2, "Stone"); b.box(0, sy*10.8, 0.2, 30, 0.12, 1.1, "Metal")
        for x in range(-28, 29, 4): b.box(x, sy*10.8, 0.2, 0.14, 0.16, 1.35, "Metal")
        b.box(0, sy*7.5, -30, 5, 2.6, 30, "Stone"); b.box(0, sy*7.5, -30, 6, 3.4, 6, "Stone")
        b.box(0, sy*9.4, 0, 3.2, 2.2, 26, "Stone")
        b.push(Matrix.Translation((0, sy*9.4, 0)))
        b.box(0, 0, 25.2, 3.7, 2.7, 0.9, "Stone")
        for dx, dy in ((-1, -1), (1, -1), (1, 1), (-1, 1)): pinnacle(b, dx*2.6, dy*1.8, 26.1, 0.5, 7)
        b.frustum(0, 0, 26.1, 2.2, 1.6, 0, 0, 12, "Roof"); b.box(0, -sy*2.25, 16, 0.6, 0.06, 2.2, "Glow")
        b.pop()
        for k in range(1, 12):
            t = k/12.0
            for dirx in (-1, 1):
                x = dirx*(3 + 27*t); z = 24*(1 - t)**2 + 1.2
                b.cyl(x, sy*10.8, 1.3, 0.05, 0.05, max(z - 1.3, 0.1), 5, "Metal")
                x2 = dirx*(3 + 27*(k - 1)/12.0); z2 = 24*(1 - (k - 1)/12.0)**2 + 1.2
                L = math.hypot(x - x2, z - z2); a = math.atan2(x - x2, z - z2)
                b.push(Matrix.Translation((x2, sy*10.8, z2)) @ Matrix.Rotation(a, 4, 'Y')); b.box(0, 0, 0, 0.09, 0.09, L, "Metal"); b.pop()
    b.box(0, 0, 21, 2.6, 9.4, 3, "Stone")
    return b.build()

# ---------------------------------------------------------------- street dressing
def street_lamp():
    b = B("SM_StreetLamp")   # arm reaches toward +X
    b.lathe(0, 0, [(0.26, 0), (0.24, 0.5), (0.13, 0.9), (0.1, 1.2), (0.075, 6.0)], 8, "Metal")
    b.push(Matrix.Translation((0, 0, 6.0)) @ Matrix.Rotation(math.radians(55), 4, 'Y')); b.box(0, 0, 0, 0.05, 0.05, 1.1, "Metal"); b.pop()
    b.box(1.25, 0, 6.6, 0.4, 0.045, 0.09, "Metal"); b.cyl(1.55, 0, 6.2, 0.02, 0.02, 0.4, 5, "Metal")
    b.frustum(1.55, 0, 5.72, 0.13, 0.13, 0.22, 0.22, 0.48, "Lamp"); b.frustum(1.55, 0, 6.2, 0.3, 0.3, 0.03, 0.03, 0.22, "Metal")
    b.box(1.55, 0, 5.68, 0.15, 0.15, 0.04, "Metal")
    return b.build()

def car():
    b = B("SM_Car")   # 1940s-style sedan, nose toward +X, wheels on z=0
    b.frustum(0, 0, 0.35, 2.35, 0.86, 2.3, 0.82, 0.55, "CarPaint")
    b.frustum(1.55, 0, 0.9, 0.8, 0.6, 0.65, 0.5, 0.28, "CarPaint", -0.05)
    b.frustum(-0.35, 0, 0.9, 1.25, 0.8, 0.8, 0.66, 0.62, "CarGlass", -0.12)
    b.box(-0.47, 0, 1.52, 0.8, 0.66, 0.05, "CarPaint"); b.frustum(-1.9, 0, 0.9, 0.45, 0.7, 0.2, 0.55, 0.25, "CarPaint", 0.2)
    for sy in (-1, 1):
        for x in (1.45, -1.45):
            b.push(Matrix.Translation((x, sy*0.82, 0.36)) @ Matrix.Rotation(math.pi/2, 4, 'X'))
            b.cyl(0, 0, -0.11, 0.36, 0.36, 0.22, 12, "Tire")
            b.pop()
            b.frustum(x, sy*0.8, 0.5, 0.62, 0.16, 0.4, 0.14, 0.32, "CarPaint")
        b.push(Matrix.Translation((2.3, sy*0.58, 0.72)) @ Matrix.Rotation(math.pi/2, 4, 'Y')); b.cyl(0, 0, 0, 0.13, 0.11, 0.1, 10, "Head"); b.pop()
        b.box(-2.36, sy*0.62, 0.62, 0.03, 0.1, 0.07, "Tail")
    b.box(2.36, 0, 0.5, 0.04, 0.5, 0.2, "Metal"); b.box(2.42, 0, 0.3, 0.05, 0.9, 0.07, "Metal"); b.box(-2.42, 0, 0.3, 0.05, 0.9, 0.07, "Metal")
    return b.build()

def fire_escape():
    b = B("SM_FireEscape")   # hangs on a wall at y=0, sticks out toward -Y, 4 floors of 3.8 m
    for i in range(4):
        z = 3.2 + i*3.8
        b.box(0, -0.65, z, 2.4, 0.6, 0.07, "Metal"); b.box(0, -1.25, z + 1.0, 2.4, 0.03, 0.04, "Metal"); b.box(0, -1.25, z + 0.5, 2.4, 0.02, 0.03, "Metal")
        for x in (-2.4, -1.2, 0, 1.2, 2.4): b.box(x, -1.25, z, 0.03, 0.03, 1.04, "Metal")
        for x in (-2.4, 2.4): b.box(x, -0.65, z + 1.0, 0.03, 0.6, 0.04, "Metal"); b.box(x, -0.3, z - 0.6, 0.04, 0.04, 0.6, "Metal")
        if i < 3:
            d = 1 if i % 2 == 0 else -1; L = math.hypot(3.6, 3.8); a = math.atan2(3.6*d, 3.8)
            b.push(Matrix.Translation((-1.8*d, -0.75, z + 0.05)) @ Matrix.Rotation(a, 4, 'Y')); b.box(0, 0, 0, 0.05, 0.32, L, "Metal"); b.pop()
    for x in (-0.25, 0.25): b.box(2.0 + x, -0.95, 0.9, 0.025, 0.025, 2.4, "Metal")
    for k in range(7): b.box(2.0, -0.95, 1.0 + k*0.33, 0.25, 0.02, 0.02, "Metal")
    return b.build()

def glyph_mesh(ch, size, extrude):
    cu = bpy.data.curves.new("tmpfont", 'FONT'); cu.body = ch; cu.size = size; cu.extrude = extrude; cu.align_x = 'CENTER'
    ob = bpy.data.objects.new("tmpfont", cu); bpy.context.scene.collection.objects.link(ob)
    dg = bpy.context.evaluated_depsgraph_get(); dg.update()
    ev = ob.evaluated_get(dg); me = ev.to_mesh()
    verts = [tuple(v.co) for v in me.vertices]; faces = [tuple(p.vertices) for p in me.polygons]
    ev.to_mesh_clear(); bpy.data.objects.remove(ob); bpy.data.curves.remove(cu)
    return verts, faces

def neon(word):
    b = B("SM_Neon_" + word); n = len(word); lh = 1.25; H = n*lh + 0.5
    b.box(1.1, 0, 0, 0.8, 0.12, H, "Metal")
    for z in (0.3, H - 0.3): b.box(0.15, 0, z, 0.18, 0.04, 0.05, "Metal")
    for sy in (-1, 1):
        for x in (0.36, 1.84): b.box(x, sy*0.14, 0.12, 0.03, 0.03, H - 0.24, "Neon")
        for z in (0.1, H - 0.16): b.box(1.1, sy*0.14, z, 0.76, 0.03, 0.03, "Neon")
    for i, ch in enumerate(word):
        v, f = glyph_mesh(ch, 1.15, 0.035)
        cz = H - 0.25 - (i + 1)*lh + 0.2
        b.push(Matrix.Translation((1.1, -0.15, cz)) @ Matrix.Rotation(math.pi/2, 4, 'X')); b.add(v, f, "Neon"); b.pop()
        b.push(Matrix.Translation((1.1, 0.15, cz)) @ Matrix.Rotation(math.pi, 4, 'Z') @ Matrix.Rotation(math.pi/2, 4, 'X')); b.add(v, f, "Neon"); b.pop()
    return b.build()

def gargoyle():
    b = B("SM_Gargoyle")   # hunched winged figure on a plinth, looking out along +X, about 2.3 m tall
    b.box(0, 0, 0, 0.6, 0.5, 0.3, "Stone")
    b.frustum(0.0, 0, 0.3, 0.26, 0.28, 0.2, 0.33, 0.85, "Stone", 0.32)
    b.box(0.52, 0, 1.12, 0.19, 0.17, 0.3, "Stone"); b.frustum(0.74, 0, 1.13, 0.1, 0.11, 0.07, 0.08, 0.16, "Stone", 0.06)
    b.box(0.6, 0, 1.36, 0.12, 0.19, 0.06, "Stone")
    for sy in (-1, 1):
        b.box(-0.12, sy*0.33, 0.3, 0.3, 0.15, 0.5, "Stone")
        b.frustum(0.5, sy*0.3, 0.3, 0.075, 0.075, 0.1, 0.1, 0.78, "Stone", -0.14)
        b.box(0.56, sy*0.3, 0.3, 0.13, 0.1, 0.09, "Stone")
        b.frustum(0.44, sy*0.12, 1.4, 0.05, 0.05, 0.01, 0.01, 0.36, "Stone", -0.16, sy*0.06)
        b.frustum(-0.22, sy*0.3, 0.95, 0.3, 0.035, 0.05, 0.02, 1.25, "Stone", -0.6, sy*0.42)
        b.frustum(-0.32, sy*0.34, 0.5, 0.34, 0.03, 0.3, 0.025, 0.6, "Stone", -0.22, sy*0.2)
    return b.build()

def water_tower():
    b = B("SM_WaterTower")
    for dx, dy in ((-1, -1), (1, -1), (1, 1), (-1, 1)): b.frustum(dx*1.6, dy*1.6, 0, 0.1, 0.1, 0.1, 0.1, 3.0, "Metal", -dx*0.2, -dy*0.2)
    b.box(0, 0, 2.9, 1.9, 1.9, 0.15, "Metal"); b.lathe(0, 0, [(2.1, 3.05), (2.25, 6.6)], 14, "Roof"); b.cyl(0, 0, 6.6, 2.45, 0.08, 1.6, 14, "Roof")
    for z in (3.6, 4.8, 6.0): b.cyl(0, 0, z, 2.3, 2.3, 0.1, 14, "Metal")
    return b.build()

# ---------------------------------------------------------------- characters (origin at the joint, limbs hang down -Z, front is +X)
def hero_parts():
    out = []
    b = B("SM_Hero_Torso")     # origin at pelvis centre
    b.push(Matrix.Diagonal((0.72, 1.0, 1.0, 1.0)))
    b.lathe(0, 0, [(0.115, -0.1), (0.15, -0.02), (0.135, 0.12), (0.13, 0.2), (0.165, 0.36), (0.175, 0.46), (0.12, 0.535), (0.055, 0.56)], 12, "HeroSuit")
    b.lathe(0, 0, [(0.185, 0.16), (0.15, 0.24), (0.18, 0.38), (0.192, 0.47), (0.14, 0.545)], 12, "HeroCoat", True, False)
    b.cyl(0, 0, 0.115, 0.142, 0.142, 0.04, 12, "HeroGlow")
    for sy in (-1, 1):
        b.push(Matrix.Translation((0.02, sy*0.075, 0.52)) @ Matrix.Rotation(sy*math.radians(-28), 4, 'X') @ Matrix.Rotation(math.radians(12), 4, 'Y'))
        b.frustum(0, 0, 0, 0.075, 0.012, 0.05, 0.01, 0.13, "HeroCoat"); b.pop()
        b.ball(0, sy*0.2, 0.47, 0.065, 0.06, 8, 5, "HeroCoat")
    out.append(b.build())
    b = B("SM_Hero_Head")      # origin at base of neck
    b.cyl(0, 0, -0.02, 0.05, 0.045, 0.08, 10, "HeroSuit"); b.ball(0.01, 0, 0.165, 0.098, 0.125, 14, 8, "HeroSuit")
    for sy in (-1, 1):
        b.push(Matrix.Translation((0.088, sy*0.042, 0.175)) @ Matrix.Rotation(sy*math.radians(24), 4, 'Z') @ Matrix.Rotation(sy*math.radians(-14), 4, 'X'))
        b.prism([(-0.034, -0.012), (0.03, -0.02), (0.038, 0.02), (-0.03, 0.012)], 'x', -0.004, 0.012, "HeroGlow"); b.pop()
    out.append(b.build())
    b = B("SM_Hero_UpperArm"); b.ball(0, 0, 0, 0.058, 0.058, 8, 5, "HeroCoat"); b.lathe(0, 0, [(0.042, -0.3), (0.056, -0.02)], 10, "HeroCoat"); out.append(b.build())
    b = B("SM_Hero_Forearm"); b.lathe(0, 0, [(0.034, -0.27), (0.047, -0.02), (0.045, 0.0)], 10, "HeroSuit"); b.cyl(0, 0, -0.2, 0.044, 0.04, 0.05, 10, "HeroGlow")
    b.frustum(0, 0, -0.36, 0.03, 0.04, 0.035, 0.036, 0.09, "HeroSuit"); out.append(b.build())
    b = B("SM_Hero_Thigh"); b.ball(0, 0, 0, 0.085, 0.085, 8, 5, "HeroSuit"); b.lathe(0, 0, [(0.058, -0.45), (0.085, -0.03)], 10, "HeroSuit"); out.append(b.build())
    b = B("SM_Hero_Shin"); b.lathe(0, 0, [(0.04, -0.43), (0.062, -0.15), (0.056, 0.0)], 10, "HeroSuit"); b.cyl(0, 0, -0.3, 0.058, 0.05, 0.035, 10, "HeroGlow")
    b.frustum(0.05, 0, -0.5, 0.12, 0.05, 0.07, 0.045, 0.08, "HeroSuit", -0.04); out.append(b.build())
    b = B("SM_Hero_CoatTail")  # origin at the waist, hangs down and back
    for sy in (-1, 1):
        b.push(Matrix.Translation((-0.11, sy*0.07, 0)) @ Matrix.Rotation(math.radians(-8), 4, 'Y') @ Matrix.Rotation(sy*math.radians(6), 4, 'X'))
        b.frustum(0, 0, -0.5, 0.012, 0.105, 0.016, 0.07, 0.5, "HeroCoat"); b.pop()
    out.append(b.build())
    return out

def ped_parts():
    out = []
    b = B("SM_Ped_Body")       # origin at the hips; trench coat, head and fedora in one piece
    b.push(Matrix.Diagonal((0.78, 1.0, 1.0, 1.0)))
    b.lathe(0, 0, [(0.27, -0.5), (0.22, -0.1), (0.185, 0.14), (0.2, 0.2), (0.225, 0.42), (0.215, 0.52), (0.1, 0.6)], 12, "Coat")
    b.cyl(0, 0, 0.13, 0.2, 0.2, 0.06, 12, "Hat")
    for sy in (-1, 1):
        b.ball(0, sy*0.235, 0.5, 0.075, 0.07, 8, 5, "Coat")
        b.push(Matrix.Translation((0.03, sy*0.085, 0.58)) @ Matrix.Rotation(sy*math.radians(-22), 4, 'X') @ Matrix.Rotation(math.radians(10), 4, 'Y'))
        b.frustum(0, 0, 0, 0.085, 0.014, 0.06, 0.012, 0.13, "Coat"); b.pop()
    b.ball(0.01, 0, 0.76, 0.095, 0.115, 12, 7, "Skin")
    b.push(Matrix.Translation((0.01, 0, 0.82)) @ Matrix.Rotation(math.radians(7), 4, 'Y'))
    b.lathe(0, 0, [(0.2, 0.0), (0.205, 0.012), (0.1, 0.02)], 14, "Hat"); b.lathe(0, 0, [(0.104, 0.0), (0.098, 0.1), (0.07, 0.125)], 14, "Hat")
    b.cyl(0, 0, 0.012, 0.106, 0.104, 0.028, 14, "Coat"); b.pop()
    out.append(b.build())
    b = B("SM_Ped_Leg"); b.lathe(0, 0, [(0.058, -0.84), (0.08, -0.05), (0.07, 0.0)], 10, "Trousers"); b.frustum(0.05, 0, -0.92, 0.13, 0.05, 0.08, 0.045, 0.08, "Shoe", -0.04); out.append(b.build())
    b = B("SM_Ped_Arm"); b.ball(0, 0, 0, 0.065, 0.065, 8, 5, "Coat"); b.lathe(0, 0, [(0.048, -0.56), (0.062, -0.02)], 10, "Coat"); b.ball(0, 0, -0.6, 0.04, 0.05, 8, 5, "Skin"); out.append(b.build())
    b = B("SM_Ped_Umbrella")   # origin at the grip
    b.cyl(0, 0, -0.08, 0.012, 0.012, 1.0, 6, "Metal"); b.lathe(0, 0, [(0.62, 0.72), (0.5, 0.82), (0.25, 0.9), (0.02, 0.94)], 8, "Umbrella", False, False)
    b.lathe(0, 0, [(0.02, 0.93), (0.25, 0.89), (0.5, 0.81), (0.62, 0.71)], 8, "Umbrella", False, False); b.recalc = False
    out.append(b.build())
    return out

def utility():
    out = []
    b = B("SM_Ref_Cube"); b.box(0, 0, 0, 0.5, 0.5, 1.0, "Stone"); out.append(b.build())
    # rain shell: open cylinder, radius 1, height 2 centred on origin, UV u around, v up
    me = bpy.data.meshes.new("SM_RainShell"); n = 24; v = []; f = []
    for i in range(n + 1):
        a = 2*math.pi*i/n; v += [(math.cos(a), math.sin(a), -1), (math.cos(a), math.sin(a), 1)]
    for i in range(n): f.append((2*i, 2*i + 2, 2*i + 3, 2*i + 1))
    me.from_pydata(v, [], f); me.materials.append(get_mat("Rain")); uv = me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        for li in poly.loop_indices:
            vi = me.loops[li].vertex_index; uv.data[li].uv = ((vi//2)/n, vi % 2)
    old = bpy.data.objects.get("SM_RainShell")
    if old: bpy.data.objects.remove(old, do_unlink=True)
    ob = bpy.data.objects.new("SM_RainShell", me); bpy.context.scene.collection.objects.link(ob); out.append(ob)
    return out

GROUPS = {
    "buildings": lambda: [base_arcade(), base_deco(), mid_buttress(), mid_plain(), mid_deco(), setback(), crown_parapet(),
                          crown_spire(), crown_gable(), crown_deco(), crown_dome(), crown_clock()],
    "landmarks": lambda: [cathedral(), warehouse(), smokestack(), crane(), bridge(), water_tower()],
    "street": lambda: [street_lamp(), car(), fire_escape(), gargoyle()] + [neon(w) for w in ("JAZZ", "HOTEL", "BAR", "DINER", "CLUB", "PAWN")],
    "characters": lambda: hero_parts() + ped_parts() + utility(),
}

def export(ob, outdir):
    for o in bpy.context.scene.objects: o.select_set(False)
    ob.select_set(True)
    win = bpy.context.window_manager.windows[0]
    ov = dict(window=win, screen=win.screen, scene=win.scene, view_layer=win.view_layer, selected_objects=[ob], active_object=ob, object=ob)
    area = next((a for a in win.screen.areas if a.type == 'VIEW_3D'), None)
    if area:
        ov['area'] = area; ov['region'] = next(r for r in area.regions if r.type == 'WINDOW')
    with bpy.context.temp_override(**ov):
        bpy.ops.export_scene.fbx(filepath=os.path.join(outdir, ob.name + ".fbx"), use_selection=True, object_types={'MESH'},
                                 mesh_smooth_type='FACE', use_mesh_modifiers=True, add_leaf_bones=False, bake_anim=False,
                                 axis_forward='-Z', axis_up='Y', apply_unit_scale=True)

def build_group(name, outdir=None):
    info = {}
    for ob in GROUPS[name]():
        bb = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
        info[ob.name] = {"min": [round(min(p[i] for p in bb), 2) for i in range(3)], "max": [round(max(p[i] for p in bb), 2) for i in range(3)],
                         "tris": sum(len(p.vertices) - 2 for p in ob.data.polygons), "slots": [m.name for m in ob.data.materials]}
        if outdir:
            os.makedirs(outdir, exist_ok=True); export(ob, outdir)
    return info
