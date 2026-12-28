#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the QL in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

import os,re,time,makemdv
from control import *

NAME = "the QL"
GREETING = "QLCONTROL"
ROMS = "sinclair-ql"
HAS = "sound regs type screen menu"
FRAME_RATE = 50
PARTS = [("68000","the 68000, and the chips it uses"),("Video","making the picture"),("Others","the keyboard, typing and the serial port")]
REGISTERS = ["D0","D1","D2","D3","D4","D5","D6","D7","A0","A1","A2","A3","A4","A5","A6","A7","PC","SR","USP","SSP"]
REGISTER_ROW = [8,8,4]
FLAGS = ("SR","T-S--III---XNZVC")
ADDRESS_DIGITS = 6
DRIVES = { "mdv1":"0","mdv2":"1","mdv3":"2","mdv4":"3","win1":"4" }
TYPING = None

ALIASES.update({ "mount":"disk","drives":"disk","umount":"eject" }) # Old words for them

#
#       The drives, and the microdrive images on the storage.
#
def Where(link,drive):                                                          # What is in a drive, "" nothing
    return bytes.fromhex(link.Command("DRIVE",drive).strip()).decode("latin-1")

def SaveImage(link,storage,name,image):                                         # Written back. A drive using it reads it again
    storage.WriteAll(name,image.Bytes())
    for drive in range(len(DRIVES)):
        if Where(link,drive).lstrip("/") == name.lstrip("/"):
            link.Command("MOUNT",drive,Name(name))

def MDVCommand(link,storage,words):
    if not words:
        raise ControlError("usage : mdv ls|get|put|rm|new <image> ...")
    command,words = words[0].lower(),words[1:]
    if command == "new":
        Need(words,1,2,"mdv new <image> [medium]")
        medium = words[1] if len(words) > 1 else os.path.splitext(os.path.basename(words[0]))[0]
        SaveImage(link,storage,words[0],makemdv.MDVImage(medium = medium))
        return
    Need(words,1,3,"mdv {0} <image> ...".format(command))
    try:
        image = makemdv.MDVImage(storage.ReadAll(words[0]))
        if command == "ls":
            empty,good = image.Sectors()
            print("{0}  {1}/{2} sectors".format(image.Medium(),empty,good))
            for name,length,type,dataSpace in image.Files():
                print("{0:>8}  {1}{2}".format(length,name,"  (executable, data space {0})".format(dataSpace) if type == 1 else ""))
        elif command == "get":
            Need(words,2,3,"mdv get <image> <name> [local]")
            data = makemdv.GetData(image,words[1])
            local = words[2] if len(words) > 2 else words[1]
            open(local,"wb").write(data)
            print("{0} : {1} bytes".format(local,len(data)))
        elif command == "put":
            Need(words,2,3,"mdv put <image> <local> [name]")
            makemdv.PutFile(image,words[1],words[2] if len(words) > 2 else None)
            SaveImage(link,storage,words[0],image)
        elif command == "rm":
            Need(words,2,2,"mdv rm <image> <name>")
            image.Delete(words[1])
            SaveImage(link,storage,words[0],image)
        else:
            raise ControlError("Unknown mdv command {0}".format(command))
    except makemdv.MDVError as e:
        raise ControlError(str(e))

def ScreenText(reply):
    text = bytes.fromhex(reply.strip()).decode("latin-1").replace("`","\u00a3")
    return text.rstrip("\n").split("\n") if text else []

SPECIAL_KEYS = {
    "enter":0x0A,"return":0x0A,"tab":0x09,"esc":0x1B,"del":0x08,
    "f1":0x81,"f2":0x82,"f3":0x83,"f4":0x84,"f5":0x85,
    "up":0x86,"down":0x87,"left":0x88,"right":0x89,"break":0x8A
}
def TypeBytes(text):
    out = bytearray()
    for part in re.split(r"(\{[a-z0-9]+\})",text.replace("\\n","\n")):
        if part.startswith("{") and part.endswith("}") and part[1:-1].lower() in SPECIAL_KEYS:
            out.append(SPECIAL_KEYS[part[1:-1].lower()])
            continue
        for c in part:
            if c == "\n":
                out.append(0x0A)
            elif c == "\u00a3":                                                # £ is the QL's $60.
                out.append(0x60)
            elif " " <= c <= "~":
                out.append(ord(c))
            else:
                raise ControlError("Can't type {0!r}".format(c))
    return bytes(out)

def WaitReady(link,timeout = 60):                                               # Until all is typed, SuperBASIC waits for a line, and
    end = time.time() + timeout                                                 # the screen has stopped changing
    last = None
    while True:
        ready = link.Command("STATUS").split()[4:] == ["1"]                     # (It has fewer while it waits for its ROMs.)
        now = link.Command("SCREEN") if ready else None
        if ready and now == last:
            return
        last = now
        if time.time() > end:
            raise ControlError("SuperBASIC isn't ready : has F1 or F2 been pressed ?")
        time.sleep(0.2)

def InDrive(link,drive,name = None):
    if name is not None: link.Command("MOUNT",drive,*([] if TakenOut(name) else [ Name(name) ]),timeout = 60)
    return Where(link,drive)

def ScreenLines(link):
    return ScreenText(link.Command("SCREEN"))

@Command("beep","what BEEP was last given")
def Beep(link,storage,words,args):
    playing,data = link.Command("BEEP").split()
    p = bytes.fromhex(data)
    print("{0}, the last : pitch {1} to {2}, every {3}, for {4}, step {5}, wrap {6}, random {7}, fuzzy {8}".format(
        "Playing" if playing == "1" else "Silent",p[0],p[1],p[2] | p[3] << 8,p[4] | p[5] << 8,
        (p[6] >> 4) - (16 if p[6] > 0x7F else 0),p[6] & 15,p[7] >> 4,p[7] & 15))

@Command("mdv ls <image>\nmdv get <image> <name> [local]\nmdv put <image> <local> [name]\nmdv rm <image> <name>\nmdv new <image> [medium]",
    "list a microdrive image on the storage\ncopy a file from one (an executable gets its XTcc trailer)\ncopy a file to one (hello.bas is hello_bas)\ndelete a file in one\na new, empty, one","files",(2,MANY))
def MdvCommand(link,storage,words,args):
    MDVCommand(link,storage,words)

@Command("ready","wait until all is typed, and SuperBASIC waits for a line (F1 or F2 answered)")
def ReadyCommand(link,storage,words,args):
    WaitReady(link,args.timeout)
