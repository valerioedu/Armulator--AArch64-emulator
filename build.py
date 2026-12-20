import sys
import shutil
import subprocess
from pathlib import Path

def main():
    build_dir = Path("build")
    if build_dir.exists():
        shutil.rmtree(build_dir)

    executable = Path("armulator")
    if executable.exists():
        if executable.is_dir():
            shutil.rmtree(executable)
        else:
            executable.unlink()

    build_dir.mkdir()
    args = ["cmake", ".."]
    if shutil.which("g++-16") is not None:
        args.append("-DCMAKE_CXX_COMPILER=g++-16")

    if "--log" in sys.argv[1:]:
        args.append("-DLOGGING=ON")

    if "--benchmark" in sys.argv[1:]:
        args.append("-DBENCHMARK=ON")

    subprocess.run(args, cwd=build_dir, text=True, check=True)
    subprocess.run(["cmake", "--build", "."], cwd=build_dir, text=True, check=True)

    built_executable = build_dir / "armulator"
    if built_executable.exists():
        shutil.copy2(built_executable, executable)

if __name__ == "__main__":
    try:
        main()
        if "--run" in sys.argv[1:]:
            run_idx = sys.argv.index("--run")
            subprocess.run(["./armulator", *sys.argv[run_idx + 1:]])
        elif "--test" in sys.argv[1:]:
            subprocess.run(["./armulator", "build/test.bin"], check=False)
    except Exception as e:
        print(f"An error occurred: {e}")