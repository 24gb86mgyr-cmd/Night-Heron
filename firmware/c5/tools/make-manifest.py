#!/usr/bin/env python3
"""Records a release manifest for one built SENTINEL mesh profile.

Copies the bootloader, partition table and application binaries into
release/<profile>/, and writes manifest.json with SHA-256 hashes, sizes,
flash offsets taken from the build's own flasher_args.json (never guessed),
the app partition budget, and the pinned toolchain/SDK identity.

  make-manifest.py <profile> <build_dir> <release_dir>
  make-manifest.py --index <release_dir>
  make-manifest.py --verify-source <release_dir>   # CI: manifests match this tree
"""
import hashlib
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def sha256(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest()


def git(cwd, *args):
    try:
        return subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, check=True).stdout.strip()
    except Exception:
        return None


# Inputs that determine the firmware image. Docs, tests and tools are excluded
# so editing them does not invalidate a release manifest.
SOURCE_ROOTS = ("CMakeLists.txt", "partitions.csv", "sdkconfig.defaults", "sdk.lock",
                "profiles", "main", "components")


def source_digest():
    """SHA-256 over sorted 'sha256  path' lines of every image input.

    A committed manifest cannot name the commit that contains it, so it names
    the content instead; CI recomputes this and rejects a stale manifest.
    """
    files = []
    for root in SOURCE_ROOTS:
        p = ROOT / root
        files += [p] if p.is_file() else [f for f in p.rglob("*") if f.is_file() and "__pycache__" not in f.parts]
    lines = sorted(f"{sha256(f)}  {f.relative_to(ROOT).as_posix()}\n" for f in files)
    return {"sha256": hashlib.sha256("".join(lines).encode()).hexdigest(), "files": len(lines),
            "roots": list(SOURCE_ROOTS)}


def sdk_identity():
    idf = os.environ.get("IDF_PATH")
    zb = os.environ.get("ESP_ZIGBEE_SDK_PATH")
    lock = json.loads((ROOT / "sdk.lock").read_text())
    ident = {
        "lock": lock,
        "esp_idf_commit": git(idf, "rev-parse", "HEAD") if idf else None,
        "esp_zigbee_sdk_commit": git(zb, "rev-parse", "HEAD") if zb else None,
    }
    ident["matches_lock"] = (ident["esp_idf_commit"] == lock["esp_idf"]["commit"]
                             and ident["esp_zigbee_sdk_commit"] == lock["esp_zigbee_sdk"]["commit"])
    return ident


def partition_size(build: Path, name: str) -> int:
    csv = (ROOT / "partitions.csv").read_text().splitlines()
    for line in csv:
        if line.strip().startswith("#") or not line.strip():
            continue
        cols = [c.strip() for c in line.split(",")]
        if cols[0] == name:
            return int(cols[4], 0)
    raise KeyError(name)


def one(profile: str, build: Path, release: Path):
    fa = json.loads((build / "flasher_args.json").read_text())
    desc = json.loads((build / "project_description.json").read_text())
    out = release / profile
    out.mkdir(parents=True, exist_ok=True)
    images = []
    for offset, rel in sorted(fa["flash_files"].items(), key=lambda kv: int(kv[0], 16)):
        src = build / rel
        dst_name = Path(rel).name
        if dst_name == f"{desc['project_name']}.bin":
            dst_name = f"nh-sentinel-{profile}.bin"
        shutil.copyfile(src, out / dst_name)
        images.append({"offset": offset, "file": dst_name, "bytes": src.stat().st_size, "sha256": sha256(src)})
    app = next(i for i in images if i["file"].startswith("nh-sentinel-"))
    budget = partition_size(build, "factory")
    sdk = {}
    for line in (build / "sdkconfig").read_text().splitlines():
        if line.startswith(("CONFIG_NH_PROFILE_", "CONFIG_ZB_ENABLED", "CONFIG_OPENTHREAD_ENABLED",
                            "CONFIG_ESP_COEX_SW_COEXIST_ENABLE", "CONFIG_SPIRAM=", "CONFIG_NH_FW_VERSION")):
            k, _, v = line.partition("=")
            sdk[k] = v.strip('"')
    manifest = {
        "schema": "NH-RELEASE-C5-1",
        "profile": profile,
        "firmware_id": f"{sdk.get('CONFIG_NH_FW_VERSION', '?')}-mesh-{profile}",
        "target": desc.get("target"),
        "idf_version": desc.get("git_revision"),
        "chip": "esp32c5",
        "flash": {
            "mode": fa["flash_settings"]["flash_mode"],
            "freq": fa["flash_settings"]["flash_freq"],
            "size": fa["flash_settings"]["flash_size"],
            "extra_esptool_args": fa.get("extra_esptool_args", {}),
        },
        "images": images,
        "app_partition_bytes": budget,
        "app_bytes": app["bytes"],
        "app_partition_used_pct": round(100.0 * app["bytes"] / budget, 2),
        "config": sdk,
        "sdk": sdk_identity(),
        "source": source_digest(),
        "flashed": False,
        "hardware_qualified": False,
        "note": "Build artifact only. Follow README 'Before flashing' (full flash backup, chip/flash id) first.",
    }
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    with open(out / "SHA256SUMS", "w") as f:
        for i in images:
            f.write(f"{i['sha256']}  {i['file']}\n")
    print(f"{profile}: app {app['bytes']} / {budget} bytes ({manifest['app_partition_used_pct']}%) "
          f"sha256 {app['sha256'][:16]}…")


def index(release: Path):
    profiles = {}
    for d in sorted(p for p in release.iterdir() if p.is_dir()):
        m = d / "manifest.json"
        if m.exists():
            j = json.loads(m.read_text())
            profiles[d.name] = {"firmware_id": j["firmware_id"],
                                "app_sha256": next(i["sha256"] for i in j["images"] if i["file"].startswith("nh-sentinel-")),
                                "app_bytes": j["app_bytes"]}
    (release / "index.json").write_text(json.dumps({"schema": "NH-RELEASE-C5-INDEX-1", "profiles": profiles,
                                                    "sdk": sdk_identity(), "source": source_digest()},
                                                   indent=2) + "\n")
    print(f"index: {', '.join(profiles) or 'no profiles'}")


def verify_source(release: Path):
    want = source_digest()["sha256"]
    bad = []
    for m in sorted(release.glob("*/manifest.json")) + [release / "index.json"]:
        got = json.loads(m.read_text()).get("source", {}).get("sha256")
        if got != want:
            bad.append(f"{m}: {got} != {want}")
    if bad:
        sys.exit("release manifests are stale; rebuild with ./build.sh\n" + "\n".join(bad))
    print(f"release manifests match source digest {want[:16]}…")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--index":
        index(Path(sys.argv[2]))
    elif len(sys.argv) == 3 and sys.argv[1] == "--verify-source":
        verify_source(Path(sys.argv[2]))
    elif len(sys.argv) == 4:
        one(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]))
    else:
        sys.exit(__doc__)
