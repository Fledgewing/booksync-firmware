#!/usr/bin/env python3
"""Regenerate the 0.11 build 1166 saved Wi-Fi fixture with the 0.11 code itself.

Build 1166 is Fledgewing/Orbify 77be1ec7 (test/011-all): CrossInk 0695f2e1 plus
the Orbify overlay patches. Only 0089, 0091 and 0092 touch the Wi-Fi store or
its obfuscation, so this compiles WifiCredentialStore::fromJson/toJson and
ObfuscationUtils from those exact sources, loads synthetic pre-1166 profiles,
and serializes them the way 1166 PersistableStore::saveToFile does
(compact serializeJson). Every value is synthetic.

Two outputs: sd/ for the host tests, keyed with the BookSync host-test key
{2,0,0,0,0,1}; emulator/ for the emu012 upgrade scenario, keyed with eink-qemu's
default station MAC 52:54:00:12:34:56 (no efuse file is used) and naming its
synthetic open AP as the last connected network. Neither is a device MAC.

usage: generate.py <crossink-checkout> <orbify-checkout> <ArduinoJson/src> [--check]
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

CROSSINK = "0695f2e1"
ORBIFY = "77be1ec7"
PATCHES = ("0089-credential-text-validation", "0091-wifi-credential-compatibility",
           "0092-retain-unreadable-wifi-profiles")
STUBS = ("Arduino.h", "Logging.h", "MD5Builder.h", "PersistableStore.h", "base64.h", "mbedtls/base64.h")
HERE = Path(__file__).resolve().parent
# (output, key, last connected / open network or None)
OUTPUTS = (
    (HERE / "sd/.crosspoint/wifi.json", "2, 0, 0, 0, 0, 1", None),
    (HERE / "emulator/.crosspoint/wifi.json", "0x52, 0x54, 0x00, 0x12, 0x34, 0x56", "PICSimLabWifi"),
)
KEY = """#pragma once
#include <cstdint>
#include <cstring>
inline int esp_efuse_mac_get_default(uint8_t* out) {
  constexpr uint8_t key[6]{%s};
  std::memcpy(out, key, 6);
  return 0;
}
"""
MAIN = r'''
#include <WifiCredentialStore.h>
#include <ObfuscationUtils.h>
#include <cstdio>
#include <string>
int main(int argc, char** argv) {
  // Profiles saved before 1166's last save: one 0.11 itself cannot read
  // (0092 retains it verbatim), one validated octet password from the 1010
  // writer (0091 keeps every byte) and an ordinary network, or the
  // emulator's open AP when one is named.
  const bool open = argc > 2;
  JsonDocument input;
  input["lastConnectedSsid"] = open ? argv[2] : "synthetic-network";
  auto rows = input["credentials"].to<JsonArray>();
  auto bad = rows.add<JsonObject>();
  bad["ssid"] = "synthetic-unreadable";
  bad["password_obf"] = "not-base64!";
  auto octets = rows.add<JsonObject>();
  octets["ssid"] = "synthetic-octets";
  octets["password_obf"] = obfuscation::obfuscateToBase64(std::string("synthetic-\x01\xff-octets", 19));
  auto good = rows.add<JsonObject>();
  good["ssid"] = open ? argv[2] : "synthetic-network";
  good["password_obf"] = open ? std::string() : obfuscation::obfuscateToBase64("synthetic-wifi-secret");
  auto& store = WifiCredentialStore::getInstance();
  if (!store.fromJson(input.as<JsonVariantConst>())) return 1;
  JsonDocument saved;
  store.toJson(saved);
  std::string text;
  serializeJson(saved, text);
  FILE* f = std::fopen(argv[1], "wb");
  return f && std::fwrite(text.data(), 1, text.size(), f) == text.size() && !std::fclose(f) ? 0 : 1;
}
'''


def show(repo, rev, path):
    return subprocess.run(["git", "-C", str(repo), "show", f"{rev}:{path}"], check=True,
                          capture_output=True).stdout


def main():
    if len(sys.argv) not in (4, 5) or (len(sys.argv) == 5 and sys.argv[4] != "--check"):
        sys.exit(__doc__)
    crossink, orbify, ajson = (Path(p).resolve() for p in sys.argv[1:4])
    with tempfile.TemporaryDirectory() as directory:
        d = Path(directory)
        up = d / "up"
        for path in ("src/WifiCredentialStore.h", "src/WifiCredentialStore.cpp", "lib/Serialization/ObfuscationUtils.h",
                     "lib/Serialization/ObfuscationUtils.cpp", "lib/Serialization/CredentialText.h"):
            try:
                data = show(crossink, CROSSINK, path)
            except subprocess.CalledProcessError:
                continue  # Added by 0089.
            (up / path).parent.mkdir(parents=True, exist_ok=True)
            (up / path).write_bytes(data)
        subprocess.run(["git", "init", "-q", str(up)], check=True)
        for name in PATCHES:
            patch = d / f"{name}.patch"
            patch.write_bytes(show(orbify, ORBIFY, f"xteink/overlay/patches/v2.0/{name}.patch"))
            subprocess.run(["git", "-C", str(up), "apply", "--include=src/WifiCredentialStore.*",
                            "--include=lib/Serialization/*", str(patch)], check=True)
        stubs = d / "stubs"
        for name in STUBS:
            (stubs / name).parent.mkdir(parents=True, exist_ok=True)
            (stubs / name).write_bytes(show(orbify, ORBIFY, f"xteink/test/credentials/stubs/{name}"))
        source = (up / "src/WifiCredentialStore.cpp").read_text()
        start = source.index("void WifiCredentialStore::toJson(")
        end = source.index("bool WifiCredentialStore::loadFromFile(", start)
        (d / "store.cpp").write_text("#include <WifiCredentialStore.h>\n#include <ObfuscationUtils.h>\n"
                                     "#include <Logging.h>\n#include <algorithm>\n#include <cstring>\n"
                                     "#include <utility>\n" + source[start:end])
        (d / "main.cpp").write_text(MAIN)
        for index, (out, key, network) in enumerate(OUTPUTS):
            (stubs / "esp_mac.h").write_text(KEY % key)
            gen = d / f"gen{index}"
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", f"-I{stubs}", f"-I{ajson}",
                            f"-I{up / 'src'}", f"-I{up / 'lib/Serialization'}", str(d / "main.cpp"),
                            str(d / "store.cpp"), str(up / "lib/Serialization/ObfuscationUtils.cpp"), "-o",
                            str(gen)], check=True)
            target = d / f"wifi{index}.json" if len(sys.argv) == 5 else out
            target.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run([str(gen), str(target)] + ([network] if network else []), check=True)
            if len(sys.argv) == 5 and target.read_bytes() != out.read_bytes():
                sys.exit(f"{out.relative_to(HERE)} differs from the 1166 writer output")


if __name__ == "__main__":
    main()
