#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the QL emulator (on the board, or the runtime) from the PC.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       It talks to the control part (components/control) over the board's USB-C port, or the
#       runtime's TCP port (make run ARGS=-control). The board's log is off while it does.
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted, and so can the files in a
#       microdrive image there. The drives can be filled, text typed, and the screen read. The machine can be
#       reset, paused, run for some frames, its registers and memory read, and the display saved.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,re,socket,struct,sys,time,zlib
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import makemdv

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

DRIVES = 5                                                                      # MDV1_ to MDV4_, WIN1_
TYPING = 200                                                                    # Characters sent at once

class ControlError(Exception):
    pass

# *******************************************************************************************
#
#                               The link to the board or runtime
#
# *******************************************************************************************

class Link:
    def __init__(self,port,verbose = False):
        self.verbose = verbose
        self.buffer = b""
        if port.startswith("tcp:"):
            host,number = port[4:].rsplit(":",1)
            try:
                self.socket = socket.create_connection((host,int(number)),timeout = 5)
            except OSError as e:
                raise ControlError("Can't connect to {0} : is the runtime running with -control ? ({1})".format(port,e))
            self.socket.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            self.serial = None
        else:
            try:
                import serial
            except ImportError:
                raise ControlError("pyserial is needed for the board : pip install pyserial")
            try:
                self.serial = serial.Serial(port,115200,timeout = 0.1)
            except serial.SerialException as e:
                raise ControlError("Can't open {0} ({1})".format(port,e))
            self.socket = None
        self._Start()

    def _Send(self,data):
        if self.socket is not None:
            self.socket.sendall(data)
        else:
            self.serial.write(data)

    def _Receive(self):
        if self.socket is not None:
            self.socket.settimeout(0.1)
            try:
                data = self.socket.recv(65536)
                if data == b"":
                    raise ControlError("The connection was closed")
                return data
            except socket.timeout:
                return b""
        return self.serial.read(max(1,self.serial.in_waiting))

    def _ReadLine(self,timeout):
        end = time.time() + timeout
        while b"\n" not in self.buffer:
            if time.time() > end:
                raise ControlError("No reply")
            self.buffer += self._Receive()
        line,self.buffer = self.buffer.split(b"\n",1)
        return line.decode("latin-1").strip()

    #
    #       Start : HELLO, until it is answered, skipping any log text before it.
    #
    def _Start(self):
        for attempt in range(5):
            self._Send(b"\nHELLO\n")
            end = time.time() + 2
            while time.time() < end:
                try:
                    line = self._ReadLine(end - time.time())
                except ControlError:
                    break
                if line.startswith("OK QLCONTROL"):
                    time.sleep(0.05)                                            # Anything after it : discard.
                    self.buffer = b""
                    self._Receive()
                    return
        raise ControlError("The QL does not answer : is the emulator running ?")

    #
    #       Send a command, return the reply after OK (or raise its error).
    #
    def Command(self,*words,timeout = 10):
        text = " ".join(str(w) for w in words)
        if self.verbose:
            print(">",text[:100],file = sys.stderr)
        self._Send(text.encode("latin-1") + b"\n")
        reply = self._ReadLine(timeout)
        if self.verbose:
            print("<",reply[:100],file = sys.stderr)
        if reply.startswith("ERR"):
            raise ControlError("{0} : {1}".format(words[0],reply[4:]))
        if not reply.startswith("OK"):
            raise ControlError("{0} : strange reply {1}".format(words[0],reply[:40]))
        return reply[3:]

    def Close(self):
        try:
            self.Command("BYE",timeout = 2)
        except Exception:
            pass
        if self.socket is not None:
            self.socket.close()
        else:
            self.serial.close()

def Hex(data):
    return data.hex().upper() if len(data) > 0 else ""

def Name(name):
    return Hex(name.encode("latin-1"))

# *******************************************************************************************
#
#                                   Files on the storage
#
# *******************************************************************************************

class Storage:
    def __init__(self,link):
        self.link = link

    def List(self,directory = "/"):
        reply = self.link.Command("DIR",Name(directory) or "2F")
        entries = []
        for item in reply.split(",") if reply != "" else []:
            kind,size,name = item.split(":",2)
            name = bytes.fromhex(name).decode("latin-1")
            if name not in (".",".."):
                entries.append((name,kind == "D",int(size,16)))
        return sorted(entries,key = lambda e: (not e[1],e[0].lower()))

    def Read(self,name,offset,count):
        return bytes.fromhex(self.link.Command("READ",Name(name),"{0:X}".format(offset),"{0:X}".format(count)))

    def ReadAll(self,name,progress = None):
        data = b""
        while True:
            part = self.Read(name,len(data),CHUNK)
            data += part
            if progress:
                progress(len(data))
            if len(part) < CHUNK:
                return data

    def Write(self,name,offset,data):
        self.link.Command("WRITE",Name(name),"{0:X}".format(offset),Hex(data))

    def WriteAll(self,name,data,progress = None):
        self.link.Command("CREATE",Name(name))
        for offset in range(0,len(data),CHUNK):
            self.Write(name,offset,data[offset:offset+CHUNK])
            if progress:
                progress(offset + len(data[offset:offset+CHUNK]))

    def Delete(self,name):
        self.link.Command("DELETE",Name(name))

    def Rename(self,old,new):
        self.link.Command("RENAME",Name(old),Name(new))

    def MakeDirectory(self,name):
        self.link.Command("MKDIR",Name(name))

# *******************************************************************************************
#
#                                           Commands
#
# *******************************************************************************************

def Progress(name,total):
    if total < CHUNK * 4 or not sys.stderr.isatty():
        return None
    def show(done):
        print("\r{0} : {1}%".format(name,done * 100 // max(1,total)),end = "",file = sys.stderr)
        if done >= total:
            print(file = sys.stderr)
    return show

def Number(text):
    text = text.strip().lower()
    if text.startswith("$"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

def WaitFrames(link,timeout):                                                   # Until RUN's frames are done
    end = time.time() + timeout
    while int(link.Command("STATUS").split()[1],16) != 0:
        if time.time() > end:
            raise ControlError("The frames took too long")
        time.sleep(0.02)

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

#
#       Keys, by name, as their USB codes. SHIFT, CTRL, ALT and WIN are bits of a byte.
#
KEYS = { "return":0x28,"enter":0x28,"esc":0x29,"backspace":0x2A,"tab":0x2B,"space":0x2C,"-":0x2D,"=":0x2E,
         "[":0x2F,"]":0x30,"\\":0x31,";":0x33,"'":0x34,"`":0x35,",":0x36,".":0x37,"/":0x38,"caps":0x39,
         "print":0x46,"scroll":0x47,"pause":0x48,"insert":0x49,"home":0x4A,"pageup":0x4B,"delete":0x4C,
         "end":0x4D,"pagedown":0x4E,"right":0x4F,"left":0x50,"down":0x51,"up":0x52,"0":0x27 }
KEYS.update({ chr(97 + i):4 + i for i in range(26) })
KEYS.update({ chr(49 + i):0x1E + i for i in range(9) })
KEYS.update({ "f{0}".format(i + 1):0x3A + i for i in range(12) })
MODIFIERS = { "ctrl":0x01,"shift":0x02,"alt":0x04,"win":0x08,"rctrl":0x10,"rshift":0x20,"altgr":0x40 }

def PressKeys(link,text,seconds):                                               # Joined with +
    modifiers,codes = 0,[]
    for name in text.lower().split("+"):
        if name in MODIFIERS:
            modifiers |= MODIFIERS[name]
        elif name in KEYS:
            codes.append(KEYS[name])
        else:
            raise ControlError("No key {0} : {1}".format(name," ".join(list(MODIFIERS) + list(KEYS))))
    link.Command("KEYS","{0:X}".format(modifiers),*([Hex(bytes(codes))] if codes else []))
    time.sleep(seconds)
    link.Command("KEYS","0")

#
#       What is typed : keys that aren't characters are {f1} and so on.
#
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

def ScreenText(reply):
    text = bytes.fromhex(reply.strip()).decode("latin-1").replace("`","\u00a3")
    return text.rstrip("\n").split("\n") if text else []

#
#       The drives, and the microdrive images on the storage.
#
def Where(link,drive):                                                          # What is in a drive, "" nothing
    return bytes.fromhex(link.Command("DRIVE",drive).strip()).decode("latin-1")

def SaveImage(link,storage,name,image):                                         # Written back. A drive using it reads it again
    storage.WriteAll(name,image.Bytes())
    for drive in range(DRIVES):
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

#
#       The display, as rows of red, green and blue bytes, and saved as a PNG.
#
def Picture(link):
    rows = []
    for y in range(720):
        reply = link.Command("LINE","{0:X}".format(y))
        if reply == "=":
            rows.append(rows[-1])
        else:
            rows.append(b"".join(bytes.fromhex(reply[i+3:i+9]) * int(reply[i:i+3],16) for i in range(0,len(reply),9)))
    return rows

def SavePNG(name,rows):
    def Chunk(kind,data):
        return struct.pack(">I",len(data)) + kind + data + struct.pack(">I",zlib.crc32(kind + data))
    with open(name,"wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + Chunk(b"IHDR",struct.pack(">IIBBBBB",len(rows[0]) // 3,len(rows),8,2,0,0,0)))
        f.write(Chunk(b"IDAT",zlib.compress(b"".join(b"\0" + r for r in rows))) + Chunk(b"IEND",b""))


def Stats(link):                                                                # us, cycles, us busy, frames, drawn, memory
    return [int(v,16) for v in link.Command("STATS").split()]

def Tasks(link):                                                                # name : (core, us since the last time)
    reply = link.Command("TASKS")
    tasks = {}
    for item in reply.split(",") if reply != "" else []:
        name,core,us = item.split(":")
        tasks[name] = (int(core),int(us,16))
    return tasks

#
#       What the machine's time is spent on, from two PROFILEs a time apart.
#
PARTS = [("68000","the 68000, and the chips it uses"),("Video","making the picture"),("Others","the keyboard, typing and the serial port")]

def Profile(link):
    values = [int(v,16) for v in link.Command("PROFILE").split()]
    return values[0],values[1:]

def Measure(link,seconds,speed,cores):
    old = int(link.Command("SPEED"),16)
    paused = link.Command("STATUS").split()[0] == "1"
    link.Command("RESUME")
    link.Command("SPEED","{0:X}".format(speed))
    try:
        time.sleep(1)                                                           # (Settle.)
        a,p = Stats(link),Profile(link);Tasks(link)
        time.sleep(seconds)
        b,r = Stats(link),Profile(link);tasks = Tasks(link)
    finally:
        link.Command("SPEED","{0:X}".format(old))
        if paused:
            link.Command("PAUSE")
    us,cycles,busy,frames,drawn = [b[i] - a[i] for i in range(5)]
    print("{0} for {1:.1f} seconds".format("Flat out" if speed == 0 else "{0} times real speed".format(speed),us / 1e6))
    print("  Frames          : {0:.1f} a second, {1:.1f} of them drawn".format(
        frames * 1e6 / us,drawn * 1e6 / us))
    print("  68000           : {0:.3f}MHz".format(cycles / us))
    print("  The machine     : {0:.1f}% of core 0, and of the rest, control, USB and waiting".format(busy * 100 / us))
    print("  Memory free     : {0}K on the chip".format(b[5] // 1024))
    if not cores:
        return
    for (short,long),x,y in zip(PARTS,p[1],r[1]):
        print("      {0:<10} {1:6.1f}%   {2}".format(short,(y - x) * 100 / (us * r[0] / 1e6),long))
    if not tasks:
        print("(The PC has no tasks.)")
    for core in (0,1,-1):
        for n in sorted((n for n in tasks if tasks[n][0] == core and tasks[n][1] * 1000 > us),key = lambda n: -tasks[n][1]):
            if n != "main":
                print("  {0:<15} : {1:<14} {2:5.1f}%".format("Core {0}".format(core) if core >= 0 else "Either core",
                      "idle" if n.startswith("IDLE") else n,tasks[n][1] * 100 / us))

REGISTERS = ["D0","D1","D2","D3","D4","D5","D6","D7","A0","A1","A2","A3","A4","A5","A6","A7","PC","SR","USP","SSP"]

def Main():
    parser = argparse.ArgumentParser(description = "Control the QL emulator, on the board or in the runtime.",
        formatter_class = argparse.RawDescriptionHelpFormatter,
        epilog = """commands:
  ls [dir]                      list the storage (SD card)
  get <file> [local]            copy a file from the storage
  put <local> [file]            copy a file to the storage (a name ending / : into
                                that directory, so put *.mdv games/ copies them all)
  rm <file> ...                 delete files, or empty directories
  mv <old> <new>                rename a file
  mkdir <dir>                   make a directory

  mount <drive> <dir|image>     drive 1-4 is MDV1_-MDV4_ : a directory or a microdrive image
                                (.mdv) on the storage. 5 is WIN1_, a directory
  umount <drive>                empty a drive
  drives                        what is in each drive
  mdv ls <image>                list a microdrive image on the storage
  mdv get <image> <name> [local]   copy a file from one (an executable gets its XTcc trailer)
  mdv put <image> <local> [name]   copy a file to one (hello.bas is hello_bas)
  mdv rm <image> <name>         delete a file in one
  mdv new <image> [medium]      a new, empty, one
  roms [local dir]              put the ROMs in /roms/ql (from build/roms/ql)
  type <text>                   type text ; \\n is ENTER, and {f1}-{f5} {up} {down} {left}
                                {right} {esc} {tab} {del} {break} are keys
  ready                         wait until all is typed, and SuperBASIC waits for a line (F1 or F2 answered)
  screen                        the text on the screen (the ROM's font, CSIZE 0,0)
  reset                         reset the QL, clearing the memory
  pause / resume                stop and start it
  run <frames>                  run that many frames (50 a second), then pause
  status                        paused or not, and the frame count
  sound                         whether it is making one, and BEEP's parameters
  regs [reg=value ...]          show the 68008's registers, or change them (D0-D7 A0-A7 PC
                                SR USP SSP)
  peek <address> [count]        show memory, as the 68008 sees it
  poke <address> <byte> ...     change memory, as if the 68008 did
  key <keys> ...                press keys, one after another. Those joined with + go
                                together (ctrl+f12) ; print is the menu's, scroll the debugger's
  menu                          what the menu shows, if it is open
  shot [local]                  save the display, as a PNG file (default shot.png), or a .ppm
  speed [n]                     show or set the speed : 1-16 times, 0 flat out
  bench [seconds]               run flat out for a time (default 10) : its speed
  cores [seconds] [speed]       what each core, and each part of the machine, is doing
                                (default 10 seconds, real speed)

numbers are hex ($ or 0x may go before them, # for decimal).""")
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the runtime, at " + RUNTIME_PORT)
    parser.add_argument("-t","--timeout",type = float,default = 60,help = "seconds to wait for run's frames")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    if not args.command:
        parser.print_help()
        return 0
    port = args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT)
    link = Link(port,args.verbose)
    try:
        Run(link,Storage(link),args.command,args)
    finally:
        link.Close()
    return 0

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

def Run(link,storage,words,args):
    command,words = words[0].lower(),words[1:]
    if command == "ls":
        Need(words,0,1,"ls [dir]")
        for name,isDirectory,size in storage.List(words[0] if words else "/"):
            print("{0:>10}  {1}".format("<DIR>" if isDirectory else size,name + ("/" if isDirectory else "")))
    elif command == "get":
        Need(words,1,2,"get <file> [local]")
        local = words[1] if len(words) > 1 else os.path.basename(words[0])
        data = storage.ReadAll(words[0])
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "put":
        Need(words,1,999,"put <local> ... [file or dir/]")
        target = words[-1] if len(words) > 1 else ""
        files = words[:-1] if len(words) > 1 else words
        if len(files) > 1 and not target.endswith("/"):
            raise ControlError("usage : put <local> ... <dir/> (several files go into a directory)")
        for local in files:
            data = open(local,"rb").read()
            name = target + os.path.basename(local) if target == "" or target.endswith("/") else target
            storage.WriteAll(name,data,Progress(name,len(data)))
            print("{0} : {1} bytes".format(name,len(data)))
    elif command == "rm":
        Need(words,1,999,"rm <file> ...")
        for name in words:
            storage.Delete(name)
    elif command == "mv":
        Need(words,2,2,"mv <old> <new>")
        storage.Rename(words[0],words[1])
    elif command == "mkdir":
        Need(words,1,1,"mkdir <dir>")
        storage.MakeDirectory(words[0])
    elif command == "mdv":
        MDVCommand(link,storage,words)
    elif command in ("mount","umount"):
        count = 1 if command == "umount" else 2
        Need(words,count,count,"umount <drive>" if command == "umount" else "mount <drive> <dir|image>")
        if words[0] not in [str(d + 1) for d in range(DRIVES)]:
            raise ControlError("Drives are 1-{0}".format(DRIVES))
        link.Command("MOUNT",int(words[0]) - 1,*([Name(words[1])] if command == "mount" else []))
    elif command == "drives":
        for drive in range(DRIVES):
            print("{0}_ : {1}".format("WIN1" if drive == 4 else "MDV%d" % (drive + 1),Where(link,drive) or "-"))
    elif command == "screen":
        print("\n".join(ScreenText(link.Command("SCREEN"))))
    elif command == "ready":
        WaitReady(link,args.timeout)
    elif command == "roms":
        Need(words,0,1,"roms [local dir]")
        source = words[0] if words else os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/ql")
        if not os.path.isdir(source) or not os.listdir(source): raise ControlError("There are none in {0} : see documents/roms.md".format(source))
        for name in ("/roms","/roms/ql"):
            if (name.split("/")[-1],True) not in [ (n,d) for n,d,_ in storage.List(name.rsplit("/",1)[0] or "/") ]: storage.MakeDirectory(name)
        for name in sorted(os.listdir(source)):
            data = open(os.path.join(source,name),"rb").read()
            storage.WriteAll("/roms/ql/" + name,data,Progress(name,len(data)))
            print("/roms/ql/{0} : {1} bytes".format(name,len(data)))
    elif command == "type":
        Need(words,1,999,"type <text>")
        data = TypeBytes(" ".join(words))
        for i in range(0,len(data),TYPING):
            link.Command("TYPE",Hex(data[i:i+TYPING]))
            end = time.time() + args.timeout
            while int(link.Command("TYPE"),16) != 0:
                if time.time() > end: raise ControlError("Nothing is taking what is typed")
                time.sleep(0.05)
    elif command == "reset":
        Need(words,0,0,"reset")
        link.Command("RESET")
    elif command == "pause":
        link.Command("PAUSE")
    elif command == "resume":
        link.Command("RESUME")
    elif command == "run":
        Need(words,1,1,"run <frames>")
        link.Command("RUN","{0:X}".format(Number(words[0])))
        WaitFrames(link,args.timeout)
    elif command == "status":
        paused,left,frame = link.Command("STATUS").split()[:3]
        print("{0}, frame {1}{2}".format("paused" if paused == "1" else "running",int(frame,16),
                                         ", {0} to run".format(int(left,16)) if int(left,16) else ""))
    elif command == "sound":
        Need(words,0,0,"sound")
        playing,data = link.Command("BEEP").split()
        p = bytes.fromhex(data)
        print("{0}, the last : pitch {1} to {2}, every {3}, for {4}, step {5}, wrap {6}, random {7}, fuzzy {8}".format(
            "Playing" if playing == "1" else "Silent",p[0],p[1],p[2] | p[3] << 8,p[4] | p[5] << 8,
            (p[6] >> 4) - (16 if p[6] > 0x7F else 0),p[6] & 15,p[7] >> 4,p[7] & 15))
    elif command == "regs":
        for setting in words:
            if "=" not in setting:
                raise ControlError("usage : regs [reg=value ...]")
            reg,value = setting.split("=",1)
            if reg.upper() not in REGISTERS:
                raise ControlError("No register {0}".format(reg))
            link.Command("SETREG",reg.upper(),"{0:X}".format(Number(value)))
        values = link.Command("REGS").split()
        for row in range(0,16,4):
            print("  ".join("{0}={1}".format(REGISTERS[i],values[i]) for i in range(row,row + 4)))
        sr = int(values[17],16)
        flags = "".join(f if sr & b else "-" for f,b in zip("TSXNZVC",[0x8000,0x2000,16,8,4,2,1]))
        print("PC={0}  SR={1} {2} I{3}  USP={4}  SSP={5}".format(values[16],values[17],flags,(sr >> 8) & 7,values[18],values[19]))
    elif command == "peek":
        Need(words,1,2,"peek <address> [count]")
        address = Number(words[0])
        count = Number(words[1]) if len(words) > 1 else 0x40
        data = b""
        while len(data) < count:
            n = min(CHUNK,count - len(data))
            data += bytes.fromhex(link.Command("PEEK","{0:X}".format(address + len(data)),"{0:X}".format(n)))
        for i in range(0,len(data),16):
            row = data[i:i+16]
            text = "".join(chr(b) if 0x20 <= b < 0x7F else "." for b in row)
            print("{0:06X}  {1:<48} {2}".format((address + i) & 0xFFFFF," ".join("{0:02X}".format(b) for b in row),text))
    elif command == "poke":
        Need(words,2,999,"poke <address> <byte> ...")
        data = bytes(Number(w) & 0xFF for w in words[1:])
        link.Command("POKE","{0:X}".format(Number(words[0])),Hex(data))
    elif command == "speed":
        Need(words,0,1,"speed [n]")
        reply = link.Command("SPEED",*(["{0:X}".format(int(words[0]))] if words else []))
        n = int(reply,16)
        print("flat out" if n == 0 else "{0} times".format(n))
    elif command == "bench":
        Need(words,0,1,"bench [seconds]")
        Measure(link,float(words[0]) if words else 10,0,False)
    elif command == "cores":
        Need(words,0,2,"cores [seconds] [speed]")
        Measure(link,float(words[0]) if words else 10,int(words[1]) if len(words) > 1 else 1,True)
    elif command == "key":
        Need(words,1,999,"key <keys> ...")
        for keys in words:
            PressKeys(link,keys,0.08)
            time.sleep(0.04)
    elif command == "menu":
        Need(words,0,0,"menu")
        reply = link.Command("MENU").split()
        text = bytes.fromhex(reply[1]).decode("latin-1") if reply else ""
        for row in range(0,len(text),40):
            print((">" if row // 40 == int(reply[0],16) else " ") + text[row:row+40].rstrip())
        if not reply:
            print("It is shut")
    elif command == "shot":
        Need(words,0,1,"shot [local]")
        local = words[0] if words else "shot.png"
        rows = Picture(link)
        if local.lower().endswith(".ppm"):
            open(local,"wb").write(b"P6\n1280 720\n255\n" + b"".join(rows))
        else:
            SavePNG(local,rows)
        print(local)
    else:
        raise ControlError("Unknown command {0} (-h for the commands)".format(command))

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except ControlError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
    except (FileNotFoundError,PermissionError) as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
