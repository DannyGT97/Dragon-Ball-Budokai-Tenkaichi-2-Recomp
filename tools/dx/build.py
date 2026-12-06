"""Builds the three programs (Release) and copies them next to this checkout's data folder, where the game is run.

    python tools/dx/build.py

The build goes on in build/probe (configured as in docs/guides/BUILDING.md, plus the DX notes in README-DX.md); the programs
are then copied to the project folder, replacing the ones there. While the game runs Windows cannot replace its programs: they
are then left in the `next` folder, with `next\\update.bat`, which copies them over once the game is closed (double-click it).
"""
import glob
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ("bt2-entry-probe.exe", "bt2-game.exe", "bt2-launcher.exe")

UPDATE_BAT = [
    "@echo off",
    "rem Run this with the game closed: it replaces the programs next to the data folder with these.",
    'tasklist | find /i "bt2-" >nul && (echo The game is running: close it first. & pause & exit /b 1)',
] + [f'copy /y "%~dp0{name}" "%~dp0..\\" >nul' for name in PROGRAMS] + [
    "echo Done: the new programs are in place.",
    "pause",
]


def main():
    # Visual Studio's own CMake (a generator for the installed Visual Studio), when there is one.
    for found in glob.glob(r"C:\Program Files\Microsoft Visual Studio\*\*\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"):
        os.environ["PATH"] = found + os.pathsep + os.environ["PATH"]
    running = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
    game_running = any(name.lower() in running for name in PROGRAMS)
    subprocess.run([sys.executable, str(ROOT / "tools/build/msvc.py"), "cmake", "--build", str(ROOT / "build/probe"), "--config", "Release",
                    "--target", "bt2-entry-probe", "bt2-game", "bt2-launcher"], cwd=ROOT, check=True)
    if not game_running:
        for name in PROGRAMS:
            shutil.copy2(ROOT / "build/probe/Release" / name, ROOT / name)
        print("Built and copied to", ROOT)
        return
    # The game runs: its programs cannot be replaced. The new ones wait in `next`, with the script that puts them in place.
    waiting = ROOT / "next"
    waiting.mkdir(exist_ok=True)
    for name in PROGRAMS:
        shutil.copy2(ROOT / "build/probe/Release" / name, waiting / name)
    (waiting / "update.bat").write_text("\r\n".join(UPDATE_BAT) + "\r\n", encoding="ascii")
    print("The game is running: the new programs wait in", waiting, "- close the game and double-click next\\update.bat")


if __name__ == "__main__":
    main()
