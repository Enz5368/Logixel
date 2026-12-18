"""Local audio catalogue. Only the child process reads and decodes library files."""
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile
import unicodedata

GROUPS = {
    "Réactions et rires": {
        "FousRireMexique": "Fou rire mexicain", "Rire01": "Rire 01", "OOOOOOOOOH": "Oh !",
        "OUH": "Ouh !", "WOW": "Wow !", "ok": "OK"},
    "Jeux et Internet": {
        "GameOverGTA5": "Game Over · GTA V", "SautMario": "Saut de Mario", "IntroBrazzers": "Intro Brazzers"},
    "Musiques": {
        "MusiqueDivine": "Musique divine", "MusiqueDrame": "Musique dramatique",
        "MusiqueGangster": "Musique gangster", "MusiqueInquiétante": "Musique inquiétante",
        "TheorieComplot": "Théorie du complot"},
    "Bruitages et transitions": {
        "FlashBack": "Flashback", "Tir": "Coup de feu", "SNCF": "Jingle SNCF"},
    "Répliques et humour": {
        "JaiAutreChoseAFoutreQuallerRegarderBukkaké": "J’ai autre chose à faire",
        "JPrefEtreSherpasQueTeCotoyer": "Je préfère être sherpa",
        "MmSherpaVeuxPasDeToiRetouneNépal": "Retourne au Népal",
        "OhNonLArabeOufPasLà": "Oh non… Ouf, pas là"}
}
TAGS = {"tir":"gunshot explosion shot", "musiquedrame":"triste sad dramatic",
        "sautmario":"jump jeu vidéo", "rire01":"laugh", "fousriremexique":"laugh fou rire",
        "flashback":"retour souvenir", "sncf":"train gare", "theoriecomplot":"mystère suspense"}
EXTENSIONS = ".mp3 .wav .flac .aac .m4a .ogg .opus .aiff .aif .wma".split()


def analyze(path, ffmpeg):
    probe = Path(ffmpeg).with_name("ffprobe.exe")
    stream = json.loads(subprocess.check_output([probe, "-v","error","-select_streams","a:0",
        "-show_entries","stream=sample_rate,channels,codec_name","-of","json",path],
        stderr=subprocess.DEVNULL,timeout=30))["streams"][0]
    # Stream the decoded peaks into a bounded envelope, including for long recordings.
    cmd = [ffmpeg,"-nostdin","-v","error","-i",path,"-map","0:a:0","-ac","1","-ar","8000","-f","s16le","-"]
    peaks, stride, count, peak = [], 400, 0, 0
    with subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL) as process:
        while chunk := process.stdout.read(stride*2):
            samples = memoryview(chunk).cast("h")
            maximum = max(max(samples),-min(samples))
            peaks.append(maximum)
            peak = max(peak,maximum)
            count += len(samples)
            if len(peaks)>=4096:
                peaks=[max(peaks[i:i+2]) for i in range(0,len(peaks),2)]
                stride *= 2
        if process.wait() or not count:
            raise ValueError("Invalid audio")
    n = len(peaks)
    wave = [round(max(peaks[i*n//96:max(i*n//96+1,(i+1)*n//96)])/max(1,peak),3) for i in range(96)]
    return dict(stream, seconds=count/8000, wave=wave, peakDb=round(20*math.log10(max(1,peak)/32768),1))


def scan(ffmpeg, cache, *roots):
    db = Path(cache)
    try:
        old=json.loads(db.read_text(encoding="utf-8"))
    except (OSError,ValueError):
        old={}
    known={unicodedata.normalize("NFC",k).casefold():(g,v) for g,items in GROUPS.items() for k,v in items.items()}
    new,seen,items={},set(),[]
    for root in roots:
        if not root or not Path(root).is_dir():
            continue
        for path in sorted(Path(root).rglob("*")):
            if path.suffix.lower() not in EXTENSIONS or not path.is_file():
                continue
            stem=unicodedata.normalize("NFC",path.stem).casefold()
            group,name=known.get(stem,("Non classés",path.stem))
            row=dict(name=name,category=group,original=path.name,relative=str(path.relative_to(root)),
                     path=str(path.absolute()),tags=TAGS.get(stem,""),license=None,origin=root)
            try:
                with path.open("rb") as f:
                    key=hashlib.file_digest(f,"sha256").hexdigest()
                if key in seen:
                    continue
                metadata=old.get(key) or analyze(path,ffmpeg)
                new[key]=metadata
                seen.add(key)
                items.append(dict(row,**metadata,uid=key))
            except (OSError,ValueError,KeyError,IndexError,subprocess.SubprocessError):
                items.append(dict(row,invalid=True,uid=str(path)))
    print(json.dumps(items),flush=True)
    try:
        db.parent.mkdir(exist_ok=True,parents=True)
        with tempfile.NamedTemporaryFile("w",dir=db.parent,delete=False) as f:
            json.dump(new,f)
        os.replace(f.name,db)
    except OSError:
        pass
