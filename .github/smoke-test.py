"""Runs a packaged AmigaEmu from another folder, without window, on a tiny ROM made here.

smoke-test.py <archive> : the .zip or .tar.gz of a release
"""
import pathlib, shutil, struct, subprocess, sys, tempfile

archive = pathlib.Path(sys.argv[1]).resolve()
work = pathlib.Path(tempfile.mkdtemp())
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
shutil.rmtree(work, ignore_errors=True)
