# /// script
# requires-python = ">=3.10"
# dependencies = ["websockets>=15,<18"]
# ///
"""Read-only live check. Run uv run tools/check_device.py http://radar.local/."""

import argparse
import gzip
import json
import math
import re
import sys
import time
from urllib.parse import urlsplit
from urllib.request import ProxyHandler, Request, build_opener

SUPPORTED_BOARDS = {"ESP32", "ESP32-S2", "ESP32-S3", "ESP32-C3", "ESP32-C6"}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def integer(value, low=0, high=2**64 - 1):
    return type(value) is int and low <= value <= high


def validate_v2(sample):
    labels = {"unknown", "human", "object"}
    for key, maximum in [
        ("session", 2**32 - 1), ("quality", 100), ("activeBands", 24),
        ("sceneScore", 100), ("calibrationSamples", 65535),
        ("accepted", 2**32 - 1), ("skipped", 2**32 - 1),
    ]:
        check(integer(sample[key], 0, maximum), f"Invalid {key}")
    check(all(type(sample[k]) is bool for k in ("unstable", "sceneChanged")),
          "Invalid signal flags")
    stats = sample["stats"]
    check(integer(stats["motions"]) and integer(stats["changes"]) and
          integer(stats["motionMs"], 0, sample["uptime"]) and
          integer(stats["activeMs"], 0, stats["motionMs"]) and
          (stats["lastMotion"] is None or integer(stats["lastMotion"], 0, sample["uptime"])),
          "Invalid session statistics")
    training = sample["training"]
    check(all(integer(training[k], 0, 6) for k in ("human", "object")) and
          all(type(training[k]) is bool for k in ("ready", "mismatch")) and
          all(integer(training[k], 0, 100) for k in ("progress", "similarity")) and
          training["match"] in labels and training["target"] in labels,
          "Invalid training data")
    if training["ready"]:
        check(not training["mismatch"] and min(training["human"], training["object"]) >= 3,
              "Model ready without enough examples on this link")
    if training["match"] == "unknown":
        check(training["similarity"] == 0, "Unknown match has nonzero similarity")
    else:
        check(training["ready"] and not sample["unstable"] and training["similarity"] > 0,
              "Match reported without a ready model or stable signal")
    led = sample["led"]
    check(all(type(led[k]) is bool for k in ("supported", "ok", "testing")) and
          all(integer(led[k], 0, 255) for k in ("red", "green", "blue")) and
          all(integer(led[k], 0, 100) for k in ("brightness", "heat")) and
          (not led["supported"] or led["pin"] in (38, 48)), "Invalid LED status")
    ids = set()
    for event in sample["events"]:
        check(integer(event["id"], 1) and event["id"] not in ids and
              integer(event["duration"], 0, sample["uptime"]) and
              type(event["interrupted"]) is bool and event["match"] in labels,
              "Invalid or duplicate event")
        ids.add(event["id"])


def validate_homekit(home, board):
    basic = {"ready", "paired", "display", "filter", "motion", "occupied", "valid"}
    flags = basic | {"alerts", "strong", "changed", "rotate", "calibrating"}
    full = flags | {"page", "rotateSeconds", "strongThreshold", "accessory"}
    # Older builds report the seven flags only. Reject partial upgrades and any
    # extra data, particularly pairing information, in both REST and WebSocket.
    check(isinstance(home, dict) and home.keys() in (basic, full) and
          all(type(home[k]) is bool for k in flags.intersection(home)), "Invalid Apple Home status")
    check(not home["motion"] or home["occupied"], "Apple Home motion without occupancy")
    check(home["valid"] or not home["occupied"], "Apple Home occupancy without signal")
    if home.keys() == basic:
        return
    check(integer(home["page"], -1, 2) and (home["page"] == -1) == (board == "ESP32-C3") and
          (home["page"] >= 0 or not home["rotate"]), "Invalid Apple Home screen page")
    check(integer(home["rotateSeconds"], 5, 120) and integer(home["strongThreshold"], 1, 100),
          "Invalid Apple Home control range")
    name = home["accessory"]
    check(isinstance(name, str) and (not name or re.fullmatch(r"WiFi Radar [0-9A-F]{4}", name)),
          "Invalid Apple Home accessory name")


def validate_lab(sample):
    link = sample["linkId"]
    check(len(link) == 8 and all(c in "0123456789abcdef" for c in link), "Invalid link ID")
    check(type(sample["mqtt"]) is bool, "Invalid MQTT state")
    if "homekit" in sample:
        validate_homekit(sample["homekit"], sample["board"])

    fingerprint = sample["fingerprint"]
    check(fingerprint is None or
          (len(fingerprint) == 24 and all(integer(v, 0, 255) for v in fingerprint)),
          "Invalid room profile")
    trace = sample["micro"]
    check(len(trace) <= 32 and (not trace or fingerprint is not None), "Invalid micro trace")
    previous = -1
    for at, value in trace:
        check(integer(at, max(previous, sample["uptime"] - 1050), sample["uptime"])
              and integer(value, -32767, 32767), "Invalid micro sample")
        previous = at
    game = sample["stealth"]
    check(game["phase"] in {"idle", "ready", "playing", "clear", "detected", "signal", "stopped"}
          and game["active"] is (game["phase"] in {"ready", "playing"})
          and integer(game["level"], 0, 3) and integer(game["remainingMs"], 0, 20000)
          and integer(game["score"], 0, 1000) and integer(game["peak"], 0, 100),
          "Invalid stealth round")
    sig = sample["signatures"]
    check(len(sig["names"]) == len(sig["counts"]) == 6 and
          all(isinstance(s, str) and len(s) <= 20 for s in sig["names"]) and
          all(integer(n, 0, 3) for n in sig["counts"]) and
          all(type(sig[k]) is bool for k in ("busy", "muted", "alert", "mismatch")) and
          all(integer(sig[k], 0, 6) for k in ("slot", "match")) and
          all(integer(sig[k], 0, 100) for k in ("progress", "similarity")) and
          integer(sig["sequence"]) and integer(sig["suppressed"]), "Invalid gesture or filter status")
    for event in sample["events"]:
        if event["type"] == "motion":
            check(integer(event["pulses"], 0, 255) and len(event["dna"]) == 24 and
                  all(integer(v, 0, 100) for v in event["dna"]), "Invalid Motion DNA")


def validate_history(raw, session):
    history = json.loads(raw)
    points = history["points"]
    heat = history["heat"]
    check(history["session"] == session, "Device restarted while fetching history")
    check(isinstance(points, list) and 0 < len(points) <= 120, "Missing or oversized history")
    check(isinstance(heat, list) and len(heat) == len(points), "Missing heat samples")
    previous = -1
    for (at, activity, rssi, rate), bands in zip(points, heat):
        check(bands is None if activity < 0 else
              isinstance(bands, list) and len(bands) == 24 and all(integer(v, 0, 100) for v in bands),
              "Incorrect heat sample")
        # -1 is an intentional activity gap during calibration or a lost signal.
        check(integer(at, previous + 1) and integer(activity, -1, 100) and
              integer(rssi, -128, 0) and integer(rate, 0, 100),
              "Invalid or out-of-order history point")
        previous = at
    return points


def validate_system(raw, status):
    system = json.loads(raw)
    check(isinstance(system, dict), "Invalid system response")
    check(system["board"] in SUPPORTED_BOARDS and
          integer(system["session"], 0, 2**32 - 1) and
          all(system[key] == status[key] for key in ("board", "version", "session")),
          "System and status identity differ")
    check(integer(system["uptime"], status["uptime"]), "Stale system uptime")
    check(integer(system["revision"]) and integer(system["cores"], 1, 2) and
          integer(system["mhz"], 1) and
          all(isinstance(system[k], str) and system[k].strip() for k in ("idf", "reset")),
          "Invalid chip or SDK details")
    temp = system["dieC"]
    check(temp is None or (type(temp) in (int, float) and math.isfinite(temp)),
          "Invalid die temperature")

    flash, configured = system["flashBytes"], system["configuredBytes"]
    app, partition = system["appBytes"], system["partitionBytes"]
    check(integer(configured, 1) and (flash is None or integer(flash, configured)) and
          integer(partition, 1, configured) and (app is None or integer(app, 1, partition)),
          "Invalid flash or application sizes")
    for key, field in (("heap", "free"), ("psram", "free"), ("nvs", "used")):
        stats = system[key]
        if stats is None and key != "heap":
            continue
        check(isinstance(stats, dict) and integer(stats["total"], 1) and
              integer(stats[field], 0, stats["total"]), f"Invalid {key} usage")
    heap = system["heap"]
    check(all(integer(heap[k], 0, heap["free"]) for k in ("minimum", "largest")),
          "Invalid heap statistics")

    def percent(value):
        return type(value) in (int, float) and 0 <= value <= 100

    cpu, tasks, window = system["cpu"], system["tasks"], system["windowMs"]
    check(integer(window, 0, system["uptime"]) and integer(system["taskCount"]),
          "Invalid CPU measurement window or task count")
    check(isinstance(cpu, list) and len(cpu) == system["cores"] and
          all(load is None or percent(load) for load in cpu), "Invalid per-core usage")
    check(isinstance(tasks, list) and len(tasks) <= min(6, system["taskCount"]) and
          all(isinstance(t, dict) and isinstance(t["name"], str) and t["name"].strip() and
              percent(t["cpu"]) for t in tasks), "Invalid task usage")
    check(window or (not tasks and all(load is None for load in cpu)),
          "CPU usage reported without a measurement window")
    return system


def inspect_system(opener, origin, status):
    # Firmware before 3.2 has no system endpoint. Compare numeric components for 3.10+.
    if "version" not in status or tuple(map(int, status["version"].split(".")[:2])) < (3, 2):
        return

    def snapshot():
        with opener.open(origin + "/api/system", timeout=5) as res:
            return validate_system(res.read(), status)

    first = snapshot()
    # Sampling is on demand. A first read may only establish the runtime counters.
    time.sleep(1.2)
    last = snapshot()
    elapsed = last["uptime"] - first["uptime"]
    check(elapsed > 0, "System snapshots are stale")
    print(f'System passed, two snapshots {elapsed} ms apart, {last["cores"]} core(s) at {last["mhz"]} MHz, '
          f'IDF {last["idf"]}, reset {last["reset"]}, {last["heap"]["free"]:,} heap bytes free')
    temp = "unavailable" if last["dieC"] is None else f'{last["dieC"]:g} C'
    flash = "unavailable" if last["flashBytes"] is None else f'{last["flashBytes"]:,} bytes'
    print(f'Die temperature {temp}, physical flash {flash}, {last["configuredBytes"]:,} bytes configured')
    loads = ", ".join("unavailable" if v is None else f"{v:g}%" for v in last["cpu"])
    print(f'CPU per core ({last["windowMs"]} ms): {loads}, {last["taskCount"]} tasks')
    if last["tasks"]:
        print("Top tasks: " + ", ".join(f'{t["name"]} {t["cpu"]:g}%' for t in last["tasks"]))


def validate_sensors(raw, status):
    sensors = json.loads(raw)
    check(isinstance(sensors, dict) and sensors["board"] in SUPPORTED_BOARDS and
          integer(sensors["session"], 0, 2**32 - 1) and
          all(sensors[key] == status[key] for key in ("board", "session")),
          "Sensors and status identity differ")
    check(integer(sensors["uptime"], status["uptime"]), "Stale sensor uptime")
    for key in ("pins", "adc"):
        pins = sensors[key]
        check(isinstance(pins, list) and pins and all(integer(p, 1, 63) for p in pins)
              and len(set(pins)) == len(pins), f"Invalid GPIO list for {key}")

    # TTGO identifies as ESP32, with a reduced pin map (sensor_board_ttgo).
    ttgo = (sensors["board"] == "ESP32" and set(sensors["pins"]) == {21, 22, 25, 26, 27, 32, 33}
            and set(sensors["adc"]) == {32, 33, 36, 39})
    channels = {"bme280": 3, "bmp280": 2, "sht31": 2, "bh1750": 1, "dht11": 2, "dht22": 2,
                "ds18b20": 1, "pir": 1, "digital": 1, "output": 1, "analog": 1, "soil": 1}
    modules = sensors["modules"]
    check(isinstance(modules, list) and len(modules) <= 6, "Invalid module list")
    slots = set()
    for m in modules:
        check(isinstance(m, dict) and integer(m["slot"], 1, 6) and m["slot"] not in slots,
              "Invalid or duplicate module slot")
        slots.add(m["slot"])
        kind, state, values = m["type"], m["state"], m["values"]
        analog = kind in ("analog", "soil")
        i2c = kind in ("bme280", "bmp280", "sht31", "bh1750")
        pins, adc = sensors["pins"], sensors["adc"]
        if ttgo and state == "disabled" and m["enabled"] is False:
            # Retained slots can refer to pins from the standard ESP32 build.
            pins = pins + [4, 18, 19, 23]
            adc = adc + [34, 35]
        check(kind in channels and isinstance(m["name"], str) and m["name"].strip() and
              integer(m["interval"], 1, 60) and type(m["invert"]) is bool and
              integer(m["pin"]) and m["pin"] in (adc if analog else pins) and
              integer(m["pin2"]) and integer(m["address"], 0, 127) and
              (m["pin2"] in pins and m["pin2"] != m["pin"] and m["address"]
               if i2c else m["pin2"] == m["address"] == 0),
              "Invalid sensor configuration")
        check(state in ("ok", "waiting", "disabled", "error") and
              m["enabled"] is (state != "disabled") and integer(m["at"], 0, sensors["uptime"]) and
              (m["at"] == 0) == (state in ("disabled", "waiting")), "Invalid module status")
        check(isinstance(values, list) and len(values) == (channels[kind] if state == "ok" else 0)
              and all(type(v) in (int, float) and math.isfinite(v) for v in values),
              "Invalid sensor readings")
        if values and (analog or kind in ("pir", "digital", "output")):
            level = values[0]
            check(0 <= level <= (4095 if analog else 1) and level == int(level), "Invalid GPIO level")
    return sensors


def inspect_sensors(opener, origin, status):
    if "version" not in status or tuple(map(int, status["version"].split(".")[:2])) < (3, 4):
        return
    with opener.open(origin + "/api/sensors", timeout=5) as res:
        modules = validate_sensors(res.read(), status)["modules"]
    print(f"Sensor API passed, {len(modules)} of 6 slots configured")
    for m in modules:
        print(f'Slot {m["slot"]} ({m["type"]}) {m["state"]}')


def validate(raw):
    sample = json.loads(raw)
    check(sample["state"] in {"no_signal", "calibrating", "idle", "motion", "changed"},
          "Unknown detector state")
    check(type(sample["presence"]) is bool, "Invalid presence flag")
    check(sample["board"] in SUPPORTED_BOARDS, "Unknown board")
    for key, low, high in [
        ("progress", 0, 100), ("activity", 0, 100), ("threshold", 0, 100),
        ("sensitivity", 1, 100), ("hold", 5, 120), ("rssi", -128, 0),
        ("channel", 1, 14), ("pps", 0, 100),
    ]:
        check(type(sample[key]) is int and low <= sample[key] <= high, f"Invalid {key}")
    check(len(sample["bins"]) == 24 and all(
        type(item) is int and 0 <= item <= 100 for item in sample["bins"]), "Invalid CSI bins")
    check(integer(sample["uptime"]), "Invalid device uptime")
    previous = sample["uptime"]
    for event in sample["events"]:
        check(0 <= event["at"] <= previous and 0 <= event["peak"] <= 100 and event["type"],
              "Invalid event or order")
        previous = event["at"]
    if "version" in sample:
        check(str(sample["version"]).startswith(("2.", "3.")), "Unsupported firmware version")
        validate_v2(sample)
        if str(sample["version"]).startswith("3."):
            validate_lab(sample)
    return sample


def inspect(address):
    from websockets.sync.client import connect

    url = urlsplit(address if "://" in address else "http://" + address)
    check(url.scheme == "http" and url.hostname and not url.username and not url.password,
          "Use the device's local HTTP address")
    origin = "http://" + url.netloc
    opener = build_opener(ProxyHandler({}))
    with opener.open(Request(origin + "/", headers={"Accept-Encoding": "gzip"}), timeout=5) as res:
        check(res.headers.get("Content-Encoding") == "gzip", "Expected a gzip dashboard")
        page = gzip.decompress(res.read()).lower()
        check(b"<html" in page and b"/api/status" in page, "Dashboard missing or incomplete")
    with opener.open(origin + "/api/status", timeout=5) as res:
        initial = validate(res.read())
    print(f'{initial["board"]} at {initial["ip"]} on channel {initial["channel"]}')
    print(f"Dashboard and REST passed ({len(page):,} bytes uncompressed)")
    # Older firmware lacks a version field and a trace endpoint.
    history = None
    if "version" in initial:
        with opener.open(origin + "/api/history", timeout=5) as res:
            history = validate_history(res.read(), initial["session"])
        print(f'Firmware {initial["version"]}, {len(history)} history points verified')
    inspect_system(opener, origin, initial)
    inspect_sensors(opener, origin, initial)

    with connect("ws://" + url.netloc + "/ws", origin=origin, open_timeout=5,
                 close_timeout=2, proxy=None) as stream:
        frames = [validate(stream.recv(timeout=4)) for _ in range(5)]
    times = [frame["uptime"] for frame in frames]
    check(all(a < b for a, b in zip(times, times[1:])), "WebSocket frames are stale")
    last = frames[-1]
    if history is not None:
        check(all(s.get("session") == initial["session"] and s.get("version") == initial["version"]
                  for s in frames), "WebSocket and REST sessions differ")
        check(history[-1][0] <= times[-1], "History is ahead of the live stream")
        t = last["training"]
        print(f'Link quality {last["quality"]}/100, {last["activeBands"]}/24 active bands, '
              f'scene score {last["sceneScore"]}/100, LED {last["led"]["mode"]}')
        print(f'{t["human"]} human examples, {t["object"]} object examples, '
              f'current match {t["match"]}')
    print(f'WebSocket passed, five snapshots in {times[-1] - times[0]} ms')
    print(f'{last["state"]}, {last["pps"]} packets/s, {last["rssi"]} dBm')
    if last["state"] == "no_signal":
        print("The API is working, but usable CSI is missing. Check the router and link.")
        return 2
    return 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", nargs="?", default="http://radar.local/")
    try:
        sys.exit(inspect(parser.parse_args().address))
    except Exception as error:
        print(f"Check failed: {error}", file=sys.stderr)
        sys.exit(1)
