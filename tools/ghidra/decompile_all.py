"""Decompiles the game's analysed code to one searchable text file (Ghidra, headless).

    python tools/ghidra/decompile_all.py [--program dbzp] [--first 0x100000 --last 0x2a0000]

Uses the project the analysis (tools/ghidra/analyze_game.py) made under work/ghidra/projects. Output: work/ghidra/decompiled-<program>.c
(git-ignored). Then search it like any text: a string, a constant, a function's name. Ghidra comes from work/tools (Ghidra 12 with
the Emotion Engine extension, as analyze_game.py uses it) and needs a Java 21 or newer.
"""
import argparse
import glob
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ghidra-home", type=Path, default=ROOT / "work" / "tools" / "ghidra_12.1.4_PUBLIC")
    parser.add_argument("--java-home", type=Path)
    parser.add_argument("--program", choices=["bt2", "dbzp"], default="bt2")
    parser.add_argument("--first", default="0")
    parser.add_argument("--last", default="ffffffff")
    args = parser.parse_args()
    java_home = args.java_home
    if not java_home:
        found = sorted(glob.glob(r"C:\Program Files\Java\jdk-2[1-9]*") + glob.glob(r"C:\Program Files\Eclipse Adoptium\jdk-2[1-9]*"))
        if not found:
            sys.exit("A Java 21 or newer is needed (--java-home).")
        java_home = Path(found[-1])
    folder = ROOT / "work" / "ghidra"
    project, name = ("BT2", "SLUS_214.41") if args.program == "bt2" else ("BT2_DBZP", "dbzp.elf")
    out = folder / f"decompiled-{args.program}.c"
    utility = args.ghidra_home / "Ghidra" / "Framework" / "Utility" / "lib" / "Utility.jar"
    command = [str(java_home / "bin" / "java.exe"), "-Xmx3G", "-Xshare:off", "--enable-native-access=ALL-UNNAMED",
               "-Djava.system.class.loader=ghidra.GhidraClassLoader", "-Dfile.encoding=UTF8", "-Duser.language=en", "-Duser.country=US",
               "-Dlog4j.skipJansi=true",
               *[f"-Dapplication.{n}dir={folder / c}" for n, c in (("settings", "settings"), ("cache", "cache"), ("temp", "temp"))],
               f"-Djava.io.tmpdir={folder / 'temp'}", "-cp", str(utility), "ghidra.Ghidra", "ghidra.app.util.headless.AnalyzeHeadless",
               str(folder / "projects"), project, "-process", name, "-noanalysis", "-scriptPath", str(ROOT / "tools" / "ghidra"),
               "-postScript", "ExportDecompiled.java", str(out), args.first.replace("0x", ""), args.last.replace("0x", ""),
               "-log", str(folder / "decompile.log"), "-scriptlog", str(folder / "decompile-script.log")]
    started = time.time()
    subprocess.run(command, cwd=ROOT, check=True)
    print(f"{out} written in {time.time() - started:.0f} s" if out.exists() else "No output: see work/ghidra/decompile.log")


if __name__ == "__main__":
    main()
