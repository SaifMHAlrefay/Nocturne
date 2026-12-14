"""Live tuning helpers for the Nocturne look. Use from the editor's Python console while the game is playing:

    import nocturne_tune as nt
    nt.w(exposure_min_ev=0.0, moon_lux=2.0)     # weather / light / grade values (see NocturneWeather.h)
    nt.c(lamp_candela=4000)                     # city light values (see NocturneCity.h)
    nt.go(x, y, z)                              # move the hero
    nt.cmd("r.VolumetricFog 0")                 # any console command

Values set this way last until you stop playing; to keep one, change its default in the .h file.
"""
import os

import unreal

LOG = os.path.join(unreal.Paths.project_saved_dir(), "NocturneTune.log")


def _log(text):
    with open(LOG, "a") as f:
        f.write(text + "\n")
    unreal.log(text)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def actor(cls):
    found = unreal.GameplayStatics.get_all_actors_of_class(world(), cls)
    return found[0] if found else None


def _set(target, values):
    if target is None:
        _log("FAIL: actor not found (is the game playing?)")
        return
    for key, value in values.items():
        try:
            target.set_editor_property(key, value)
            _log("ok %s.%s = %s" % (target.get_name(), key, value))
        except Exception as ex:
            _log("FAIL %s: %s" % (key, ex))


def w(**values):
    _set(actor(unreal.NocturneWeather), values)


def c(**values):
    _set(actor(unreal.NocturneCity), values)


def h(**values):
    _set(actor(unreal.NocturneHero), values)


def go(x, y, z, yaw=None, pitch=0.0):
    hero = actor(unreal.NocturneHero)
    if hero is None:
        _log("FAIL: no hero")
        return
    hero.set_actor_location(unreal.Vector(x, y, z), False, True)
    if yaw is not None:
        hero.get_controller().set_control_rotation(unreal.Rotator(0.0, pitch, yaw))
    _log("hero moved to %s %s %s" % (x, y, z))


def where():
    hero = actor(unreal.NocturneHero)
    if hero is not None:
        p = hero.get_actor_location()
        v = hero.get_velocity()
        _log("hero at %.0f %.0f %.0f  speed %.0f" % (p.x, p.y, p.z, v.length()))


def cmd(text):
    unreal.SystemLibrary.execute_console_command(world(), text)
    _log("cmd " + text)


def s(**values):
    _set(actor(unreal.NocturneStreetLife), values)


def sky(r, g, b):
    """Tint of the night sky's scattering (and so of the ambient light)."""
    weather = actor(unreal.NocturneWeather)
    comp = weather.get_component_by_class(unreal.SkyAtmosphereComponent) if weather else None
    if comp is None:
        _log("FAIL: no sky")
        return
    comp.set_rayleigh_scattering(unreal.LinearColor(r, g, b, 1.0))
    _log("sky %s %s %s" % (r, g, b))


def look(sky_light=16.0, moon=6.0, sat=1.0, fog=1.5, lo=0.0, hi=1.0, rgb=(0.3, 0.42, 0.5)):
    """The look currently being tried out."""
    w(exposure_min_ev=lo, exposure_max_ev=hi, moon_lux=moon, sky_light_intensity=sky_light, rain_brightness=0.45, saturation=sat,
      fog_scale=fog, fog_color=unreal.LinearColor(0.05, 0.085, 0.1, 1.0), moon_color=unreal.LinearColor(0.72, 0.82, 0.95, 1.0))
    sky(*rgb)
    c(lamp_candela=1500.0, lamp_fog_scattering=0.7)
    s(headlight_candela=2000.0)
    cmd("r.Shadow.Virtual.AllowScreenOverflowMessages 0")


_trace = {"handle": None, "left": 0.0, "next": 0.0, "t": 0.0}


def _trace_tick(dt):
    _trace["left"] -= dt
    _trace["t"] += dt
    _trace["next"] -= dt
    if _trace["next"] <= 0.0:
        _trace["next"] = 0.25
        try:
            hero = actor(unreal.NocturneHero)
            if hero is not None:
                p = hero.get_actor_location()
                v = hero.get_velocity()
                _log("trace %5.2f  pos %8.0f %8.0f %7.0f  vel %6.0f %6.0f %6.0f  speed %5.0f" % (_trace["t"], p.x, p.y, p.z, v.x, v.y, v.z, v.length()))
        except Exception as ex:
            _log("trace failed: %s" % ex)
            _trace["left"] = 0.0
    if _trace["left"] <= 0.0 and _trace["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(_trace["handle"])
        _trace["handle"] = None
        _log("trace end")


def trace(seconds=20.0):
    """Log the hero's position and speed four times a second for a while (Saved/NocturneTune.log)."""
    if _trace["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(_trace["handle"])
    _trace["left"] = seconds
    _trace["next"] = 0.0
    _trace["t"] = 0.0
    _trace["handle"] = unreal.register_slate_post_tick_callback(_trace_tick)
    _log("trace start")


def peds():
    """Log how many pedestrians are out and where the nearest ones are."""
    life = actor(unreal.NocturneStreetLife)
    hero = actor(unreal.NocturneHero)
    if life is None or hero is None:
        _log("FAIL: not playing")
        return
    here = hero.get_actor_location()
    found = []
    for comp in life.get_components_by_class(unreal.SkeletalMeshComponent):
        if comp.is_visible():
            p = comp.get_world_location()
            s = comp.get_world_scale()
            found.append(((p - here).length(), p, s.x))
    found.sort(key=lambda item: item[0])
    _log("pedestrians visible: %d" % len(found))
    for dist, p, scale in found[:4]:
        _log("  ped %.0f away at %.0f %.0f %.0f scale %.2f" % (dist, p.x, p.y, p.z, scale))
    if found:
        for comp in life.get_components_by_class(unreal.SkeletalMeshComponent):
            if comp.is_visible() and (comp.get_world_location() - found[0][1]).length() < 1.0:
                try:
                    head = comp.get_socket_location("Head")
                    foot = comp.get_socket_location("LeftFoot")
                    hips = comp.get_socket_location("Hips")
                    origin, extent, radius = unreal.SystemLibrary.get_component_bounds(comp)
                    _log("  nearest: head %.0f %.0f %.0f  foot %.0f %.0f %.0f  hips %.0f %.0f %.0f" % (head.x, head.y, head.z, foot.x, foot.y, foot.z, hips.x, hips.y, hips.z))
                    _log("  nearest: bounds origin %.0f %.0f %.0f extent %.0f %.0f %.0f radius %.0f  rendered %s  hidden %s" % (
                        origin.x, origin.y, origin.z, extent.x, extent.y, extent.z, radius, comp.was_recently_rendered(0.5),
                        comp.get_editor_property("hidden_in_game")))
                    _log("  nearest: mesh %s  materials %s" % (comp.get_skeletal_mesh_asset().get_name(), [m.get_name() if m else None for m in comp.get_materials()]))
                except Exception as ex:
                    _log("  nearest: detail failed: %s" % ex)
                break


def rig():
    """Log the nearest pedestrian's skeleton: rest pose against the animated pose (for import-scale problems)."""
    life = actor(unreal.NocturneStreetLife)
    comps = [c for c in life.get_components_by_class(unreal.SkeletalMeshComponent) if c.is_visible()] if life else []
    if not comps:
        _log("FAIL: no pedestrians")
        return
    comp = comps[0]
    try:
        mesh = comp.get_skeletal_mesh_asset()
        b = mesh.get_bounds()
        _log("rig: asset bounds origin %.3f %.3f %.3f extent %.3f %.3f %.3f" % (b.origin.x, b.origin.y, b.origin.z, b.box_extent.x, b.box_extent.y, b.box_extent.z))
        count = comp.get_num_bones()
        _log("rig: %d bones" % count)
        for index in range(min(count, 5)):
            name = comp.get_bone_name(index)
            ref = comp.get_ref_pose_transform(index)
            cur = comp.get_socket_transform(name, unreal.RelativeTransformSpace.RTS_COMPONENT)
            _log("rig: bone %d %s parent %s | rest local t %.3f %.3f %.3f s %.3f %.3f %.3f | now comp t %.2f %.2f %.2f s %.3f %.3f %.3f" % (
                index, name, comp.get_parent_bone(name), ref.translation.x, ref.translation.y, ref.translation.z,
                ref.scale3d.x, ref.scale3d.y, ref.scale3d.z, cur.translation.x, cur.translation.y, cur.translation.z,
                cur.scale3d.x, cur.scale3d.y, cur.scale3d.z))
        for name in ("Head", "LeftFoot"):
            cur = comp.get_socket_transform(name, unreal.RelativeTransformSpace.RTS_COMPONENT)
            _log("rig: %s now comp t %.2f %.2f %.2f s %.3f %.3f %.3f" % (name, cur.translation.x, cur.translation.y, cur.translation.z,
                                                                       cur.scale3d.x, cur.scale3d.y, cur.scale3d.z))
    except Exception as ex:
        _log("rig failed: %s" % ex)


def face_ped(distance=450.0):
    """Stand the hero just past the nearest pedestrian so the camera, behind the hero, looks straight at them."""
    import math
    life = actor(unreal.NocturneStreetLife)
    hero = actor(unreal.NocturneHero)
    here = hero.get_actor_location()
    best = None
    for comp in life.get_components_by_class(unreal.SkeletalMeshComponent):
        if comp.is_visible():
            p = comp.get_world_location()
            d = (p - here).length()
            if best is None or d < best[0]:
                best = (d, p)
    if best is None:
        _log("FAIL: no pedestrians")
        return
    p = best[1]
    # Approach from the block's far side of the kerb: step back along X or Y, whichever keeps us on open ground.
    for dx, dy in ((1.0, 0.35), (-1.0, 0.35), (0.35, 1.0), (0.35, -1.0)):
        n = math.hypot(dx, dy)
        x, y = p.x + dx / n * distance, p.y + dy / n * distance
        yaw = math.degrees(math.atan2(p.y - y, p.x - x))
        go(x, y, 140.0, yaw, -8.0)
        break
    _log("facing ped at %.0f %.0f" % (p.x, p.y))


_walk = {"handle": None, "t": 0.0, "first": None}


def _walk_tick(dt):
    _walk["t"] += dt
    if _walk["t"] < 1.0:
        return
    unreal.unregister_slate_post_tick_callback(_walk["handle"])
    _walk["handle"] = None
    try:
        for comp, start in _walk["first"]:
            now = comp.get_world_location()
            move = unreal.Vector(now.x - start.x, now.y - start.y, 0.0)
            toes = (comp.get_socket_location("LeftToeBase") - comp.get_socket_location("LeftFoot")) + \
                   (comp.get_socket_location("RightToeBase") - comp.get_socket_location("RightFoot"))
            toes = unreal.Vector(toes.x, toes.y, 0.0)
            if move.length() < 1.0 or toes.length() < 0.01:
                continue
            move.normalize()
            toes.normalize()
            _log("walk check: moving %.2f %.2f  toes point %.2f %.2f  agreement %.2f (1 = walking forwards, -1 = backwards)" % (
                move.x, move.y, toes.x, toes.y, move.x * toes.x + move.y * toes.y))
    except Exception as ex:
        _log("walk check failed: %s" % ex)


def pedcheck():
    """Do pedestrians face the way they walk? Samples a few over one second and logs the answer."""
    life = actor(unreal.NocturneStreetLife)
    # Only figures that are on screen are animating, so only those can be judged.
    comps = [c for c in life.get_components_by_class(unreal.SkeletalMeshComponent) if c.is_visible() and c.was_recently_rendered(0.3)][:8] if life else []
    _log("walk check: %d pedestrians on screen" % len(comps))
    _walk["first"] = [(c, c.get_world_location()) for c in comps]
    _walk["t"] = 0.0
    _walk["handle"] = unreal.register_slate_post_tick_callback(_walk_tick)


def actors():
    """Log every actor in the running game with its class (to spot leftovers from the template level)."""
    found = unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor)
    _log("actors: %d" % len(found))
    for a in found:
        extra = ""
        for comp in a.get_components_by_class(unreal.LightComponentBase):
            extra += "  [%s intensity %.2f visible %s]" % (comp.get_class().get_name(), comp.get_editor_property("intensity"), comp.is_visible())
        _log("  %s (%s)%s" % (a.get_name(), a.get_class().get_name(), extra))


_slow = {"handle": None, "left": 0.0, "factor": 0.02}


def _slow_tick(dt):
    _slow["left"] -= dt
    if _slow["left"] <= 0.0:
        unreal.unregister_slate_post_tick_callback(_slow["handle"])
        _slow["handle"] = None
        cmd("slomo %s" % _slow["factor"])


def freeze_after(seconds, factor=0.02):
    """Drop the game into extreme slow motion after a delay, so a pose that needs held keys can be looked at."""
    if _slow["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(_slow["handle"])
    _slow["left"] = seconds
    _slow["factor"] = factor
    _slow["handle"] = unreal.register_slate_post_tick_callback(_slow_tick)


def unfreeze():
    cmd("slomo 1")


def sound():
    """Say which sounds are loaded and which are playing right now."""
    for cls in (unreal.NocturneWeather, unreal.NocturneHero):
        who = actor(cls)
        if who is None:
            _log("no %s" % cls)
            continue
        for comp in who.get_components_by_class(unreal.AudioComponent):
            snd = comp.get_editor_property("sound")
            extra = ""
            try:
                extra = "  %.1fs %dch" % (snd.get_editor_property("duration"), snd.get_editor_property("num_channels"))
            except Exception:
                pass
            _log("%s.%s  sound=%s%s  playing=%s  volume=%.3f  pitch=%.2f" % (who.get_name(), comp.get_name(), snd.get_name() if snd else None, extra,
                 comp.is_playing(), comp.get_editor_property("volume_multiplier"), comp.get_editor_property("pitch_multiplier")))
    for name in ("S_RainLoop", "S_DownpourLoop", "S_WindLoop", "S_AirLoop", "S_Thunder1", "S_Thunder2", "S_Thunder3", "S_Whoo1", "S_Whoo2", "S_Whoo3",
                 "S_Aah1", "S_Aah2", "S_Aah3", "S_Oof"):
        obj = unreal.load_object(None, "/Game/Nocturne/Audio/%s.%s" % (name, name))
        _log("asset %-15s %s" % (name, "missing" if obj is None else "%.2fs %dch looping=%s" % (obj.get_editor_property("duration"),
             obj.get_editor_property("num_channels"), obj.get_editor_property("looping"))))


def hero():
    return actor(unreal.NocturneHero)


def state(label=""):
    who = hero()
    if who is not None:
        p = who.get_actor_location()
        _log("%s z %.0f  %s" % (label, p.z, who.debug_state()))


def skin(index):
    who = hero()
    if who is not None:
        who.set_skin(index)
        state("skin")


def wardrobe(is_open=True):
    who = hero()
    if who is not None:
        who.set_wardrobe_open(is_open)


_flip = {"handle": None, "t": 0.0, "next": 0.0, "hold": 0.0, "end": 0.0, "fwd": 0.0, "right": 0.0, "freeze": None, "down": False}


def _flip_tick(dt):
    f = _flip
    f["t"] += dt
    who = hero()
    if who is None:
        f["end"] = 0.0
    else:
        if not f["down"] and 0.25 <= f["t"] < 0.25 + f["hold"]:
            f["down"] = True
            who.debug_trick(True, f["fwd"], f["right"])
        if f["down"] and f["t"] >= 0.25 + f["hold"]:
            f["down"] = False
            who.debug_trick(False, 0.0, 0.0)
            f["hold"] = -1.0
        if f["freeze"] is not None and f["t"] >= f["freeze"]:
            f["freeze"] = None
            cmd("slomo 0.02")
        f["next"] -= dt
        if f["next"] <= 0.0:
            f["next"] = 0.2
            state("flip %5.2f" % f["t"])
    if f["t"] >= f["end"] and f["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(f["handle"])
        f["handle"] = None
        if who is not None:
            who.debug_trick(False, 0.0, 0.0)
        _log("flip end")


def flip(fwd=1.0, right=0.0, hold=3.0, watch=6.0, freeze=None):
    """Hold the trick key with the stick pushed (fwd 1 = front flip, -1 = back flip, right +-1 = twists) for `hold`
    seconds, logging the hero's state five times a second for `watch` seconds. freeze = seconds until slow motion."""
    if _flip["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(_flip["handle"])
    _flip.update(t=0.0, next=0.0, hold=hold, end=watch, fwd=fwd, right=right, freeze=freeze, down=False)
    _flip["handle"] = unreal.register_slate_post_tick_callback(_flip_tick)
    _log("flip start fwd %s right %s hold %s" % (fwd, right, hold))


def side(offset=90.0, pitch=-5.0):
    """Swing the camera round to look at the hero from the side (or any angle from behind) without turning the hero."""
    who = hero()
    pc = unreal.GameplayStatics.get_player_controller(world(), 0)
    if who is not None and pc is not None:
        pc.set_control_rotation(unreal.Rotator(roll=0.0, pitch=pitch, yaw=who.get_actor_rotation().yaw + offset))
