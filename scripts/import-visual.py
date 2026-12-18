"""Render still images and slide pages into a local editing source."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageOps
import pillow_heif
import pypdfium2 as pdfium


def pages(source, scratch):
    if source.suffix.lower() in {".ppt", ".pptx", ".pps", ".ppsx", ".odp"}:
        office = Path(os.environ["ProgramFiles"]) / "LibreOffice/program/soffice.com"
        if office.exists():
            subprocess.run([office, "-env:UserInstallation=" + (scratch / "profile").as_uri(),
                        "--headless", "--convert-to", "pdf", "--outdir", scratch, source],
                       check=True, timeout=180, stdout=subprocess.DEVNULL)
        else:
            import shutil
            import win32com.client
            local = scratch / source.name
            shutil.copyfile(source, local)
            app = win32com.client.DispatchEx("PowerPoint.Application")
            security = app.AutomationSecurity
            try:
                app.AutomationSecurity = 3  # msoAutomationSecurityForceDisable
                deck = app.Presentations.Open(str(local), ReadOnly=True, WithWindow=False)
                try:
                    deck.SaveAs(str(local.with_suffix(".pdf")), 32)  # ppSaveAsPDF
                finally:
                    deck.Close()
            finally:
                app.AutomationSecurity = security
        source = scratch / (source.stem + ".pdf")
    if source.suffix.lower() == ".pdf":
        with pdfium.PdfDocument(source) as document:
            print(f"pages={len(document)}", flush=True)
            for page in document:
                try:
                    bitmap = page.render(scale=1920 / max(page.get_size()))
                    yield bitmap.to_pil().convert("RGB")
                    bitmap.close()
                finally:
                    page.close()
    elif source.suffix.lower() in {".dng", ".cr2", ".cr3", ".nef", ".arw", ".raf", ".rw2"}:
        import rawpy
        with rawpy.imread(str(source)) as raw:
            yield Image.fromarray(raw.postprocess(use_camera_wb=True, half_size=False, output_bps=8))
    else:
        pillow_heif.register_heif_opener()
        with Image.open(source) as image:
            yield ImageOps.exif_transpose(image).convert("RGB")


def motion_part(source):
    """Locate a paired MOV or a JPEG motion payload with an ISO media header."""
    import mmap
    if source.suffix.lower() not in {".jpg", ".jpeg", ".heic", ".heif"}:
        return None
    companion = source.with_suffix(".mov")
    if companion.is_file():
        return companion, 0
    if source.suffix.lower() not in {".jpg", ".jpeg"}:
        return None
    with source.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
        if data[:2] != bytes.fromhex("ffd8"):
            return None
        marker = data.find(b"MotionPhoto_Data")
        if marker < 0 and not any(tag in data[:262144] for tag in
                                  (b"MotionPhoto", b"MicroVideo", b"video/mp4")):
            return None
        pos = max(4, marker)
        while (pos := data.find(b"ftyp", pos)) >= 0:
            length = int.from_bytes(data[pos-4:pos], "big")
            if 16 <= length <= 4096 and data[pos-4+length+4:pos-4+length+8] in (
                    b"free", b"wide", b"mdat", b"moov", b"skip", b"uuid", b"moof"):
                return source, pos-4
            pos += 4
    return None


def extract_motion(source, output, ffmpeg):
    import shutil
    part = motion_part(source)
    if not part:
        raise ValueError("Aucune composante animée disponible.")
    path, offset = part
    with tempfile.TemporaryDirectory() as work:
        if offset:
            embedded = Path(work) / "motion.mp4"
            with path.open("rb") as stream, embedded.open("wb") as target:
                stream.seek(offset)
                shutil.copyfileobj(stream, target)
            path = embedded
        subprocess.run([ffmpeg, "-nostdin", "-v", "error", "-i", path, "-map", "0:v:0",
                        "-map", "0:a:0?", "-c", "copy", output], check=True)


def convert(source, output, ffmpeg):
    with tempfile.TemporaryDirectory() as work:
        if motion_part(source):
            print('motion=1', flush=True)
        images = pages(source, Path(work))
        first = next(images)
        if source.suffix.lower() not in {".pdf", ".ppt", ".pptx", ".pps", ".ppsx", ".odp"}:
            print("pages=1", flush=True)

        def thumbnail(image, index):
            tile = image.copy()
            tile.thumbnail((180, 100), Image.Resampling.LANCZOS)
            tile.save(f"{output}.{index}.jpg")
            if index == 0:
                tile.convert("L").save(f"{output}.gray.jpg")
                print("thumbnail=ready", flush=True)

        thumbnail(first, 0)
        first.thumbnail((1920, 1920), Image.Resampling.LANCZOS)
        size = tuple(max(2, n - n % 2) for n in first.size)
        print(f"size={size[0]}x{size[1]}", flush=True)
        command = [ffmpeg, "-v", "error", "-progress", "pipe:1", "-f", "rawvideo", "-pixel_format", "rgb24",
                   "-video_size", f"{size[0]}x{size[1]}", "-framerate", "1/5", "-i", "-",
                   "-vf", "fps=30", "-c:v", "libopenh264", "-b:v", "8M", "-pix_fmt", "yuv420p", output]
        from itertools import chain
        with subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
            try:
                for index, image in enumerate(chain([first], images)):
                    if index:
                        thumbnail(image, index)
                    canvas = ImageOps.pad(image, size, method=Image.Resampling.LANCZOS, color="white")
                    encoder.stdin.write(canvas.tobytes())
            finally:
                encoder.stdin.close()
                images.close()
            if encoder.wait():
                raise RuntimeError("Encodage des pages impossible.")


def segmenter(model):
    import numpy as np
    import onnxruntime as ort
    options = ort.SessionOptions()
    options.intra_op_num_threads = 4
    session = ort.InferenceSession(model, options, providers=["CPUExecutionProvider"])
    def predict(image):
        sample = np.asarray(image.resize((320, 320), Image.Resampling.BILINEAR), dtype=np.float32)
        sample /= max(1.0, float(sample.max()))
        sample = (sample - np.array([.485,.456,.406], dtype=np.float32)) / np.array([.229,.224,.225], dtype=np.float32)
        mask = session.run(None, {session.get_inputs()[0].name:sample.transpose(2,0,1)[None]})[0].squeeze()
        mask = (mask-mask.min()) / max(1e-6,float(np.ptp(mask)))
        return Image.fromarray((mask*255).astype("uint8"))
    return predict


def masks(source, folder, ffmpeg, model, start, count, threshold="50", edge="50", smooth="10", stability="20"):
    from PIL import ImageFilter
    previous=None
    offset=(float(threshold)-50)*3
    grow=round((float(edge)-50)/10)
    radius=float(smooth)/22
    inertia=float(stability)*.0075
    predict = segmenter(model)
    cmd = [ffmpeg, "-nostdin", "-v", "error", "-ss", start, "-i", source,
           "-vf", "fps=30,scale=320:320", "-frames:v", count, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as decoder:
        total = 0
        while data := decoder.stdout.read(320*320*3):
            mask=predict(Image.frombytes("RGB", (320,320), data)).point(lambda p:p+offset)
            if grow:
                mask=mask.filter(ImageFilter.MaxFilter(1+2*grow) if grow>0 else ImageFilter.MinFilter(1-2*grow))
            if radius:
                mask=mask.filter(ImageFilter.GaussianBlur(radius))
            if previous is not None and inertia:
                mask=Image.blend(mask,previous,inertia)
            previous=mask
            mask.save(Path(folder) / f"{total}.png")
            total += 1
            if total%5==0 or total==int(count):
                print(f"{total}/{count}",flush=True)
        if decoder.wait() or not total:
            raise RuntimeError("Décodage impossible")


def cutout(source, output, ffmpeg, model, width, height):
    predict = segmenter(model)
    size = int(width), int(height)
    w, h = size
    read = [ffmpeg, "-nostdin", "-v", "error", "-i", source, "-map", "0:v:0",
            "-vf", f"fps=30,scale={w}:{h}", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
    write = [ffmpeg, "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgba", "-s", f"{w}x{h}",
             "-framerate", "30", "-i", "-", "-i", source, "-map", "0:v", "-map", "1:a:0?",
             "-c:v", "qtrle", "-pix_fmt", "argb", "-c:a", "aac", output]
    with subprocess.Popen(read, stdout=subprocess.PIPE) as decoder, subprocess.Popen(write, stdin=subprocess.PIPE) as encoder:
        try:
            while data := decoder.stdout.read(w*h*3):
                image = Image.frombytes("RGB", size, data)
                image.putalpha(predict(image).resize(size, Image.Resampling.BILINEAR))
                encoder.stdin.write(image.tobytes())
        finally:
            decoder.stdout.close()
            encoder.stdin.close()
        if decoder.wait() or encoder.wait():
            raise RuntimeError("Échec du détourage.")


def animate(source, output):
    import shutil
    import time
    import win32com.client
    with tempfile.TemporaryDirectory() as work:
        local = Path(work) / Path(source).name
        shutil.copyfile(source,local)
        app = win32com.client.DispatchEx("PowerPoint.Application")
        previous = app.AutomationSecurity
        try:
            app.AutomationSecurity = 3
            deck = app.Presentations.Open(str(local), ReadOnly=True, WithWindow=False)
            try:
                deck.CreateVideo(str(Path(output).resolve()), True, 5, 1080, 30, 85)
                deadline = time.monotonic()+3600
                while int(deck.CreateVideoStatus) in (0,1,2) and time.monotonic()<deadline:
                    time.sleep(.5)
                if int(deck.CreateVideoStatus)!=3:
                    raise RuntimeError("PowerPoint n’a pas terminé le rendu animé.")
            finally:
                deck.Close()
        finally:
            app.AutomationSecurity = previous


if __name__ == "__main__":
    if sys.argv[1] == "--track":
        from track_mask import track
        track(*sys.argv[2:])
    elif sys.argv[1] == "--sounds":
        from sound_catalog import scan
        scan(*sys.argv[2:])
    elif sys.argv[1] == "--motion":
        extract_motion(Path(sys.argv[2]), *sys.argv[3:])
    elif sys.argv[1] == "--masks":
        masks(*sys.argv[2:])
    elif sys.argv[1] == "--cutout":
        cutout(*sys.argv[2:])
    elif sys.argv[1] == "--animate":
        animate(*sys.argv[2:])
    else:
        convert(Path(sys.argv[1]), sys.argv[2], sys.argv[3])
