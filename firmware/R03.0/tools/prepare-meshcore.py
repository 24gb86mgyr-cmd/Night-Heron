#!/usr/bin/env python3
"""Prepare exact upstream core without running upstream build scripts."""
from pathlib import Path
import json, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
dest=root/"lib"/"NHMeshCore"
rev="0ec908371c9e3e6c9244edff323990cfcf794a88"
core="MeshCore.h Mesh.h Mesh.cpp Dispatcher.h Dispatcher.cpp Identity.h Identity.cpp Packet.h Packet.cpp Utils.h Utils.cpp".split()
helpers="BaseChatMesh.h BaseChatMesh.cpp AdvertDataHelpers.h AdvertDataHelpers.cpp TxtDataHelpers.h TxtDataHelpers.cpp UTF8Helpers.h SimpleMeshTables.h ArduinoHelpers.h ContactInfo.h ChannelDetails.h".split()
with tempfile.TemporaryDirectory() as t:
    repo=Path(t)/"upstream"
    subprocess.run(["git","init","-q",str(repo)],check=True)
    subprocess.run(["git","-C",str(repo),"fetch","--depth","1","https://github.com/meshcore-dev/MeshCore.git",rev],check=True)
    subprocess.run(["git","-C",str(repo),"checkout","--detach","FETCH_HEAD"],check=True)
    if subprocess.check_output(["git","-C",str(repo),"rev-parse","HEAD"],text=True).strip()!=rev: raise RuntimeError("wrong upstream revision")
    if dest.exists():
        if not (dest/".nh-generated").is_file(): raise RuntimeError("refusing to replace non-generated directory")
        shutil.rmtree(dest)
    (dest/"src"/"helpers").mkdir(parents=True)
    (dest/".nh-generated").write_text(rev+"\n")
    for f in core: shutil.copy2(repo/"src"/f,dest/"src"/f)
    for f in helpers: shutil.copy2(repo/"src"/"helpers"/f,dest/"src"/"helpers"/f)
    for f in (repo/"lib"/"ed25519").iterdir():
        if f.suffix in (".c",".h") and f.name!="seed.c": shutil.copy2(f,dest/"src"/f.name)
    shutil.copy2(repo/"license.txt",dest/"MESHCORE-LICENSE.txt")
    shutil.copy2(repo/"lib"/"ed25519"/"license.txt",dest/"ED25519-LICENSE.txt")
    # Keep the bundled Ed25519 helper symbols private to this PlatformIO library.
    # LibSSH exports identically named functions with different signatures.
    flags=["-D"+s+"=nh_mesh_"+s for s in ("sha512","sha512_init","sha512_update","sha512_final")]
    (dest/"library.json").write_text(json.dumps({"name":"NHMeshCore","version":"1.0.0","frameworks":["arduino"],"platforms":["espressif32"],"build":{"flags":flags},"dependencies":{"rweather/Crypto":"0.4.0"}}))
print("Prepared pinned MeshCore",rev)
