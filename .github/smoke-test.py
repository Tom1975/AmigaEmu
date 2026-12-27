"""Runs a packaged or installed AmigaEmu from another folder, without window, on a tiny ROM made here.

smoke-test.py <package> : a file of a release
  .zip, .tar.gz : extracted
  .deb          : installed with apt (sudo), then removed
  .snap         : installed with snap (sudo), then removed
  -setup.exe    : installed for the current user in a temporary folder, then uninstalled
"""
import pathlib, shutil, struct, subprocess, sys, tempfile, time

archive = pathlib.Path(sys.argv[1]).resolve()
# A snap has its own /tmp, and does not see the hidden folders of the user
work = pathlib.Path(tempfile.mkdtemp(prefix="amigaemu-", dir=pathlib.Path.home() if archive.suffix == ".snap" else None))
uninstall = None
if archive.suffix == ".deb":
    subprocess.run(["sudo", "apt-get", "install", "-y", archive], check=True)
    exe = pathlib.Path("/usr/bin/amigaemu")
    subprocess.run(["amigaemu-steam", "--help"], check=True)
    uninstall = ["sudo", "apt-get", "remove", "-y", "amigaemu"]
elif archive.suffix == ".snap":
    # --dangerous : not signed by the Snap Store. Still confined
    subprocess.run(["sudo", "snap", "install", "--dangerous", archive], check=True)
    exe = pathlib.Path("/snap/bin/amigaemu")
    uninstall = ["sudo", "snap", "remove", "--purge", "amigaemu"]
elif archive.suffix == ".exe":
    folder = work / "AmigaEmu"
    silent = ["/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART"]
    subprocess.run([archive, *silent, "/CURRENTUSER", f"/DIR={folder}"], check=True, timeout=120)
    exe = folder / "AmigaEmu.exe"
    assert (folder / "installed.txt").exists(), "configuration would be written in the program folder"
    uninstall = [folder / "unins000.exe", *silent]
else:
    shutil.unpack_archive(archive, work)
    exe = next(p for p in work.glob("*/AmigaEmu*") if p.suffix in ("", ".exe"))

# 256 KB : stack, start address, then COLOR00 = $0F0 and BRA.S *
code = struct.pack(">HHIH", 0x33FC, 0x00F0, 0xDFF180, 0x60FE)
rom = work / "test.rom"
rom.write_bytes((struct.pack(">II", 0x40000, 0xFC0008) + code).ljust(256 * 1024, b"\0"))

shot, wav = work / "shot.png", work / "sound.wav"
result = subprocess.run([exe, "--hide", "--rom", rom, "--frames", "20", "--screenshot", shot, "--wav", wav],
                        cwd=work, timeout=120)
assert result.returncode == 0, f"exit code {result.returncode}"
assert shot.read_bytes()[:8] == b"\x89PNG\r\n\x1a\n", "no screenshot"
assert wav.read_bytes()[:4] == b"RIFF", "no sound file"
print(f"{archive.name} : OK ({shot.stat().st_size} bytes screenshot, {wav.stat().st_size} bytes WAV)")
if uninstall:
    subprocess.run(uninstall, check=True, timeout=120)
    # The uninstaller of Windows goes on in another process
    deadline = time.monotonic() + 30
    while exe.exists() and time.monotonic() < deadline:
        time.sleep(0.5)
    assert not exe.exists(), "still there after the removal"
shutil.rmtree(work, ignore_errors=True)
