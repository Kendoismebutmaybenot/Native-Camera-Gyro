"""Build both Nexus distributables. No files outside the manifest are packed."""
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
from hashlib import sha256
import sys
root=Path(__file__).resolve().parent
build=Path(sys.argv[1]).resolve(); out=Path(sys.argv[2]).resolve();out.mkdir(parents=True,exist_ok=True)
base="Native Camera Gyro 1.2"
plug="red4ext/plugins/NativeCameraGyro/"
dll=build/"Release/NativeCameraGyro.dll"
def manifest_zip(path, entries):
    if not entries: raise RuntimeError("No package inputs")
    with ZipFile(path,'w') as z:
        for name,f in sorted(entries.items()):
            if ".." in Path(name).parts or name.startswith("/") or ":" in name: raise ValueError(name)
            info=ZipInfo(name,(2026,12,31,0,0,0));info.compress_type=ZIP_DEFLATED
            info.create_system=3;info.external_attr=0o100644<<16
            z.writestr(info,f.read_bytes())
    with ZipFile(path) as z:
        assert z.testzip() is None and len(z.namelist())==len(entries)
        for name,f in entries.items(): assert z.read(name)==f.read_bytes()
    print(path.name,path.stat().st_size,sha256(path.read_bytes()).hexdigest())
common=["README.md","CHANGELOG.md","THIRD-PARTY.md","licenses/GPL-3.0.txt","licenses/Gyro4All-COPYING.md","licenses/RED4ext-SDK-MIT.txt","licenses/RED4ext-SDK-third-party.txt","licenses/SDL3.txt"]
sdl=build/"Release/NativeCameraGyro.SDL3.dll"
assert sha256(sdl.read_bytes()).hexdigest()=="6cffcf8abea2d0368ac7685e1e9bdf02a4f8d02bc33f623801f5898de70c9aa1"
mod={plug+"NativeCameraGyro.dll":dll,plug+"NativeCameraGyro.SDL3.dll":sdl, **{plug+n:root/n for n in common}}
loader="bin/x64/plugins/cyber_engine_tweaks/mods/NativeCameraGyro/"
for n in ["GameUI.lua","init.lua","GameUI-LICENSE.txt"]: mod[loader+n]=root/"bridge/mod"/loader/n
menu="r6/scripts/NativeCameraGyro/Settings.reds"
mod[menu]=root/"bridge/mod"/menu
flick_script="r6/scripts/NativeCameraGyro/FlickInput.reds"
mod[flick_script]=root/"bridge/mod"/flick_script
manifest_zip(out/(base+".zip"),mod)
sources=set(common+["BUILD.md","CMakeLists.txt","build-rust.ps1","package.py","core/Cargo.toml","core/Cargo.lock","bridge/README.md","bridge/bridge.cpp","bridge/test_bridge.py","bridge/sdk-headers.txt"])
for glob in ["core/src/*.rs","camera/*.cpp","camera/*.hpp","plugin/*.cpp","plugin/*.hpp","tests/*.cpp","tests/*.reds"]:
    sources.update(p.relative_to(root).as_posix() for p in root.glob(glob))
sources.update("bridge/mod/"+n for n in mod if n.startswith(loader) or n in (menu,flick_script))
sources.update("bridge/RED4ext.SDK/"+n for n in (root/"bridge/sdk-headers.txt").read_text().splitlines() if n)
sources.update(["bridge/RED4ext.SDK/LICENSE.md","bridge/RED4ext.SDK/THIRD_PARTY_LICENSES.md"])
sources.update(p.relative_to(root).as_posix() for p in (root/"vendor/SDL3/include").rglob("*") if p.is_file())
sources.add("vendor/SDL3/SDL3-PIN.md")
manifest_zip(out/(base+" - Source.zip"),{n:root/n for n in sources})
