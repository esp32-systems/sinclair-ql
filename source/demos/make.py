# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      make.py
#       Purpose :   Make the demonstrations' microdrive image, build/demos.mdv.
#       Date :      26th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 make.py             The image
#       python3 make.py --assemble  hello.exe from hello.asm first : it needs asl and p2bin
#
#       hello.exe is in the repository, so that asl isn't needed. Its last 8 bytes are "XTcc" and the memory
#       it needs besides, which is how the emulator knows that it is a job.
#
import os,shutil,struct,subprocess,sys,tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"../scripts"))
import makemdv

FILES = ["boot","hello.bas","keyboard.bas","sound.bas","mode4.bas","mode8.bas","job.bas","hello.exe"]

if "--assemble" in sys.argv:
    with tempfile.TemporaryDirectory() as work:
        shutil.copy(os.path.join(HERE,"hello.asm"),work)
        subprocess.run(["asl","-q","-o","hello.p","hello.asm"],cwd = work,check = True)
        subprocess.run(["p2bin","hello.p","hello.bin"],cwd = work,check = True,stdout = subprocess.DEVNULL)
        with open(os.path.join(work,"hello.bin"),"rb") as f: code = f.read()
    with open(os.path.join(HERE,"hello.exe"),"wb") as f: f.write(code + b"XTcc" + struct.pack(">I",256))

image = makemdv.MDVImage(medium = "DEMOS")
for name in FILES: makemdv.PutFile(image,os.path.join(HERE,name),None)
os.makedirs(os.path.join(HERE,"../../build"),exist_ok = True)
with open(os.path.join(HERE,"../../build/demos.mdv"),"wb") as f: f.write(image.Bytes())
print("build/demos.mdv : {0} files".format(len(FILES)))
