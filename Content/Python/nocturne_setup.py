"""Nocturne first-run setup.

Runs once inside the Unreal Editor (started from init_unreal.py):
  1. imports the models in <Project>/SourceAssets into /Game/Nocturne/Meshes
  2. imports the sounds in SourceAssets/Audio into /Game/Nocturne/Audio
  3. imports the rigged characters in SourceAssets/Characters into /Game/Nocturne/Characters
  4. builds every material (building windows, wet streets, rain, neon, water, the hero's skins ...)

To run it again by hand, open Window > Output Log, switch the box at the bottom to Python and type:
    import nocturne_setup; nocturne_setup.run(force=True)
A log is written to <Project>/Saved/NocturneSetup.log
"""
import glob
import os
import traceback

import unreal

VERSION = "12"
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJ, "SourceAssets")
SAVED = os.path.join(PROJ, "Saved")
MARK = os.path.join(SAVED, "NocturneSetup_v%s.done" % VERSION)
LOGF = os.path.join(SAVED, "NocturneSetup.log")
MESH_DIR = "/Game/Nocturne/Meshes"
MAT_DIR = "/Game/Nocturne/Materials"
AUDIO_DIR = "/Game/Nocturne/Audio"
CHAR_DIR = "/Game/Nocturne/Characters"
# Raise this whenever the .wav files in SourceAssets/Audio change: every sound is then imported again over the old one.
AUDIO_VERSION = "2"
AUDIO_MARK = os.path.join(SAVED, "NocturneAudio_v%s.done" % AUDIO_VERSION)

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty
_lines = []
_problems = []


def log(msg, problem=False):
    _lines.append(str(msg))
    if problem:
        _problems.append(str(msg))
        unreal.log_warning("[Nocturne] " + str(msg))
    else:
        unreal.log("[Nocturne] " + str(msg))


def flush_log():
    try:
        os.makedirs(SAVED, exist_ok=True)
        with open(LOGF, "w") as f:
            f.write("\n".join(_lines))
    except Exception:
        pass


# --------------------------------------------------------------------------- importing
def import_file(path, dest):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("replace_existing", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    try:
        return [str(p) for p in (task.get_editor_property("imported_object_paths") or [])]
    except Exception:
        return []


def ensure_named(paths, cls, wanted_path):
    """Make sure an asset of class `cls` exists at wanted_path, renaming an imported one if needed."""
    if eal.does_asset_exist(wanted_path):
        return True
    for p in paths:
        obj_path = p.split(".")[0]
        asset = unreal.load_asset(obj_path)
        if asset is not None and isinstance(asset, cls):
            if eal.rename_asset(obj_path, wanted_path):
                log("renamed %s -> %s" % (obj_path, wanted_path))
                return True
    return False


def import_meshes():
    files = sorted(glob.glob(os.path.join(SRC, "*.fbx")))
    log("%d model files found in %s" % (len(files), SRC))
    done = 0
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        want = MESH_DIR + "/" + name
        try:
            if not eal.does_asset_exist(want):
                paths = import_file(f, MESH_DIR)
                if not ensure_named(paths, unreal.StaticMesh, want):
                    log("model did not import: " + name, True)
                    continue
            done += 1
        except Exception:
            log("model import failed: %s\n%s" % (name, traceback.format_exc()), True)
    log("%d of %d models ready" % (done, len(files)))


def import_audio():
    files = sorted(glob.glob(os.path.join(SRC, "Audio", "*.wav")))
    refresh = not os.path.exists(AUDIO_MARK)
    fresh = 0
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        want = AUDIO_DIR + "/" + name
        try:
            if refresh or not eal.does_asset_exist(want):
                paths = import_file(f, AUDIO_DIR)
                if not ensure_named(paths, unreal.SoundWave, want):
                    log("sound did not import: " + name, True)
                    continue
                fresh += 1
            wave = unreal.load_asset(want)
            if wave is not None:
                wave.set_editor_property("looping", name.endswith("Loop"))
                eal.save_loaded_asset(wave)
        except Exception:
            log("sound import failed: %s\n%s" % (name, traceback.format_exc()), True)
    log("%d sounds processed, %d imported%s" % (len(files), fresh, " (sound set v%s)" % AUDIO_VERSION if refresh else ""))
    try:
        with open(AUDIO_MARK, "w") as fh:
            fh.write("done")
    except Exception:
        pass


def import_characters():
    """Each GLB in SourceAssets/Characters becomes SK_<Name> (+ A_<Name> if it carries an animation)."""
    files = sorted(glob.glob(os.path.join(SRC, "Characters", "*.glb")))
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        folder = CHAR_DIR + "/" + name
        try:
            if eal.does_asset_exist(CHAR_DIR + "/SK_" + name):
                continue
            import_file(f, folder)
            assets = [str(a).split(".")[0] for a in eal.list_assets(folder, recursive=True, include_folder=False)]
            got_mesh = got_anim = False
            for a in assets:
                obj = unreal.load_asset(a)
                if obj is None:
                    continue
                if isinstance(obj, unreal.SkeletalMesh) and not got_mesh:
                    got_mesh = eal.rename_asset(a, CHAR_DIR + "/SK_" + name)
                elif isinstance(obj, unreal.AnimSequence) and not got_anim:
                    got_anim = eal.rename_asset(a, CHAR_DIR + "/A_" + name)
            log("character %s: mesh=%s animation=%s (%d assets)" % (name, got_mesh, got_anim, len(assets)), not got_mesh)
        except Exception:
            log("character import failed: %s\n%s" % (name, traceback.format_exc()), True)


# --------------------------------------------------------------------------- material helpers
def new_material(name):
    path = MAT_DIR + "/" + name
    if eal.does_asset_exist(path):
        mat = unreal.load_asset(path)
        if mat is not None:
            mel.delete_all_material_expressions(mat)
            return mat
        eal.delete_asset(path)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())


def node(mat, cls_name, x, y, **props):
    cls = getattr(unreal, cls_name, None)
    if cls is None:
        log("material node type missing in this engine version: " + cls_name, True)
        return None
    e = mel.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        try:
            e.set_editor_property(k, v)
        except Exception as ex:
            log("could not set %s.%s: %s" % (cls_name, k, ex), True)
    return e


def scalar(mat, name, value, y):
    return node(mat, "MaterialExpressionScalarParameter", -1200, y, parameter_name=name, default_value=float(value))


def colour(mat, name, rgb, y):
    return node(mat, "MaterialExpressionVectorParameter", -1200, y, parameter_name=name,
                default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))


def const(mat, value, y):
    return node(mat, "MaterialExpressionConstant", -1200, y, r=float(value))


def const3(mat, rgb, y):
    return node(mat, "MaterialExpressionConstant3Vector", -1200, y, constant=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))


def world_pos(mat, y):
    return node(mat, "MaterialExpressionWorldPosition", -1200, y)


def normal_ws(mat, y):
    return node(mat, "MaterialExpressionVertexNormalWS", -1200, y)


def time(mat, y):
    return node(mat, "MaterialExpressionTime", -1200, y)


def camera_vector(mat, y):
    return node(mat, "MaterialExpressionCameraVectorWS", -1200, y)


def pixel_depth(mat, y):
    return node(mat, "MaterialExpressionPixelDepth", -1200, y)


def vertex_colour(mat, y):
    return node(mat, "MaterialExpressionVertexColor", -1200, y)


def world_space_normals(mat):
    try:
        mat.set_editor_property("tangent_space_normal", False)
    except Exception as ex:
        log("could not switch %s to world-space normals: %s" % (mat.get_name(), ex), True)


def instructions(mat):
    try:
        return int(mel.get_statistics(mat).num_pixel_shader_instructions)
    except Exception:
        return -1


def inst_random(mat, y):
    return node(mat, "MaterialExpressionPerInstanceRandom", -1200, y)


def inst_data(mat, index, default, y):
    e = node(mat, "MaterialExpressionPerInstanceCustomData", -1200, y, data_index=index, const_default_value=float(default))
    return e if e is not None else const(mat, default, y)


OUT_TYPES = {1: "CMOT_FLOAT1", 2: "CMOT_FLOAT2", 3: "CMOT_FLOAT3", 4: "CMOT_FLOAT4"}


def custom(mat, code, out, inputs, x=-600, y=0):
    """inputs: list of (hlsl_name, source_expression, source_output_name)."""
    c = node(mat, "MaterialExpressionCustom", x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, OUT_TYPES[out]))
    arr = []
    for name, _src, _o in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        arr.append(ci)
    c.set_editor_property("inputs", arr)
    for i, (name, src, o) in enumerate(inputs):
        if src is None:
            src = const(mat, 0.5, y + 40 * i)
            o = ""
        if not mel.connect_material_expressions(src, o, c, name):
            log("could not connect input %s on %s" % (name, mat.get_name()), True)
    return c


def out(mat, expr, prop, output=""):
    if expr is not None and not mel.connect_material_property(expr, output, prop):
        log("could not connect %s on %s" % (prop, mat.get_name()), True)


def finish(mat, instanced=True):
    if instanced:
        try:
            # The importer builds the kit as Nanite meshes, so the materials have to be allowed on them.
            mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_NANITE)
        except Exception as ex:
            log("could not flag %s for Nanite: %s" % (mat.get_name(), ex))
        try:
            mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
        except Exception:
            try:
                mat.set_editor_property("used_with_instanced_static_meshes", True)
            except Exception as ex:
                log("could not flag %s for instancing: %s" % (mat.get_name(), ex))
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)


# --------------------------------------------------------------------------- HLSL
HELPERS = """
struct FN {
    float h1(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    float vn(float2 p) {
        float2 i = floor(p);
        float2 f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(h1(i), h1(i + float2(1.0, 0.0)), f.x), lerp(h1(i + float2(0.0, 1.0)), h1(i + float2(1.0, 1.0)), f.x), f.y);
    }
    float blocks(float2 p, float seed, float rowH, float w0, float w1) {
        float row = floor(p.y / rowH);
        float rh = frac(sin(row * 91.7 + seed * 13.0) * 4375.85);
        float bw = lerp(w0, w1, rh);
        float x = p.x / bw + rh * 7.0;
        float2 b = float2(frac(x) * bw, frac(p.y / rowH) * rowH);
        float2 e = min(b, float2(bw, rowH) - b);
        return smoothstep(0.0, 3.0, min(e.x, e.y));
    }
    float open(float2 q, float arch) {
        float inx = step(0.2, q.x) * step(q.x, 0.8);
        float iny = step(0.2, q.y) * step(q.y, 0.78);
        float t = saturate((q.y - 0.56) / 0.22);
        float inarch = step(abs(q.x - 0.5), lerp(0.3, 0.02, t * t));
        return inx * iny * lerp(1.0, inarch, arch);
    }
    // The same opening drawn m smaller all round: the difference between the two is the window frame.
    float inset(float2 q, float arch, float m) {
        float inx = step(0.2 + m, q.x) * step(q.x, 0.8 - m);
        float iny = step(0.2 + m, q.y) * step(q.y, 0.78 - m);
        float t = saturate((q.y - 0.56) / (0.22 - m));
        float inarch = step(abs(q.x - 0.5), lerp(0.3 - m, 0.012, t * t));
        return inx * iny * lerp(1.0, inarch, arch);
    }
    float band(float lo, float hi, float w, float x) {
        return smoothstep(lo - w, lo + w, x) * (1.0 - smoothstep(hi - w, hi + w, x));
    }
    // One window bay as a height field: piers up the sides, a sill, a head band over the opening,
    // a sunk panel under the sill, and on some storeys a cornice across the top.
    float relief(float2 f, float cornice) {
        float pier = 1.0 - band(0.1, 0.9, 0.012, f.x);
        float inner = band(0.14, 0.86, 0.006, f.x);
        float sill = band(0.15, 0.2, 0.006, f.y) * inner;
        float head = band(0.79, 0.84, 0.006, f.y) * inner;
        float panel = band(0.25, 0.75, 0.008, f.x) * band(0.035, 0.125, 0.008, f.y);
        float top = cornice * smoothstep(0.86, 0.885, f.y);
        return max(pier, top * 1.4) + (sill * 0.8 + head * 0.6) * (1.0 - pier) - panel * 0.5 * (1.0 - pier);
    }
};
FN fn;
"""

# Facade v3. Every window is a small ray-cast room behind recessed, framed glass. Around it the wall has real
# architecture drawn into it: piers between the bays, sills, head bands, sunk fluted panels and, every few storeys,
# a dentilled cornice. Each building is one of four materials (limestone, brick with stone dressings, dark glazed
# deco panels, soot-black granite), and lit rooms spill their light onto their own sills and jambs.
FACADE_CORE = HELPERS + """
float3 n = normalize(float3(N.x, N.y, 0.0) + float3(0.00001, 0.0, 0.0));
float vertical = step(abs(N.z), 0.5);
float3 tg = float3(-n.y, n.x, 0.0);
float2 Cell = float2(360.0, 400.0);
float2 puv = float2(dot(WP, tg), WP.z);
float2 uv = puv / Cell + float2(Seed * 3.7, 0.0);
float2 cell = floor(uv);
float2 f = frac(uv);
float hA = fn.h1(cell + Seed * 31.0);
float hB = frac(hA * 57.31 + 0.37);
float hC = frac(hA * 13.7 + 0.913);
float3 rw = -V;
float3 rd = float3(dot(rw, tg), rw.z, max(dot(rw, -n), 0.03));
float arch = step(0.55, frac(Seed * 5.3));
float2 g = f + rd.xy / rd.z * 28.0 / Cell;
float inOpen = fn.open(f, arch) * vertical;
float onGlass = fn.open(g, arch) * inOpen;
float reveal = inOpen * (1.0 - onGlass);

// Glazing bars: one of three patterns per building, inside a frame that follows the opening.
float pat = floor(frac(Seed * 11.3) * 3.0);
float quad = max(step(abs(g.x - 0.5), 0.014), step(abs(g.y - 0.5), 0.011));
float posts = max(step(abs(g.x - 0.4), 0.009), step(abs(g.x - 0.6), 0.009));
float three = max(posts, step(abs(g.y - 0.655), 0.011));
float sash = max(posts, max(step(abs(g.y - 0.49), 0.016), max(step(abs(g.y - 0.345), 0.007), step(abs(g.y - 0.635), 0.007))));
float bars = lerp(quad, three, step(0.5, pat));
bars = lerp(bars, sash, step(1.5, pat));
float frame = 1.0 - fn.inset(g, arch, 0.013);
float mull = saturate(max(bars, frame)) * onGlass;
float glass = onGlass * (1.0 - mull);

// The room behind the glass.
float3 ro = float3(g * 2.0 - 1.0, -1.0);
float3 rb = float3(rd.x * 2.0 / Cell.x, rd.y * 2.0 / Cell.y, rd.z * 2.0 / 430.0) + 0.00001;
float3 tv = (sign(rb) - ro) / rb;
float tHit = min(min(tv.x, tv.y), tv.z);
float3 hp = ro + rb * tHit;
float3 wallC = lerp(float3(0.55, 0.45, 0.35), float3(0.32, 0.38, 0.42), hB);
float3 c = wallC;
if (tHit == tv.z) { c = wallC * 0.75; }
else if (tHit == tv.y) { c = (rb.y > 0.0) ? wallC * 1.2 : wallC * 0.3; }
float3 lp = float3(hC - 0.5, 0.85, hB * 0.8 - 0.2);
float lamp = 1.0 / (1.0 + 5.0 * dot(hp - lp, hp - lp));
float tz = (0.1 - ro.z) / rb.z;
float3 q = ro + rb * tz;
float sofa = (tz < tHit && q.y < -0.4 && abs(q.x - (hC - 0.5)) < 0.45) ? 1.0 : 0.0;
float tz2 = (-0.4 - ro.z) / rb.z;
float3 q2 = ro + rb * tz2;
float fig = (hB > 0.85 && tz2 < tHit && length((q2.xy - float2(hA - 0.5, -0.35)) * float2(3.5, 1.0)) < 0.55) ? 1.0 : 0.0;
c *= (1.0 - 0.9 * max(sofa, fig));
float3 lc = lerp(lerp(float3(1.0, 0.5, 0.2), float3(1.0, 0.72, 0.42), hC), float3(0.6, 0.8, 1.0), step(0.86, hB));
float tvOn = step(0.94, hC);
float flick = 0.55 + 0.45 * sin(T * 21.0 + hA * 40.0) * sin(T * 6.3 + hB * 17.0);
lc = lerp(lc, float3(0.35, 0.5, 1.0) * flick, tvOn);
float on = step(hA, Lit);
float gx = (g.x - 0.2) / 0.6;
float gy = (g.y - 0.2) / 0.58;
float cw = 0.08 + 0.3 * hC;
float curtain = saturate(step(gx, cw) + step(1.0 - cw, gx)) * step(0.4, hB);
float blinds = step(0.75, hA) * step(1.0 - 0.6 * hB, gy) * step(0.45, frac(gy * 18.0));
float drapes = saturate(curtain + blinds);
float3 room = c * lc * (0.2 + 2.2 * lamp);
float3 fabric = lc * (0.3 + 0.08 * sin(gx * 60.0));
room = lerp(room, fabric, drapes);
float farAway = saturate((Dist - 25000.0) / 30000.0);
room = lerp(room, lc * 0.4, farAway);
// A dark room is not a black hole: the night outside still picks out its curtains and back wall.
float3 unlit = lerp(c, float3(0.55, 0.55, 0.6) * (0.8 + 0.2 * sin(gx * 60.0)), drapes * 0.7) * float3(0.4, 0.52, 0.68) * 0.012;
float3 spill = lc * on * Glow;
float3 emis = (room * on * Glow + unlit * (1.0 - on)) * glass;

// ---- the wall
float kind = floor(frac(Seed * 7.77) * 4.0);
float isBrick = step(0.5, kind) * step(kind, 1.5);
float isDeco = step(1.5, kind) * step(kind, 2.5);
float isGranite = step(2.5, kind);
float tone2 = frac(Seed * 9.1);
float rowH = lerp(lerp(lerp(60.0, 9.0, isBrick), 150.0, isDeco), 34.0, isGranite);
float w0 = lerp(lerp(lerp(90.0, 22.0, isBrick), 110.0, isDeco), 60.0, isGranite);
float w1 = lerp(lerp(lerp(170.0, 26.0, isBrick), 150.0, isDeco), 120.0, isGranite);
float3 lime = lerp(float3(0.085, 0.09, 0.105), float3(0.115, 0.098, 0.08), tone2);
float3 body = lime;
body = lerp(body, lerp(float3(0.105, 0.043, 0.032), float3(0.072, 0.05, 0.04), tone2), isBrick);
body = lerp(body, lerp(float3(0.028, 0.055, 0.05), float3(0.05, 0.05, 0.062), tone2), isDeco);
body = lerp(body, float3(0.04, 0.042, 0.048), isGranite);
float baseRough = lerp(lerp(0.88, 0.48, isDeco), 0.7, isGranite);
float bump = lerp(lerp(1.6, 2.3, isBrick), 0.7, isDeco);

float seedT = Seed * 100.0;
float2 sp = lerp(WP.xy, puv, vertical);
float detail = 1.0 - saturate((Dist - 3000.0) / 9000.0);
float detail2 = 1.0 - saturate((Dist - 9000.0) / 22000.0);
float h0 = lerp(1.0, fn.blocks(sp, seedT, rowH, w0, w1), detail);
float hx = (fn.blocks(sp + float2(1.2, 0.0), seedT, rowH, w0, w1) - fn.blocks(sp - float2(1.2, 0.0), seedT, rowH, w0, w1)) * detail;
float hy = (fn.blocks(sp + float2(0.0, 1.2), seedT, rowH, w0, w1) - fn.blocks(sp - float2(0.0, 1.2), seedT, rowH, w0, w1)) * detail;
float tint = 0.86 + 0.28 * fn.h1(floor(sp / float2(w0 * 1.4, rowH)) + seedT);
float macro = fn.vn(sp / 2300.0 + Seed * 9.0);
float grain = fn.vn(sp / 9.0);

// Architecture: piers, sills, head bands, sunk panels, and a cornice every few storeys.
float storeys = 4.0 + floor(frac(Seed * 3.1) * 4.0);
float cornice = step(frac(cell.y / storeys + 0.0005), 0.9 / storeys);
float wallOnly = (1.0 - inOpen) * vertical;
float r0 = fn.relief(f, cornice) * wallOnly;
float rx = (fn.relief(f + float2(0.012, 0.0), cornice) - fn.relief(f - float2(0.012, 0.0), cornice)) * wallOnly * detail2;
float ry = (fn.relief(f + float2(0.0, 0.012), cornice) - fn.relief(f - float2(0.0, 0.012), cornice)) * wallOnly * detail2;
float raised = saturate(r0);
float sunk = saturate(-r0 * 2.0);
float inner = step(0.14, f.x) * step(f.x, 0.86);
float underSill = step(f.y, 0.146) * saturate(1.0 - (0.146 - f.y) / 0.05) * inner;
float underTop = cornice * step(f.y, 0.86) * saturate((f.y - 0.78) / 0.08);
float byPier = (1.0 - smoothstep(0.115, 0.17, f.x)) * step(0.115, f.x) + smoothstep(0.83, 0.885, f.x) * step(f.x, 0.885);
float dentil = cornice * step(0.815, f.y) * step(f.y, 0.86) * step(frac(puv.x / 26.0), 0.5);
float flute = sunk * step(0.5, frac(f.x * 15.0));

float3 stone = body * Tone;
// Brick shows pale mortar in its joints; stone and panels show a dark, dirty joint.
float3 joint = lerp(stone * 0.55, float3(0.1, 0.095, 0.085) * Tone, isBrick);
stone *= lerp(1.0, tint, detail) * (0.78 + 0.44 * macro) * (0.9 + 0.2 * grain * detail);
stone = lerp(joint, stone, h0);
// Worn arrises: the edge of each block has lost its dirt.
float edge = saturate((h0 - 0.5) * 2.2) * (1.0 - h0) * 4.0 * detail;
stone += stone * 0.5 * edge * fn.vn(sp / 37.0);
// Dressings: on brick and deco buildings the raised work is a paler stone.
float3 dressing = lerp(lime * 1.5, float3(0.2, 0.19, 0.17), isDeco) * Tone * (0.8 + 0.4 * macro);
stone = lerp(stone, dressing, raised * saturate(isBrick + isDeco) * 0.9 * wallOnly);
stone *= lerp(1.0, 1.14, raised) * (1.0 - 0.3 * sunk) * (1.0 - 0.2 * flute);
// Where one part stands over another it shades it.
stone *= (1.0 - 0.5 * underSill * wallOnly) * (1.0 - 0.55 * underTop * wallOnly) * (1.0 - 0.3 * byPier * wallOnly * (1.0 - raised));
stone *= 1.0 - 0.4 * dentil;

float soot = saturate(1.0 - WP.z / 1800.0) * vertical;
stone *= lerp(1.0, 0.55, soot);
float damp = saturate(1.0 - WP.z / 650.0) * fn.vn(sp / 150.0 + 3.0) * vertical;
stone = lerp(stone, stone * float3(0.5, 0.72, 0.46), damp * 0.55);
float colId = floor(puv.x / 9.0);
float sillRow = (f.y < 0.5) ? cell.y : cell.y + 1.0;
float sh = fn.h1(float2(colId, sillRow + Seed * 7.0));
float below = (f.y < 0.15) ? (0.15 - f.y) : ((f.y > 0.78) ? (1.15 - f.y) : 1.0);
float streak = inner * step(0.5, sh) * saturate(1.0 - below / (0.08 + 0.36 * sh)) * wallOnly;
stone *= 1.0 - 0.5 * streak;
stone *= lerp(1.0, 0.35, reveal);

float3 baseC = stone * lerp(1.0, 0.6, Wet);
float rough = lerp(baseRough, baseRough * 0.62, Wet) - 0.12 * streak * Wet - 0.2 * damp * Wet;
float riv = step(0.93, fn.h1(float2(colId, 3.0))) * (0.5 + 0.5 * sin(puv.y * 0.05 + T * 4.0 + colId)) * Rain * wallOnly;
rough = lerp(rough, 0.08, saturate(riv));
float film = saturate(N.z * 2.0 - 0.6) * Wet;
rough = lerp(rough, 0.08, film);
// Rain runs down the glass in streaks that break up the reflections.
float runs = fn.vn(float2(puv.x / 5.0, puv.y / 42.0 + T * 1.3));
float glassRough = 0.04 + 0.1 * fn.vn(puv / 40.0) + 0.3 * step(0.68, runs) * Rain;
baseC = lerp(baseC, float3(0.02, 0.02, 0.022), mull);
baseC = lerp(baseC, float3(0.012, 0.014, 0.018), glass);
rough = lerp(rough, 0.35, mull);
rough = lerp(rough, glassRough, glass);
baseC *= lerp(0.45, 1.0, VC.r);

// A lit room throws its light onto its own jambs and sill.
float sillTop = fn.band(0.15, 0.2, 0.006, f.y) * inner * wallOnly;
emis += spill * (0.075 * reveal + 0.03 * sillTop) * detail2;

float3 nts = normalize(float3(-hx * bump - rx * 2.4, -hy * bump - ry * 2.4, 1.0));
float3 wn = normalize(nts.x * tg + nts.y * float3(0.0, 0.0, 1.0) + nts.z * n);
wn = normalize(lerp(wn, n, saturate(glass + mull + reveal)));
wn = normalize(lerp(normalize(N), wn, vertical));
rough = saturate(rough);
"""


# Weathered stone / brick / roof for everything that is not a windowed wall.
SURFACE_CORE = HELPERS + """
float3 n = normalize(float3(N.x, N.y, 0.0) + float3(0.00001, 0.0, 0.0));
float vertical = step(abs(N.z), 0.5);
float3 tg = float3(-n.y, n.x, 0.0);
float2 puv = float2(dot(WP, tg), WP.z);
float2 sp = lerp(WP.xy, puv, vertical);
float detail = 1.0 - saturate((Dist - 2000.0) / 7000.0);
float h0 = lerp(1.0, fn.blocks(sp, 3.0, RowH, W0, W1), detail);
float hx = (fn.blocks(sp + float2(1.0, 0.0), 3.0, RowH, W0, W1) - fn.blocks(sp - float2(1.0, 0.0), 3.0, RowH, W0, W1)) * detail;
float hy = (fn.blocks(sp + float2(0.0, 1.0), 3.0, RowH, W0, W1) - fn.blocks(sp - float2(0.0, 1.0), 3.0, RowH, W0, W1)) * detail;
float macro = fn.vn(sp / 1800.0);
float grain = fn.vn(sp / 8.0);
float3 col = C * (0.78 + 0.44 * macro) * (0.88 + 0.24 * grain * detail) * lerp(0.6, 1.0, h0);
float soot = saturate(1.0 - WP.z / 1800.0) * vertical;
col *= lerp(1.0, 0.6, soot);
float colId = floor(puv.x / 8.0);
float streak = vertical * step(0.7, fn.h1(float2(colId, 5.0))) * (0.5 + 0.5 * fn.vn(float2(colId, puv.y / 300.0)));
col *= 1.0 - 0.35 * streak;
col *= lerp(0.45, 1.0, VC.r);
float3 baseC = col * lerp(1.0, 0.6, Wet);
float film = saturate(N.z * 2.0 - 0.6) * Wet;
float rough = lerp(R0, R0 * 0.62, Wet);
rough = lerp(rough, 0.07, film * (0.6 + 0.4 * fn.vn(WP.xy / 60.0)));
float riv = vertical * step(0.93, fn.h1(float2(colId, 3.0))) * (0.5 + 0.5 * sin(puv.y * 0.05 + T * 4.0 + colId)) * Rain;
rough = lerp(rough, 0.08, saturate(riv));
float3 nts = normalize(float3(-hx * 1.5, -hy * 1.5, 1.0));
float3 wn = normalize(nts.x * tg + nts.y * float3(0.0, 0.0, 1.0) + nts.z * n);
wn = normalize(lerp(normalize(N), wn, vertical));
"""

GROUND_MASK = """
struct NF {
    float h(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    float n(float2 p) {
        float2 i = floor(p);
        float2 f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(h(i), h(i + float2(1.0, 0.0)), f.x), lerp(h(i + float2(0.0, 1.0)), h(i + float2(1.0, 1.0)), f.x), f.y);
    }
};
NF nf;
float2 q = P.xy;
float big = nf.n(q / 700.0) * 0.6 + nf.n(q / 230.0) * 0.4;
float puddle = smoothstep(0.52, 0.66, big) * Wet * Puddles;
float grain = nf.n(q / 6.0);
float2 g = abs(frac(q / 150.0) - 0.5);
float seam = step(0.488, max(g.x, g.y)) * Slab;
return float4(puddle, grain, seam, 1.0);
"""

GROUND_BASE = """
float3 a = lerp(C, C * 0.4, M.r) * (0.8 + 0.4 * M.g) * (1.0 - 0.4 * Wet);
return a * (1.0 - 0.5 * M.b);
"""

GROUND_ROUGH = """
return lerp(lerp(0.9, 0.42, Wet) + (M.g - 0.5) * 0.15, 0.04, M.r);
"""

GROUND_NORMAL = """
float2 q = P.xy / 55.0;
float2 nrm = float2(0.0, 0.0);
for (int k = 0; k < 2; k++)
{
    float2 qq = q * (1.0 + k * 0.37) + k * 17.3;
    float2 c = floor(qq);
    float2 f = frac(qq) - 0.5;
    float hh = frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453);
    float2 o = (float2(hh, frac(hh * 37.7)) - 0.5) * 0.5;
    float age = frac(T * (0.9 + hh * 0.5) + hh * 9.0);
    float2 d = f - o;
    float r = length(d);
    float ring = sin((r - age * 0.45) * 60.0) * (1.0 - smoothstep(0.0, 0.06, abs(r - age * 0.45))) * (1.0 - age);
    nrm += normalize(d + float2(0.0001, 0.0001)) * ring;
}
nrm *= 0.35 * Rain * (0.35 + 0.65 * M.r);
return normalize(float3(nrm, 1.0));
"""

WATER_NORMAL = """
float2 q = P.xy / 100.0;
float2 g = float2(0.0, 0.0);
g += float2(cos(q.x * 0.8 + T * 0.9), cos(q.y * 0.7 + T * 0.7)) * 0.05;
g += float2(cos(q.x * 2.3 - T * 1.3 + q.y * 1.1), cos(q.y * 2.9 + T * 1.1 - q.x * 0.7)) * 0.035;
g += float2(cos(q.x * 7.1 + T * 2.1 + q.y * 3.3), cos(q.y * 6.3 - T * 1.9 + q.x * 2.7)) * 0.02 * (1.0 + Rain);
return normalize(float3(g, 1.0));
"""

RAIN = """
float cx = UV.x * Columns;
float ci = floor(cx);
float h = frac(sin(ci * 91.7) * 43758.5453);
// Phase is how far the rain has fallen so far, added up by the game. Subtracting it moves every streak toward the
// bottom of the shell (V runs downward), at a steady rate even when the fall speed itself is changing.
float ph = UV.y * Tiles * (0.7 + h * 0.6) - Phase * (0.8 + h * 0.4) + h * 10.0;
float seg = floor(ph);
float y = frac(ph);
float on = step(1.0 - 0.75 * Intensity, frac(sin(seg * 12.9898 + ci * 78.233) * 43758.5453));
// Each drop is a bright head at the bottom with a tail fading out above it.
float streak = smoothstep(0.0, 0.3, y) * (1.0 - smoothstep(0.32, 0.38, y));
float x = abs(frac(cx) - 0.5);
float ln = 1.0 - smoothstep(0.0, 0.09, x);
float edge = smoothstep(0.0, 0.2, UV.y) * (1.0 - smoothstep(0.8, 1.0, UV.y));
return ln * streak * on * edge * (0.35 + 0.65 * Intensity) * step(0.01, Intensity);
"""

GLOW = """
float on = saturate(step(0.3, R) + step(R, 0.0001));
float3 c = lerp(float3(1.0, 0.55, 0.2), float3(1.0, 0.8, 0.55), frac(R * 7.3));
return c * on * Glow * (0.6 + 0.4 * frac(R * 3.1));
"""

NEON = """
float k = floor(K * 5.0);
float3 c = float3(1.0, 0.08, 0.45);
if (k == 1.0) c = float3(0.1, 0.9, 1.0);
if (k == 2.0) c = float3(1.0, 0.45, 0.05);
if (k == 3.0) c = float3(1.0, 0.05, 0.05);
if (k == 4.0) c = float3(0.6, 0.2, 1.0);
float fl = 0.88 + 0.12 * sin(T * 37.0 + R * 90.0);
float drop = step(0.06, frac(sin(floor(T * 7.0 + R * 40.0) * 12.9898) * 43758.5453));
float buzz = lerp(1.0, drop, step(0.7, frac(R * 13.7)));
return c * Glow * fl * buzz;
"""

BEACON = """
float b = pow(saturate(sin(T * 2.2 + R * 6.2831)), 6.0);
return float3(1.0, 0.04, 0.02) * (Glow * (0.08 + b));
"""

COAT = """
float k = floor(frac(S * 7.13) * 5.0);
float3 c = float3(0.23, 0.19, 0.14);
if (k == 1.0) c = float3(0.06, 0.06, 0.065);
if (k == 2.0) c = float3(0.12, 0.12, 0.13);
if (k == 3.0) c = float3(0.1, 0.11, 0.07);
if (k == 4.0) c = float3(0.05, 0.06, 0.1);
return c * (1.0 - 0.3 * Wet);
"""

CAR = """
float k = floor(frac(R * 5.77) * 5.0);
float3 c = float3(0.01, 0.01, 0.012);
if (k == 1.0) c = float3(0.07, 0.008, 0.01);
if (k == 2.0) c = float3(0.008, 0.015, 0.05);
if (k == 3.0) c = float3(0.01, 0.035, 0.022);
if (k == 4.0) c = float3(0.16, 0.14, 0.1);
return c;
"""


# --------------------------------------------------------------------------- materials
def simple(name, rgb, rough, metal=0.0, emissive=0.0, unlit=False):
    mat = new_material(name)
    c = colour(mat, "Color", rgb, 0)
    wet = scalar(mat, "Wetness", 0.0, 200)
    if unlit:
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        e = scalar(mat, "Emissive", emissive, 300)
        out(mat, custom(mat, "return C * E;", 3, [("C", c, ""), ("E", e, "")], y=300), MP.MP_EMISSIVE_COLOR)
    else:
        r = scalar(mat, "Roughness", rough, 100)
        m = scalar(mat, "Metallic", metal, 150)
        out(mat, custom(mat, "return C * (1.0 - 0.35 * Wet);", 3, [("C", c, ""), ("Wet", wet, "")], y=0), MP.MP_BASE_COLOR)
        out(mat, custom(mat, "return R * (1.0 - 0.6 * Wet);", 1, [("R", r, ""), ("Wet", wet, "")], y=150), MP.MP_ROUGHNESS)
        out(mat, m, MP.MP_METALLIC)
        if emissive > 0.0:
            e = scalar(mat, "Emissive", emissive, 300)
            out(mat, custom(mat, "return C * E;", 3, [("C", c, ""), ("E", e, "")], y=300), MP.MP_EMISSIVE_COLOR)
    finish(mat)


# Lit glass that is not part of a windowed wall: shop fronts, arched doors, the cathedral's windows, clock faces.
# Leaded panes in world space with uneven light behind them, so a big lit opening reads as glass rather than a white card.
GLASS_GLOW = HELPERS + """
float3 n = normalize(float3(N.x, N.y, 0.0) + float3(0.00001, 0.0, 0.0));
float3 tg = float3(-n.y, n.x, 0.0);
float2 p = float2(dot(WP, tg), WP.z);
float2 size = float2(78.0, 104.0);
float2 id = floor(p / size);
float2 g = frac(p / size);
float lead = saturate(step(g.x, 0.05) + step(0.95, g.x) + step(g.y, 0.04) + step(0.96, g.y));
float h = fn.h1(id + floor(R * 64.0));
float on = saturate(step(0.3, R) + step(R, 0.0001));
float3 warm = lerp(float3(1.0, 0.5, 0.18), float3(1.0, 0.74, 0.45), frac(R * 7.3));
float3 tint = warm * (0.55 + 0.6 * h);
float stained = step(0.93, h);
float3 jewel = lerp(float3(0.9, 0.12, 0.08), float3(0.12, 0.3, 0.9), step(0.5, frac(h * 31.7)));
tint = lerp(tint, jewel * 0.55, stained * step(0.72, frac(R * 3.7)));
float light = 0.35 + 0.65 * fn.vn(p / 170.0 + R * 20.0);
float blind = step(0.6, fn.h1(float2(floor(p.x / 312.0), floor(R * 50.0)))) * step(0.45, frac(p.y / 13.0)) * step(frac(p.y / 420.0), 0.45);
return tint * on * Glow * light * (1.0 - lead) * (1.0 - 0.55 * blind) + warm * on * Glow * 0.02;
"""


def glass_glow(name, glow):
    mat = new_material(name)
    ins = [("WP", world_pos(mat, 0), ""), ("N", normal_ws(mat, 80), ""), ("R", inst_random(mat, 160), ""),
           ("Glow", scalar(mat, "Glow", glow, 240), "")]
    out(mat, custom(mat, GLASS_GLOW, 3, ins), MP.MP_EMISSIVE_COLOR)
    out(mat, const3(mat, (0.015, 0.015, 0.018), 400), MP.MP_BASE_COLOR)
    out(mat, const(mat, 0.12, 480), MP.MP_ROUGHNESS)
    finish(mat)
    count = instructions(mat)
    log("%s: %d pixel shader instructions" % (name, count))
    if count == 0:
        log("%s did not compile; using the plain glow" % name, True)
        emissive(name, GLOW, glow, False)


def facade_legacy():
    """The simple flat-window facade, kept as a fallback if the detailed one does not compile."""
    mat = new_material("M_Facade")
    p = world_pos(mat, 0)
    n = normal_ws(mat, 80)
    seed = inst_data(mat, 0, 0.37, 160)
    lit = inst_data(mat, 1, 0.45, 240)
    tone = inst_data(mat, 2, 1.0, 320)
    glow = scalar(mat, "WindowGlow", 6.0, 400)
    wet = scalar(mat, "Wetness", 0.0, 480)
    stone = colour(mat, "Color", (0.085, 0.09, 0.105), 560)
    code = """
float3 n = normalize(N);
float vertical = step(abs(n.z), 0.35);
float3 t = normalize(float3(-n.y, n.x, 0.0) + float3(0.00001, 0.0, 0.0));
float2 uv = float2(dot(P, t) / 340.0 + Seed * 3.7, P.z / 400.0);
float2 cell = floor(uv);
float2 f = frac(uv);
float win = step(0.2, f.x) * step(f.x, 0.8) * step(0.2, f.y) * step(f.y, 0.74) * vertical;
float h = frac(sin(dot(cell + Seed * 31.0, float2(12.9898, 78.233))) * 43758.5453);
float3 col = lerp(float3(1.0, 0.6, 0.26), float3(0.7, 0.82, 1.0), step(0.86, frac(h * 57.31)));
return float4(col * win * step(h, Lit) * Glow, win);
"""
    w = custom(mat, code, 4, [("P", p, ""), ("N", n, ""), ("Seed", seed, ""), ("Lit", lit, ""), ("Glow", glow, "")], x=-800, y=0)
    out(mat, custom(mat, "return W.rgb;", 3, [("W", w, "")], x=-400, y=0), MP.MP_EMISSIVE_COLOR)
    out(mat, custom(mat, "return lerp(C * Tone, float3(0.012, 0.014, 0.018), W.a) * (1.0 - 0.35 * Wet);", 3,
                    [("C", stone, ""), ("Tone", tone, ""), ("W", w, ""), ("Wet", wet, "")], x=-400, y=200), MP.MP_BASE_COLOR)
    out(mat, custom(mat, "return lerp(lerp(0.8, 0.35, Wet), 0.08, W.a);", 1, [("W", w, ""), ("Wet", wet, "")], x=-400, y=400), MP.MP_ROUGHNESS)
    finish(mat)
    return mat


def facade():
    mat = new_material("M_Facade")
    world_space_normals(mat)
    ins = [("WP", world_pos(mat, 0), ""), ("V", camera_vector(mat, 80), ""), ("N", normal_ws(mat, 160), ""),
           ("Seed", inst_data(mat, 0, 0.37, 240), ""), ("Lit", inst_data(mat, 1, 0.4, 320), ""), ("Tone", inst_data(mat, 2, 1.0, 400), ""),
           ("Glow", scalar(mat, "WindowGlow", 3.0, 480), ""), ("Wet", scalar(mat, "Wetness", 0.0, 560), ""),
           ("Rain", scalar(mat, "RainIntensity", 0.0, 640), ""), ("T", time(mat, 720), ""), ("VC", vertex_colour(mat, 800), ""),
           ("Dist", pixel_depth(mat, 880), "")]
    out(mat, custom(mat, FACADE_CORE + "return emis;", 3, ins, x=-500, y=0), MP.MP_EMISSIVE_COLOR)
    out(mat, custom(mat, FACADE_CORE + "return baseC;", 3, ins, x=-500, y=300), MP.MP_BASE_COLOR)
    out(mat, custom(mat, FACADE_CORE + "return rough;", 1, ins, x=-500, y=600), MP.MP_ROUGHNESS)
    out(mat, custom(mat, FACADE_CORE + "return wn;", 3, ins, x=-500, y=900), MP.MP_NORMAL)
    finish(mat)
    count = instructions(mat)
    log("M_Facade: %d pixel shader instructions" % count)
    if count == 0:
        log("detailed facade did not compile; using the simple one", True)
        facade_legacy()


def surface(name, rgb, rough, metal, row_h, w0, w1):
    """Weathered block surface in world space: stone trim, brick, roof slates."""
    mat = new_material(name)
    world_space_normals(mat)
    ins = [("WP", world_pos(mat, 0), ""), ("N", normal_ws(mat, 80), ""), ("C", colour(mat, "Color", rgb, 160), ""),
           ("R0", scalar(mat, "Roughness", rough, 240), ""), ("RowH", scalar(mat, "RowHeight", row_h, 320), ""),
           ("W0", scalar(mat, "BlockMin", w0, 400), ""), ("W1", scalar(mat, "BlockMax", w1, 480), ""),
           ("Wet", scalar(mat, "Wetness", 0.0, 560), ""), ("Rain", scalar(mat, "RainIntensity", 0.0, 640), ""),
           ("T", time(mat, 720), ""), ("VC", vertex_colour(mat, 800), ""), ("Dist", pixel_depth(mat, 880), "")]
    out(mat, custom(mat, SURFACE_CORE + "return baseC;", 3, ins, x=-500, y=0), MP.MP_BASE_COLOR)
    out(mat, custom(mat, SURFACE_CORE + "return rough;", 1, ins, x=-500, y=300), MP.MP_ROUGHNESS)
    out(mat, custom(mat, SURFACE_CORE + "return wn;", 3, ins, x=-500, y=600), MP.MP_NORMAL)
    out(mat, scalar(mat, "Metallic", metal, 900), MP.MP_METALLIC)
    finish(mat)
    count = instructions(mat)
    log("%s: %d pixel shader instructions" % (name, count))
    if count == 0:
        log("%s did not compile; using a plain colour" % name, True)
        simple(name, rgb, rough, metal)


def ground(name, rgb, slab, puddles):
    mat = new_material(name)
    p = world_pos(mat, 0)
    t = time(mat, 80)
    wet = scalar(mat, "Wetness", 0.0, 160)
    rain = scalar(mat, "RainIntensity", 0.0, 240)
    c = colour(mat, "Color", rgb, 320)
    sl = scalar(mat, "Slab", slab, 400)
    pu = scalar(mat, "Puddles", puddles, 480)
    m = custom(mat, GROUND_MASK, 4, [("P", p, ""), ("Wet", wet, ""), ("Slab", sl, ""), ("Puddles", pu, "")], x=-800, y=0)
    out(mat, custom(mat, GROUND_BASE, 3, [("C", c, ""), ("M", m, ""), ("Wet", wet, "")], x=-400, y=0), MP.MP_BASE_COLOR)
    out(mat, custom(mat, GROUND_ROUGH, 1, [("M", m, ""), ("Wet", wet, "")], x=-400, y=200), MP.MP_ROUGHNESS)
    out(mat, custom(mat, GROUND_NORMAL, 3, [("P", p, ""), ("T", t, ""), ("Rain", rain, ""), ("M", m, "")], x=-400, y=400), MP.MP_NORMAL)
    finish(mat)


def water():
    mat = new_material("M_Water")
    p = world_pos(mat, 0)
    t = time(mat, 80)
    rain = scalar(mat, "RainIntensity", 0.0, 160)
    out(mat, const3(mat, (0.004, 0.01, 0.014), 240), MP.MP_BASE_COLOR)
    out(mat, const(mat, 0.05, 320), MP.MP_ROUGHNESS)
    out(mat, custom(mat, WATER_NORMAL, 3, [("P", p, ""), ("T", t, ""), ("Rain", rain, "")]), MP.MP_NORMAL)
    finish(mat)


def rain():
    mat = new_material("M_Rain")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    uv = node(mat, "MaterialExpressionTextureCoordinate", -1200, 0)
    t = time(mat, 80)
    inten = scalar(mat, "Intensity", 0.6, 160)
    cols = scalar(mat, "Columns", 300.0, 240)
    tiles = scalar(mat, "Tiles", 18.0, 320)
    phase = scalar(mat, "Phase", 0.0, 400)
    bright = scalar(mat, "Brightness", 0.35, 480)
    c = colour(mat, "Color", (0.6, 0.7, 0.85), 560)
    out(mat, custom(mat, RAIN, 1, [("UV", uv, ""), ("Intensity", inten, ""), ("Columns", cols, ""), ("Tiles", tiles, ""),
                                   ("Phase", phase, "")]), MP.MP_OPACITY)
    out(mat, custom(mat, "return C * B;", 3, [("C", c, ""), ("B", bright, "")], y=300), MP.MP_EMISSIVE_COLOR)
    finish(mat, instanced=False)


def emissive(name, code, glow, use_time):
    mat = new_material(name)
    r = inst_random(mat, 0)
    g = scalar(mat, "Glow", glow, 80)
    ins = [("R", r, ""), ("Glow", g, "")]
    if "K * 5.0" in code:
        ins.append(("K", inst_data(mat, 0, 0.1, 240), ""))
    if use_time:
        ins.append(("T", time(mat, 160), ""))
    out(mat, custom(mat, code, 3, ins), MP.MP_EMISSIVE_COLOR)
    out(mat, const3(mat, (0.02, 0.02, 0.02), 240), MP.MP_BASE_COLOR)
    out(mat, const(mat, 0.4, 320), MP.MP_ROUGHNESS)
    finish(mat)


# The hero's skins. The model was painted in three flat families of colour: near-black suit, oxblood jacket, teal lamps.
# This reads which is which from the painted texture and repaints each in the colours of the chosen skin, keeping the
# painted shading and seams. Style picks the finish: 0 cloth, 1 polished metal, 2 carved stone, 3 drawn in light,
# 4 ink and flat colour, 5 embers under a crust.
SKIN_CORE = HELPERS + """
float3 c = Tex;
float teal = saturate((min(c.g, c.b) - c.r * 1.6 - 0.05) * 8.0);
float coat = saturate((c.r - max(c.g, c.b) * 1.8 - 0.012) * 40.0) * (1.0 - teal);
float lum = dot(c, float3(0.3, 0.59, 0.11));
float d = lerp(clamp(lum / 0.0147, 0.5, 1.8), clamp(c.r / 0.098, 0.5, 1.5), coat);
float3 tint = lerp(Suit, Coat, coat);
float st = floor(Style + 0.5);
float3 n = normalize(N);
float3 v = normalize(V);
float rim = 1.0 - saturate(dot(n, v));
float3 base = tint * d;
float3 emis = float3(0.0, 0.0, 0.0);
float rough = lerp(0.58, 0.5, coat) * (1.0 - 0.4 * Wet);
float metal = 0.0;
if (st == 1.0) {
    base = tint * (0.8 + 0.2 * d);
    rough = lerp(0.14, 0.3, coat) + 0.08 * (d - 1.0);
    metal = 1.0;
} else if (st == 2.0) {
    float g1 = fn.vn(UV * 90.0);
    float g2 = fn.vn(UV * 420.0);
    float moss = smoothstep(0.55, 0.8, fn.vn(UV * 26.0 + 7.0));
    base = tint * (0.55 + 0.5 * g1 + 0.3 * g2) * (0.8 + 0.2 * d);
    base = lerp(base, float3(0.05, 0.075, 0.035) * (0.6 + 0.8 * g2), moss * 0.6);
    rough = 0.93;
} else if (st == 3.0) {
    float hgt = WP.z - OP.z;
    float scan = smoothstep(0.86, 1.0, frac(hgt * 0.085 - T * 0.5));
    float hatch = smoothstep(0.7, 1.0, frac(hgt * 0.6)) * 0.12;
    float outl = pow(rim, 2.2);
    base = float3(0.004, 0.004, 0.006);
    emis = tint * (scan * 1.6 + hatch + outl * 2.2) * GlowPower * (0.85 + 0.15 * sin(T * 31.0));
    rough = 0.25;
} else if (st == 4.0) {
    float ndl = dot(n, normalize(float3(-0.45, -0.35, 0.82)));
    float shade = lerp(0.34, 0.66, step(-0.15, ndl));
    shade = lerp(shade, 1.0, step(0.38, ndl));
    float inked = saturate(step(0.62, rim) + step(d, 0.62) + teal);
    base = float3(0.0, 0.0, 0.0);
    emis = tint * shade * (1.0 - inked) * 0.5;
    rough = 1.0;
} else if (st == 5.0) {
    float q = fn.vn(UV * 34.0) * 0.65 + fn.vn(UV * 90.0) * 0.35;
    float crack = 1.0 - smoothstep(0.0, 0.018, abs(q - 0.5));
    float glowing = smoothstep(0.35, 0.75, fn.vn(UV * 9.0 + T * 0.05));
    float heat = (0.35 + 0.65 * glowing) * (0.75 + 0.25 * sin(T * 1.7 + q * 40.0));
    base = tint * d * (1.0 - 0.7 * crack);
    emis = Glow * crack * heat * GlowPower * (1.0 - coat * 0.5);
    rough = 0.9;
}
emis += Glow * teal * GlowPower * (st == 4.0 ? 0.0 : 1.0);
base = lerp(base, Glow * 0.2, teal * (st == 4.0 ? 0.0 : 1.0));
rough = lerp(rough, 0.35, teal);
metal *= (1.0 - teal);
"""


def hero_textures():
    """The painted colour texture and the normal map that came in with the hero model."""
    base = normal = None
    try:
        found = eal.list_assets(CHAR_DIR, recursive=True, include_folder=False)
    except Exception:
        found = []
    for a in found:
        path = str(a).split(".")[0]
        if "/hero" not in path.lower():
            continue
        obj = unreal.load_asset(path)
        if not isinstance(obj, unreal.Texture2D):
            continue
        name = obj.get_name().lower()
        if "normal" in name:
            normal = obj
        elif "metal" in name or "rough" in name or "occlusion" in name:
            continue
        elif base is None:
            base = obj
    return base, normal


def hero_skin():
    base_tex, normal_tex = hero_textures()
    if base_tex is None:
        log("hero skin material skipped: the hero's painted texture was not found (the model keeps its own material)", True)
        return
    mat = new_material("M_HeroSkin")
    uv = node(mat, "MaterialExpressionTextureCoordinate", -1500, 0)
    tex = node(mat, "MaterialExpressionTextureSample", -1200, -200, texture=base_tex)
    mel.connect_material_expressions(uv, "", tex, "UVs")
    ins = [("Tex", tex, "RGB"), ("Suit", colour(mat, "SuitColor", (0.014, 0.015, 0.016), 0), ""),
           ("Coat", colour(mat, "CoatColor", (0.098, 0.009, 0.012), 80), ""), ("Glow", colour(mat, "GlowColor", (0.08, 0.9, 0.85), 160), ""),
           ("Style", scalar(mat, "Style", 0.0, 240), ""), ("GlowPower", scalar(mat, "GlowPower", 2.0, 320), ""),
           ("Wet", scalar(mat, "Wetness", 0.0, 400), ""), ("N", node(mat, "MaterialExpressionPixelNormalWS", -1200, 480), ""),
           ("V", camera_vector(mat, 560), ""), ("WP", world_pos(mat, 640), ""),
           ("OP", node(mat, "MaterialExpressionObjectPositionWS", -1200, 720), ""), ("T", time(mat, 800), ""), ("UV", uv, "")]
    out(mat, custom(mat, SKIN_CORE + "return base;", 3, ins, y=0), MP.MP_BASE_COLOR)
    out(mat, custom(mat, SKIN_CORE + "return emis;", 3, ins, y=300), MP.MP_EMISSIVE_COLOR)
    out(mat, custom(mat, SKIN_CORE + "return saturate(rough);", 1, ins, y=600), MP.MP_ROUGHNESS)
    out(mat, custom(mat, SKIN_CORE + "return metal;", 1, ins, y=900), MP.MP_METALLIC)
    if normal_tex is not None:
        try:
            nrm = node(mat, "MaterialExpressionTextureSample", -1200, -500, texture=normal_tex)
            nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
            mel.connect_material_expressions(uv, "", nrm, "UVs")
            out(mat, nrm, MP.MP_NORMAL, "RGB")
        except Exception as ex:
            log("hero skin: normal map left out (%s)" % ex)
    try:
        mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    except Exception as ex:
        log("could not flag M_HeroSkin for skinned meshes: %s" % ex, True)
    finish(mat, instanced=False)
    count = instructions(mat)
    log("M_HeroSkin: %d pixel shader instructions (colour %s, normal %s)" % (count, base_tex.get_name(), normal_tex.get_name() if normal_tex else "none"))
    if count <= 0 and normal_tex is not None:
        # Most likely the normal map's sampler setting; build it again without the map rather than lose the skins.
        log("M_HeroSkin did not compile with its normal map; rebuilding without it")
        mat = new_material("M_HeroSkin")
        uv = node(mat, "MaterialExpressionTextureCoordinate", -1500, 0)
        tex = node(mat, "MaterialExpressionTextureSample", -1200, -200, texture=base_tex)
        mel.connect_material_expressions(uv, "", tex, "UVs")
        ins = [("Tex", tex, "RGB"), ("Suit", colour(mat, "SuitColor", (0.014, 0.015, 0.016), 0), ""),
               ("Coat", colour(mat, "CoatColor", (0.098, 0.009, 0.012), 80), ""), ("Glow", colour(mat, "GlowColor", (0.08, 0.9, 0.85), 160), ""),
               ("Style", scalar(mat, "Style", 0.0, 240), ""), ("GlowPower", scalar(mat, "GlowPower", 2.0, 320), ""),
               ("Wet", scalar(mat, "Wetness", 0.0, 400), ""), ("N", normal_ws(mat, 480), ""),
               ("V", camera_vector(mat, 560), ""), ("WP", world_pos(mat, 640), ""),
               ("OP", node(mat, "MaterialExpressionObjectPositionWS", -1200, 720), ""), ("T", time(mat, 800), ""), ("UV", uv, "")]
        out(mat, custom(mat, SKIN_CORE + "return base;", 3, ins, y=0), MP.MP_BASE_COLOR)
        out(mat, custom(mat, SKIN_CORE + "return emis;", 3, ins, y=300), MP.MP_EMISSIVE_COLOR)
        out(mat, custom(mat, SKIN_CORE + "return saturate(rough);", 1, ins, y=600), MP.MP_ROUGHNESS)
        out(mat, custom(mat, SKIN_CORE + "return metal;", 1, ins, y=900), MP.MP_METALLIC)
        mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
        finish(mat, instanced=False)
        count = instructions(mat)
        log("M_HeroSkin without normal map: %d pixel shader instructions" % count, count <= 0)


def coat():
    mat = new_material("M_Coat")
    s = inst_data(mat, 0, 0.1, 0)
    wet = scalar(mat, "Wetness", 0.0, 80)
    out(mat, custom(mat, COAT, 3, [("S", s, ""), ("Wet", wet, "")]), MP.MP_BASE_COLOR)
    out(mat, custom(mat, "return 0.75 - 0.3 * Wet;", 1, [("Wet", wet, "")], y=200), MP.MP_ROUGHNESS)
    finish(mat)


def car():
    mat = new_material("M_Car")
    r = inst_random(mat, 0)
    out(mat, custom(mat, CAR, 3, [("R", r, "")]), MP.MP_BASE_COLOR)
    out(mat, const(mat, 0.2, 200), MP.MP_ROUGHNESS)
    out(mat, const(mat, 0.6, 280), MP.MP_METALLIC)
    finish(mat)


MATERIALS = [
    ("M_Facade", facade),
    ("M_Street", lambda: ground("M_Street", (0.03, 0.03, 0.033), 0.0, 1.0)),
    ("M_Sidewalk", lambda: ground("M_Sidewalk", (0.075, 0.073, 0.07), 1.0, 0.35)),
    ("M_Water", water),
    ("M_Rain", rain),
    ("M_Glow", lambda: glass_glow("M_Glow", 0.8)),
    ("M_Neon", lambda: emissive("M_Neon", NEON, 5.5, True)),
    ("M_Beacon", lambda: emissive("M_Beacon", BEACON, 10.0, True)),
    ("M_Coat", coat),
    ("M_Car", car),
    ("M_Stone", lambda: surface("M_Stone", (0.05, 0.05, 0.056), 0.85, 0.0, 45.0, 70.0, 130.0)),
    ("M_Brick", lambda: surface("M_Brick", (0.11, 0.045, 0.034), 0.88, 0.0, 9.0, 22.0, 26.0)),
    ("M_Roof", lambda: surface("M_Roof", (0.022, 0.045, 0.042), 0.5, 0.35, 32.0, 40.0, 60.0)),
    ("M_Metal", lambda: simple("M_Metal", (0.02, 0.02, 0.022), 0.45, 0.9)),
    ("M_Matte", lambda: simple("M_Matte", (0.012, 0.012, 0.012), 0.8)),
    ("M_Glass", lambda: simple("M_Glass", (0.01, 0.012, 0.016), 0.08)),
    ("M_Lamp", lambda: simple("M_Lamp", (1.0, 0.62, 0.3), 0.4, 0.0, 12.0)),
    ("M_Headlight", lambda: simple("M_Headlight", (1.0, 0.92, 0.75), 0.3, 0.0, 10.0)),
    ("M_Tail", lambda: simple("M_Tail", (1.0, 0.03, 0.02), 0.3, 0.0, 4.0)),
    ("M_HeroSuit", lambda: simple("M_HeroSuit", (0.012, 0.013, 0.016), 0.38, 0.2)),
    ("M_HeroCoat", lambda: simple("M_HeroCoat", (0.085, 0.012, 0.016), 0.55)),
    ("M_HeroGlow", lambda: simple("M_HeroGlow", (0.1, 1.0, 0.85), 0.3, 0.0, 1.6)),
    ("M_HeroSkin", hero_skin),
    ("M_Skin", lambda: simple("M_Skin", (0.35, 0.25, 0.2), 0.6)),
    ("M_Hat", lambda: simple("M_Hat", (0.02, 0.02, 0.022), 0.7)),
    ("M_Web", lambda: simple("M_Web", (0.85, 0.9, 0.95), 0.4, 0.0, 0.5)),
    ("M_Moon", lambda: simple("M_Moon", (0.85, 0.9, 1.0), 1.0, 0.0, 4.0, unlit=True)),
]


def build_materials():
    ok = 0
    for name, fn in MATERIALS:
        try:
            fn()
            ok += 1
        except Exception:
            log("material failed: %s\n%s" % (name, traceback.format_exc()), True)
    log("%d of %d materials built" % (ok, len(MATERIALS)))


def materials():
    """Rebuild only the materials (quick). Safe to run while the game is playing."""
    build_materials()
    try:
        eal.save_directory("/Game/Nocturne/Materials", only_if_is_dirty=True, recursive=True)
    except Exception:
        log("save failed\n" + traceback.format_exc(), True)
    log("materials rebuilt with %d problem(s)" % len(_problems))
    flush_log()


# --------------------------------------------------------------------------- entry point
def run(force=False):
    if os.path.exists(MARK) and not force:
        return
    log("Nocturne setup v%s starting" % VERSION)
    steps = (("models", import_meshes), ("sounds", import_audio), ("characters", import_characters), ("materials", build_materials))
    try:
        with unreal.ScopedSlowTask(len(steps), "Nocturne: first-run setup") as task:
            task.make_dialog(False)
            for label, fn in steps:
                task.enter_progress_frame(1, "Nocturne: " + label)
                try:
                    fn()
                except Exception:
                    log("step failed: %s\n%s" % (label, traceback.format_exc()), True)
    except Exception:
        log("setup aborted\n" + traceback.format_exc(), True)
    try:
        eal.save_directory("/Game/Nocturne", only_if_is_dirty=True, recursive=True)
    except Exception:
        log("save failed\n" + traceback.format_exc(), True)
    log("Nocturne setup finished with %d problem(s)" % len(_problems))
    flush_log()
    try:
        with open(MARK, "w") as f:
            f.write("done")
    except Exception:
        pass
    try:
        if _problems:
            msg = ("Setup finished with %d problem(s). The game still runs, with plain stand-ins for anything missing.\n\n"
                   "Details: Saved/NocturneSetup.log\n\nPress Play to start.") % len(_problems)
        else:
            msg = "The city kit, sounds and materials are ready.\n\nWait for 'Compiling Shaders' to finish, then press Play."
        unreal.EditorDialog.show_message("Nocturne", msg, unreal.AppMsgType.OK)
    except Exception:
        pass
