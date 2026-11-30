import os

NAMES = ("cavalry_brain", "cavalry_station", "cavalry_lanes", "cavalry_cycle", "cohesion", "friend_steering", "unit_drill", "cavalry_missions", "lineup", "archer_post", "rotate_line", "cavalry_balance", "cavalry_roles", "cavalry_raid", "mission_rules", "regroup_skirmish", "cavalry_intercept", "hammer_side", "cavalry_screen", "screen_frees_cavalry", "drill_after_contact", "reserve_in_place")
DEFAULT_OFF = set()
ON = {name.strip() for name in os.environ.get("CGAME_FEATURES_ON", "").split(",") if name.strip()}
OFF = {name.strip() for name in os.environ.get("CGAME_FEATURES_OFF", "").split(",") if name.strip()}


def enabled(name):
    return name not in OFF and (name not in DEFAULT_OFF or name in ON)
