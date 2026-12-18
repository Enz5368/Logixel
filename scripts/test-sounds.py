"""Run with the local venv and the path to ffmpeg.exe."""
import contextlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from unittest.mock import patch

from sound_catalog import scan

with tempfile.TemporaryDirectory(prefix="Sons é ") as folder:
    root = Path(folder)
    cache = str(root/"cache.json")
    def catalog():
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            scan(sys.argv[1],cache,folder)
        return json.loads(out.getvalue())

    assert catalog()==[]
    clips=root/"Dossier é"
    clips.mkdir()
    source=clips/"Tir.wav"
    subprocess.run([sys.argv[1],"-v","error","-f","lavfi","-i","sine=frequency=340:duration=1",source],check=True)
    shutil.copyfile(source,root/"duplicate.wav")
    rows=catalog()
    assert len(rows)==1 and rows[0]["seconds"]==1 and rows[0]["name"]=="Coup de feu"
    assert len(rows[0]["wave"])==96 and rows[0]["peakDb"]<0
    with patch("sound_catalog.analyze",side_effect=AssertionError):
        assert rows==catalog()
    (clips/"corrompu.mp3").write_bytes(b"not audio")
    rows=catalog()
    assert len(rows)==2 and sum(bool(r.get("invalid")) for r in rows)==1
    print("Catalogue, Unicode, doublons, cache et corruption OK")
