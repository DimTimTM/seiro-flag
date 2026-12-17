"""Build the SEIRO FLAG SimHub RGB-matrix profile.

    python make_profile.py                 -> "SEIRO FLAG - Race.ledsprofile" (import in SimHub)
    python make_profile.py --install DIR   -> also writes it into SimHub device settings (SimHub must be CLOSED)

Container JSON follows what SimHub 9.13.x itself saves for 8x8 matrix profiles (see reference/).
In a SimHub matrix profile, containers lower in the list are drawn ON TOP of the ones above.
Animation frames use "row,col,Color" triplets.
"""
import argparse
import base64
import copy
import json
import os
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
PROFILE_ID = "5e1f0f1a-6f1a-4c2e-9a5e-5e1f0f1a0001"   # stable id so re-imports replace, not duplicate
PROFILE_NAME = "SEIRO FLAG - Race"

# SimHub's own default flag animations (from SimHub 9.13.7, FlagsContainer.FlagSettings)
FLAG_ORDER = ["Red", "Disqualified", "Orange", "OneLapToGreen", "FullCourseCaution", "Debris",
              "Checkered", "Yellow", "Black", "FurledBlack", "Blue", "White", "Green"]


def cid(name):
    return str(uuid.uuid5(uuid.UUID(PROFILE_ID), name))


def base(ctype, desc, name, **kw):
    d = dict(kw)
    d.update({"StartPositionMatrix": 1, "StartPositionX": 1, "StartPositionY": 1,
              "ContainerId": cid(name), "ContainerType": ctype, "Description": desc,
              "IsEnabled": True, "DeviceKind": 2})
    return d


def group(ctype, desc, name, children, clear=True):
    d = {"ClearBackgroundWhenActive": clear, "StartPositionXEx": 1, "StartPositionYEx": 1,
         "LedContainers": children}
    d.update({"StartPositionMatrix": 1, "ContainerId": cid(name), "ContainerType": ctype,
              "Description": desc, "IsEnabled": True, "DeviceKind": 2})
    return d


def frame(rows, palette, duration):
    cells = []
    for r, line in enumerate(rows):
        for c, ch in enumerate(line):
            cells.append(f"{r},{c},{palette.get(ch, 'Black')}")
    return {"Colors": ";".join(cells), "FrameDuration": duration}


def animation(name, desc, frames, pen="White"):
    return base("AnimationContainer", desc, name,
                Animation={"Columns": 8, "Rows": 8, "Frames": frames, "PenColor": pen})


P = ["........",
     ".#####..",
     ".##..##.",
     ".##..##.",
     ".#####..",
     ".##.....",
     ".##.....",
     "........"]
P_INV = ["".join("o" if ch == "#" else "#" for ch in row) for row in P]


def flags_container(src_flags):
    settings = [copy.deepcopy(src_flags[n]) for n in FLAG_ORDER]
    for s in settings:
        s["Enabled"] = True
    c = {"FlagSettings": settings}
    for n in FLAG_ORDER:
        c[f"Enable{n}Animation"] = True
    c.update(base("FlagsContainer", "Show flags animation", "flags"))
    return c


def build(src_flags):
    blue_p = animation("limiter_anim", "Pit limiter ON: pulsing blue P", [
        frame(P, {"#": "#1E5BFF"}, 600),
        frame(P, {"#": "#0A2A80"}, 400),
    ], pen="#1E5BFF")
    red_warn = animation("pitlane_warn_anim", "In pit lane WITHOUT limiter: flashing red P", [
        frame(P, {"#": "Red"}, 180),
        frame(P_INV, {"#": "#C00000", "o": "Black"}, 180),
    ], pen="Red")

    gear = base("GearContainer", "Show current gear (blinks red at the rev limit = shift light)", "gear",
                FontName="THICK8x8", Color="White", RedlineColor="Red", RedlineBlink=True, RedlineBlinkDelay=100)

    running = group("GameRunningGroupContainer", "Enable content if the game is running", "running", [
        gear,
        group("GameCarSpeedLimiterGroupContainer", "Pit limiter ON", "limiter", [blue_p]),
        group("GameCarInPitLaneGroupContainer", "Car in the pit lane", "pitlane", [
            red_warn,
            group("GameCarSpeedLimiterGroupContainer", "Pit limiter ON (in pit lane)", "pitlane_limiter",
                  [copy.deepcopy(blue_p) | {"ContainerId": cid("pitlane_limiter_anim")}]),
        ]),
        flags_container(src_flags),
        base("SpotterContainer", "Spotter: car on the LEFT", "spotter_left", SpotterStyle=3, ClearBackgroundWhenActive=False),
        base("SpotterContainer", "Spotter: car on the RIGHT", "spotter_right", SpotterStyle=4, ClearBackgroundWhenActive=False),
    ])

    return {
        "CarChoices": [],
        "UseStrictJSIsolation": True,
        "EmbeddedJavascript": None,
        # preview state in SimHub's editor: game running, 3rd gear, no flags (tick flags in "test data editor")
        "TestLedsGameData": json.load(open(os.path.join(HERE, "reference", "test_data_clean.json"), encoding="utf-8")),
        "LedContainers": [running],
        "GlobalBrightness": 100.0,
        "GlobalBrightnessPreset": {"CurrentMode": 0, "Brightness": 100.0, "BrightnessSettings": {}},
        "UseProfileBrightness": False,
        "DeviceKind": 2,
        "LastLoaded": "0001-01-01T00:00:00",
        "Name": PROFILE_NAME,
        "ProfileId": PROFILE_ID,
        "GameCode": None,
        "CarChoice": None,
    }


def load_reference_flags():
    ref = json.load(open(os.path.join(HERE, "reference", "flags_simhub_9.13.7.json"), encoding="utf-8"))
    return {f["Name"]: f for f in ref}


def install(profile, devices_dir):
    """Add/replace the profile in every SEIRO FLAG device instance and make it active."""
    picture = base64.b64encode(open(os.path.join(HERE, "..", "media", "seiro-flag.png"), "rb").read()).decode()
    index = json.load(open(os.path.join(devices_dir, "index.json"), encoding="utf-8-sig"))
    done = 0
    for inst in index["Instances"]:
        path = os.path.join(devices_dir, inst["InstanceId"], "settings.json")
        if not os.path.exists(path):
            continue
        s = json.load(open(path, encoding="utf-8-sig"))
        led = s.get("Settings", {}).get("ledModuleSettings", {})
        if led.get("VID") != 0x1209 or led.get("PID") != 0x0001:
            continue
        m = s["Settings"]["matrix"]
        m["Profiles"] = [p for p in m["Profiles"] if p.get("ProfileId") != PROFILE_ID] + [profile]
        m["activeProfileId"] = PROFILE_ID
        s["CustomName"] = "SEIRO FLAG"
        s["CustomPicture"] = picture
        json.dump(s, open(path, "w", encoding="utf-8"), indent=2, ensure_ascii=False)
        done += 1
        print("installed into", path)
    return done


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--install", metavar="SIMHUB_DEVICES_DIR")
    a = ap.parse_args()
    prof = build(load_reference_flags())
    out = os.path.join(HERE, PROFILE_NAME + ".ledsprofile")
    json.dump(prof, open(out, "w", encoding="utf-8"), indent=2, ensure_ascii=False)
    print("written", out)
    if a.install:
        print("devices updated:", install(prof, a.install))
