# Unreal runs this file automatically when the editor starts.
# It waits a few seconds for the editor to settle, then runs the one-time Nocturne setup.
import unreal

_state = {"t": 0.0, "handle": None}


def _tick(delta):
    _state["t"] += delta
    if _state["t"] < 5.0:
        return
    unreal.unregister_slate_post_tick_callback(_state["handle"])
    try:
        import nocturne_setup
        nocturne_setup.run()
    except Exception as ex:  # never block the editor
        unreal.log_warning("[Nocturne] setup did not run: %s" % ex)


_state["handle"] = unreal.register_slate_post_tick_callback(_tick)
