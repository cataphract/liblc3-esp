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
    out = subprocess.run([sys.executable, "-m", "esp_idf_size", "--archives", "--format", "json", path], check=True,
                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True).stdout
    lib = json.loads(out)["liblc3.a"]
    return {"iram": lib.get(".iram0.text", 0), "ram": lib["ram_st_total"] - lib.get(".iram0.text", 0),
            "flash": lib["flash_total"]}


if __name__ == "__main__":
    main()
