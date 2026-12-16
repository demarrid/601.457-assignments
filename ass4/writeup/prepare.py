from pathlib import Path
from shutil import copyfile
from subprocess import run
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

source = Path(__file__).resolve().parent
assignment = source.parent
submission = assignment / "submission"
files = ["geometry.todo.cpp", "geometry.todo.inl", "interpolation.todo.inl"]

with TemporaryDirectory() as build:
    run(["pdflatex", "-halt-on-error", "-interaction=nonstopmode",
         f"-output-directory={build}", "writeup.tex"], cwd=source, check=True)
    submission.mkdir(exist_ok=True)
    copyfile(Path(build) / "writeup.pdf", submission / "writeup.pdf")

for name in files:
    copyfile(assignment / "Util" / name, submission / name)

with ZipFile(assignment / "submission.zip", "w", ZIP_DEFLATED) as archive:
    for name in ["writeup.pdf", *files]:
        archive.write(submission / name, name)
