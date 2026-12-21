from pathlib import Path
import os

dir = "."
wildcards = ["*.c", "*.h", "*.rc", "Makefile", "md.py"]

root = Path(dir)
matches: list[str] = []
for pattern in wildcards:
    for path in root.rglob(pattern):
        if path.is_file():
            matches.append(str(path))

fout = open("project.md", "w")
for file in matches:
	fin = open(file, "r")
	content = fin.read()
	ext = os.path.splitext(file)[1].lstrip(".")
	fout.write(f"# {file}\n")
	fout.write(f"```{ext}\n")
	fout.write(f"{content}")
	fout.write(f"```\n")
	fin.close()
fout.close()
