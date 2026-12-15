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
            for page in document:
                try:
                    bitmap = page.render(scale=1920 / max(page.get_size()))
                    yield bitmap.to_pil().convert("RGB")
                    bitmap.close()
                finally:
                    page.close()
    else:
        pillow_heif.register_heif_opener()
        with Image.open(source) as image:
            yield ImageOps.exif_transpose(image).convert("RGB")


def convert(source, output, ffmpeg):
    with tempfile.TemporaryDirectory() as work:
        images = pages(source, Path(work))
        first = next(images)
        first.thumbnail((1920, 1920), Image.Resampling.LANCZOS)
        size = tuple(max(2, n - n % 2) for n in first.size)
        print(f"size={size[0]}x{size[1]}", flush=True)
        command = [ffmpeg, "-v", "error", "-f", "rawvideo", "-pixel_format", "rgb24",
                   "-video_size", f"{size[0]}x{size[1]}", "-framerate", "1/5", "-i", "-",
                   "-vf", "fps=30", "-c:v", "libopenh264", "-b:v", "8M", "-pix_fmt", "yuv420p", output]
        from itertools import chain
        with subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
            try:
                for image in chain([first], images):
                    canvas = ImageOps.pad(image, size, method=Image.Resampling.LANCZOS, color="white")
                    encoder.stdin.write(canvas.tobytes())
            finally:
                encoder.stdin.close()
                images.close()
            if encoder.wait():
                raise RuntimeError("Encodage des pages impossible.")


if __name__ == "__main__":
    convert(Path(sys.argv[1]), sys.argv[2], sys.argv[3])
