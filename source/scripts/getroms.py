# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Gets the QL's ROMs : Minerva from the internet, the others from your files.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py [directory or .zip] [...]
#
#       Minerva is free (GPL v2), so it is downloaded, from sQLux's repository, if it isn't in what is given.
#       Sinclair's JS and Toolkit II are only looked for in what you have, and in zip files, by their
#       SHA-256. They are put in build/roms/sinclair-ql with their right names, where the PC's emulator looks as well
#       as in /systems/roms/sinclair-ql on its storage. "control.py roms" sends them from there to the SD card. See
#       documents/roms.md.
#
import hashlib,os,sys,urllib.request,zipfile

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/sinclair-ql")
ROMS = {                                                                        # Bytes, and SHA-256
    "minerva.rom":(49152,"bc954b7b5fb12b1ed98cc54d8cf13f425d97b79997e9bc967a8715f1ccbf5555"),
    "js.rom":(49152,"fc6a683e44570d7e4a144580729e25ff4b3bd293a9eff5313cfdae11520d5efc"),
    "toolkit2.rom":(16384,"fb22941922147d0d0d2adb686a9afb74adbce9b63a21cb98f3eddc5e971940f4"),
}
MINERVA = "https://raw.githubusercontent.com/SinclairQL/sQLux/master/roms/Minerva_1.98a1.bin"

def Files(source):                                                              # (where, size, a function to read it) of each
    if os.path.isfile(source): paths = [source]
    else: paths = [os.path.join(base,name) for base,_,names in os.walk(source) for name in sorted(names)]
    for path in paths:
        if path.lower().endswith(".zip") and zipfile.is_zipfile(path):
            with zipfile.ZipFile(path) as z:
                for info in z.infolist(): yield path + " : " + info.filename,info.file_size,lambda: z.read(info)
        else: yield path,os.path.getsize(path),lambda: open(path,"rb").read()

def Main(sources):
    wanted = { (size,sha):name for name,(size,sha) in ROMS.items() }
    sizes = { size for size,_ in ROMS.values() }
    found = set()
    def Keep(data,where):
        name = wanted.get((len(data),hashlib.sha256(data).hexdigest()))
        if name is None or name in found: return
        os.makedirs(TARGET,exist_ok = True)
        with open(os.path.join(TARGET,name),"wb") as f: f.write(data)
        found.add(name);print("{0} : {1}".format(name,where))
    for source in sources + ([TARGET] if os.path.isdir(TARGET) else []):
        for where,size,read in Files(source):
            if size in sizes: Keep(read(),where)
    if "minerva.rom" not in found:
        try: Keep(urllib.request.urlopen(MINERVA,timeout = 30).read(),MINERVA)
        except OSError as e: print("Minerva can't be downloaded : {0}".format(e))
    missing = [name for name in ROMS if name not in found]
    if missing: print("Not found : " + ", ".join(missing))
    if "minerva.rom" not in found and "js.rom" not in found: sys.exit("The QL needs Minerva or JS")
    print("{0} ROMs, in {1}".format(len(found),os.path.normpath(TARGET)))

if __name__ == "__main__": Main(sys.argv[1:])
