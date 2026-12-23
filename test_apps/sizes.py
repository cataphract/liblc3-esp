#!/usr/bin/env python3
"""Prints, as JSON, the memory the codec library takes in ESP-IDF builds, from their linker maps.

    python sizes.py NAME=MAP_FILE [NAME=MAP_FILE ...]

iram: code in internal RAM. ram: static data in internal RAM. flash: bytes in the flash image (the code and data that
are copied to internal RAM included). Needs the ESP-IDF Python environment.
"""
import json
import subprocess
import sys


def main():
    print(json.dumps({name: sizes(path) for name, path in (a.split("=", 1) for a in sys.argv[1:])}, indent=1))


def sizes(path):
    text = report(path, "json2")   # ESP-IDF 6; the tool of ESP-IDF 5 has "json" only
    if text is None:
        lib = json.loads(report(path, "json"))["liblc3.a"]
        iram = lib.get(".iram0.text", 0)
        return {"iram": iram, "ram": lib["ram_st_total"] - iram, "flash": lib["flash_total"]}

    lib = next(a for a in json.loads(text).values() if a["abbrev_name"] == "liblc3.a")
    s = {}   # a section can be in several memory types: on the ESP32-S3, .iram0.text is in IRAM and in DIRAM
    for m in lib["memory_types"].values():
        for name, v in m["sections"].items():
            s[name] = s.get(name, 0) + v["size"]
    iram = s.get(".iram0.text", 0)
    ram = sum(v for name, v in s.items() if name.startswith(".dram0."))
    flash = sum(v for name, v in s.items() if name.startswith(".flash."))
    return {"iram": iram, "ram": ram, "flash": flash + iram + s.get(".dram0.data", 0)}


def report(path, fmt):
    r = subprocess.run([sys.executable, "-m", "esp_idf_size", "--archives", "--format", fmt, path],
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if r.returncode and fmt != "json2":
        sys.exit(r.stderr)
    return r.stdout if r.returncode == 0 else None


if __name__ == "__main__":
    main()
