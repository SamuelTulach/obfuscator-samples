import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NAME = "obfuscator-samples"
PASSWORD = "currywurst"
LFS_POINTER = b"version https://git-lfs.github.com/spec/v1"


def git(*args):
    return subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, check=True).stdout.decode()


def find_7z():
    for name in ("7z", "7zz", r"C:\Program Files\7-Zip\7z.exe"):
        if path := shutil.which(name):
            return path
    sys.exit("7-Zip not found")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("out", type=Path, help="output folder")
    out = parser.parse_args().out.resolve()
    seven_zip = find_7z()

    if changes := git("status", "--porcelain").splitlines():
        print(f"warning: {len(changes)} uncommitted changes, the archive contains the working tree")

    names = git("ls-files", "--cached", "--others", "--exclude-standard", "-z").split("\0")
    # Deleted files are still in the index. Skip the output folder if it is in the repository.
    files = sorted(n for n in set(names)
                   if n and (ROOT / n).is_file() and not (ROOT / n).resolve().is_relative_to(out))
    for name in files:
        if (ROOT / name).open("rb").read(len(LFS_POINTER)) == LFS_POINTER:
            sys.exit(f"{name} is an LFS pointer, run 'git lfs pull' first")

    out.mkdir(parents=True, exist_ok=True)
    archive = out / f"{NAME}-{git('rev-parse', '--short', 'HEAD').strip()}.7z"
    for old in out.glob(f"{archive.name}*"):
        old.unlink()
    # The temp folder is in the output folder, so hard links usually work.
    with tempfile.TemporaryDirectory(dir=out) as temp:
        for name in files:
            target = Path(temp) / NAME / name
            target.parent.mkdir(parents=True, exist_ok=True)
            try:
                target.hardlink_to(ROOT / name)
            except OSError:
                shutil.copy2(ROOT / name, target)
        # The default -mx=9 block size is 1 GiB and each block uses one thread, so use 128 MiB blocks.
        command = [seven_zip, "a", "-t7z", "-mx=9", "-m0=LZMA2:d=256m:c=128m", "-mmt=on", "-v1g", f"-p{PASSWORD}",
                   "-mhe=on", "-bso0", "-bsp0", str(archive), NAME]
        if subprocess.run(command, cwd=temp).returncode:
            sys.exit("7-Zip failed")

    volumes = sorted(out.glob(f"{archive.name}.*"))
    # 7-Zip numbers the volumes also when there is only one.
    if len(volumes) == 1:
        volumes = [volumes[0].replace(archive)]
    for volume in volumes:
        print(f"{volume}  {volume.stat().st_size / 2**20:.0f} MiB")
