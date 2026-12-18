from pathlib import Path
import pefile, shutil,sys
out=Path(sys.argv[1])
bin=Path(sys.argv[2])
queue=[out/'Logixel.exe', *out.glob('*.dll'), *out.glob('plugins/**/*.dll'), *out.glob('qml/**/*.dll')]
seen=set()
while queue:
    f=queue.pop()
    if f in seen:continue
    seen.add(f)
    with pefile.PE(str(f),fast_load=True) as pe:
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_IMPORT']])
        for item in getattr(pe,'DIRECTORY_ENTRY_IMPORT',[]):
            lib=item.dll.decode()
            if (bin/lib).is_file() and not (out/lib).exists() and not (f.parent/lib).exists():
                print(lib)
                shutil.copy2(bin/lib,out/lib)
                queue.append(out/lib)
