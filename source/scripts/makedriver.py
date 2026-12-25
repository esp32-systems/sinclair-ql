# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      makedriver.py
#       Purpose :   Assemble the driver ROM, and make ql_driverrom.c from it.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 makedriver.py           (or "make driver" in source/ql)
#
#       It needs Alfred Arnold's AS (asl and p2bin) on the path. What it makes is in the repository, so it
#       is only needed when components/ql/rom/driver.asm changes.
#
import os,shutil,subprocess,sys,tempfile

QL = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../components/ql")
BOX = "// " + "*" * 91 + "\n"

if shutil.which("asl") is None: sys.exit("Alfred Arnold's AS (asl) is needed, on the path")
with tempfile.TemporaryDirectory() as work:
    shutil.copy(os.path.join(QL,"rom/driver.asm"),work)
    subprocess.run(["asl","-q","-L","-olist","driver.lst","-o","driver.p","driver.asm"],cwd = work,check = True)
    subprocess.run(["p2bin","driver.p","driver.bin"],cwd = work,check = True,stdout = subprocess.DEVNULL)
    data = open(os.path.join(work,"driver.bin"),"rb").read()
text = BOX + BOX + "//\n"
for name,value in (("Name","ql_driverrom.c"),("Purpose","The driver ROM, made from rom/driver.asm by scripts/makedriver.py : don't edit it."),
                   ("Date","25th December 2026"),("Author","Paul Robson (paul@robsons.org.uk) and claude.ai")):
    text += "//      {0:<12}{1}\n".format(name + " :",value)
text += "//\n" + BOX + BOX + '\n#include "ql_module_local.h"\n\nconst uint8_t qlDriverRom[] = {\n'
for i in range(0,len(data),16): text += "    " + ",".join("0x{0:02X}".format(b) for b in data[i:i+16]) + ",\n"
text += "};\n\nconst uint32_t qlDriverRomSize = sizeof(qlDriverRom);\n"
with open(os.path.join(QL,"src/ql_driverrom.c"),"w") as f: f.write(text)
print("{0} bytes".format(len(data)))
