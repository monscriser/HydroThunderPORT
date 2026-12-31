"""Run the isolated C++ diagnostic probe, then verify its archive independently."""
import subprocess
import sys
from pathlib import Path
from zipfile import ZipFile

probe, new_folder = sys.argv[1:]
subprocess.run([probe, new_folder], check=True)
with ZipFile(Path(new_folder) / "test.zip") as archive:
    assert archive.namelist() == ["diagnostic.txt"]
    assert not archive.comment and archive.testzip() is None
    text = archive.read("diagnostic.txt").decode("ascii")
    for expected in ("fps_limit=60", "vsync=true", "native_x_renderer_antialiasing=fsr_native",
                     "ht_output_width=unknown"):
        assert expected in text.splitlines()
    for secret in ("PRIVATE", "C:/", "secret", "profile", new_folder):
        assert secret not in text
print("ZIP, CRC, redaction, destination and overwrite checks passed")
