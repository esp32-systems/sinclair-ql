#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the QL emulator (on the board, or the runtime) from the PC.
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       It talks to the control part (components/control) over the board's USB-C port, or the
#       runtime's TCP port (make run ARGS=-control). The board's log is off while it does.
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted, the
#       display saved, text typed, the screen read as text, the CPU's registers and memory
#       looked at and changed, and the QL reset, paused and resumed. The drives come with
#       step 7 and 8 of the plan.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,re,socket,sys,time
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import makemdv

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
DRIVES = 4                                                                      # MDV1_ to MDV4_
CHUNK = 4096                                                                    # Bytes a command carries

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

    def Exists(self,name):
        directory,_,leaf = name.rstrip("/").rpartition("/")
        return any(e[0] == leaf for e in self.List(directory or "/"))

# *******************************************************************************************
#
#                                   Typing and the screen
#
# *******************************************************************************************

SPECIAL_KEYS = {
    "enter":0x0A,"return":0x0A,"tab":0x09,"esc":0x1B,"del":0x08,
    "f1":0x81,"f2":0x82,"f3":0x83,"f4":0x84,"f5":0x85,
    "up":0x86,"down":0x87,"left":0x88,"right":0x89,"break":0x8A
}

#
#       Keys of the keyboard itself, by USB code : the emulator's own, and its menus'.
#
KEYBOARD_KEYS = {
    "enter":0x28,"esc":0x29,"tab":0x2B,"space":0x2C,"pageup":0x4B,"delete":0x4C,"pagedown":0x4E,
    "right":0x4F,"left":0x50,"down":0x51,"up":0x52
}
KEYBOARD_KEYS.update({"f{0}".format(n):0x39 + n for n in range(1,13)})
KEYBOARD_KEYS.update({chr(ord("a") + n):0x04 + n for n in range(26)})
KEYBOARD_KEYS.update({"1234567890"[n]:0x1E + n for n in range(10)})

KEY_TIME = 0.12                                                                 # A press is 60ms, then up as long.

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

class Controller:
    def __init__(self,link):
        self.link = link
        self.storage = Storage(link)

    def Where(self,drive):                                                      # What is in a drive, "" nothing
        return bytes.fromhex(self.link.Command("DRIVE",drive).strip()).decode("latin-1")

    def Image(self,name):                                                       # An MDV image on the storage
        try:
            return makemdv.MDVImage(self.storage.ReadAll(name))
        except makemdv.MDVError as e:
            raise ControlError("{0} : {1}".format(name,e))

    def SaveImage(self,name,image):                                             # Written back ; a drive using it
        self.storage.WriteAll(name,image.Bytes())                               # reads it again.
        for drive in range(DRIVES):
            if self.Where(drive).lstrip("/") == name.lstrip("/"):
                self.link.Command("MOUNT",drive,Name(name))

    def Status(self):                                                           # paused, typing, ready
        return [w == "1" for w in self.link.Command("STATUS").split()]

    def Type(self,text,wait = False,timeout = 30):
        data = TypeBytes(text)
        for start in range(0,len(data),512):
            end = time.time() + timeout
            while True:                                                         # Room for it : waits for the last.
                try:
                    self.link.Command("TYPE",Hex(data[start:start+512]))
                    break
                except ControlError:
                    if time.time() > end:
                        raise
                    time.sleep(0.05)
        if wait:
            self.WaitReady(timeout)

    def Press(self,keys):                                                       # Keys of the keyboard, in turn
        for key in keys:
            if key.lower() not in KEYBOARD_KEYS:
                raise ControlError("No key {0!r}".format(key))
        for key in keys:
            self.link.Command("KEY","{0:X}".format(KEYBOARD_KEYS[key.lower()]))
            time.sleep(KEY_TIME)

    def WaitReady(self,timeout = 30):                                           # Ready, and the screen still
        end = time.time() + timeout
        last = None
        while time.time() < end:
            time.sleep(0.2)
            if not self.Status()[2]:
                last = None
                continue
            lines = ScreenText(self.link.Command("SCREEN"))
            if lines == last:
                return
            last = lines
        raise ControlError("The QL did not become ready (F1 or F2 answered, SuperBASIC waiting)")

def Number(text):
    text = text.strip().lower()
    if text.startswith("$"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

REGISTERS = ["D0","D1","D2","D3","D4","D5","D6","D7","A0","A1","A2","A3","A4","A5","A6","A7","PC","SR","USP","SSP"]

def Main():
    parser = argparse.ArgumentParser(description = "Control the QL emulator, on the board or in the runtime.",
        formatter_class = argparse.RawDescriptionHelpFormatter,
        epilog = """commands:
  ls [dir]                      list the storage (SD card)
  get <file> [local]            copy a file from the storage
  put <local> [file]            copy a file to the storage
  rm <file>                     delete a file, or an empty directory
  mv <old> <new>                rename a file
  mkdir <dir>                   make a directory

  mdv ls <image>                list an MDV image on the storage
  mdv get <image> <name> [local]   copy a file from an MDV image (an executable gets
                                its XTcc trailer)
  mdv put <image> <local> [name]   copy a file to an MDV image (hello.bas is hello_bas)
  mdv rm <image> <name>         delete a file on an MDV image
  mdv new <image> [medium]      a new, empty, MDV image

  mount <drive> <dir|image>     drive 1-4 is MDV1_-MDV4_ : a directory or an MDV image
                                (.mdv) on the storage
  umount <drive>                empty a drive
  drives                        what is in each drive

  ready                         exit status 0 if SuperBASIC is waiting for a line (F1 or F2
                                answered), 1 if not : -w waits for it
  type <text>                   type text : \\n or {enter} is ENTER ; {f1}-{f5} {up} {down}
                                {left} {right} {esc} {tab} {del} {break} are keys. -w waits
                                until it is ready again
  key <key> ...                 press keys of the keyboard, the emulator's own too : f1-f12
                                up down left right pageup pagedown enter esc tab space
                                delete a-z 0-9 (f12 down enter ...)
  screen                        show the screen as text (the ROM's font, CSIZE 0,0)
  shot [local]                  the display, as a PPM file (default shot.ppm)
  regs [reg=value ...]          show the CPU's registers, or change them (D0-D7 A0-A7 PC
                                SR USP SSP)
  peek <address> [count]        show memory, as the CPU sees it
  poke <address> <byte> ...     change memory
  reset                         reset the QL
  pause / resume                stop and start the QL

numbers are hex ($ or 0x may go before them, # for decimal).""")
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the runtime, at " + RUNTIME_PORT)
    parser.add_argument("-w","--wait",action = "store_true",help = "type, ready : wait until ready")
    parser.add_argument("-t","--timeout",type = float,default = 30,help = "seconds to wait to be ready")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    words = args.command[1:]                                                    # -w and -t after the command too.
    args.command = args.command[:1]
    while words:
        w = words.pop(0)
        if w in ("-w","--wait"):
            args.wait = True
        elif w in ("-t","--timeout") and words:
            args.timeout = float(words.pop(0))
        else:
            args.command.append(w)
    if not args.command:
        parser.print_help()
        return 0
    port = args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT)
    link = Link(port,args.verbose)
    try:
        return Run(Controller(link),args.command,args) or 0
    finally:
        link.Close()

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

def Run(c,words,args):
    command,words = words[0].lower(),words[1:]
    storage = c.storage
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
        Need(words,1,2,"put <local> [file]")
        data = open(words[0],"rb").read()
        name = words[1] if len(words) > 1 else os.path.basename(words[0])
        storage.WriteAll(name,data,Progress(name,len(data)))
        print("{0} : {1} bytes".format(name,len(data)))
    elif command == "rm":
        Need(words,1,1,"rm <file>")
        storage.Delete(words[0])
    elif command == "mv":
        Need(words,2,2,"mv <old> <new>")
        storage.Rename(words[0],words[1])
    elif command == "mkdir":
        Need(words,1,1,"mkdir <dir>")
        storage.MakeDirectory(words[0])
    elif command == "shot":
        Need(words,0,1,"shot [local]")
        local = words[0] if words else "shot.ppm"
        c.link.Command("SHOT",Name("shot.ppm"))
        data = storage.ReadAll("shot.ppm")
        storage.Delete("shot.ppm")
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "mdv":
        MDVCommand(c,words)
    elif command in ("mount","umount"):
        Need(words,1 if command == "umount" else 2,1 if command == "umount" else 2,
             "umount <drive>" if command == "umount" else "mount <drive> <dir|image>")
        drive = int(words[0]) - 1
        if not 0 <= drive < DRIVES:
            raise ControlError("Drives are 1-4")
        c.link.Command("MOUNT",drive,*([Name(words[1])] if command == "mount" else []))
    elif command == "drives":
        for drive in range(DRIVES):
            print("MDV{0}_ : {1}".format(drive + 1,c.Where(drive) or "-"))
    elif command == "ready":
        Need(words,0,0,"ready")
        if args.wait:
            c.WaitReady(args.timeout)
        return 0 if c.Status()[2] else 1
    elif command == "type":
        Need(words,1,999,"type <text>")
        c.Type(" ".join(words),args.wait,args.timeout)
    elif command == "key":
        Need(words,1,999,"key <key> ...")
        c.Press(words)
    elif command == "screen":
        Need(words,0,0,"screen")
        for line in ScreenText(c.link.Command("SCREEN")):
            print(line)
    elif command == "regs":
        for setting in words:
            if "=" not in setting:
                raise ControlError("usage : regs [reg=value ...]")
            reg,value = setting.split("=",1)
            if reg.upper() not in REGISTERS:
                raise ControlError("No register {0}".format(reg))
            c.link.Command("SETREG",reg.upper(),"{0:X}".format(Number(value)))
        values = c.link.Command("REGS").split()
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
            data += bytes.fromhex(c.link.Command("PEEK","{0:X}".format(address + len(data)),"{0:X}".format(n)))
        for i in range(0,len(data),16):
            row = data[i:i+16]
            text = "".join(chr(b) if 0x20 <= b < 0x7F else "." for b in row)
            print("{0:06X}  {1:<48} {2}".format(address + i," ".join("{0:02X}".format(b) for b in row),text))
    elif command == "poke":
        Need(words,2,999,"poke <address> <byte> ...")
        data = bytes(Number(w) & 0xFF for w in words[1:])
        c.link.Command("POKE","{0:X}".format(Number(words[0])),Hex(data))
    elif command == "reset":
        Need(words,0,0,"reset")
        c.link.Command("RESET")
    elif command == "pause":
        c.link.Command("PAUSE")
    elif command == "resume":
        c.link.Command("RESUME")
    else:
        raise ControlError("Unknown command {0} (-h for the commands)".format(command))

def MDVCommand(c,words):
    if not words:
        raise ControlError("usage : mdv ls|get|put|rm|new <image> ...")
    command,words = words[0].lower(),words[1:]
    if command == "new":
        Need(words,1,2,"mdv new <image> [medium]")
        medium = words[1] if len(words) > 1 else os.path.splitext(os.path.basename(words[0]))[0]
        c.SaveImage(words[0],makemdv.MDVImage(medium = medium))
        return
    Need(words,1,3,"mdv {0} <image> ...".format(command))
    image = c.Image(words[0])
    try:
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
            c.SaveImage(words[0],image)
        elif command == "rm":
            Need(words,2,2,"mdv rm <image> <name>")
            image.Delete(words[1])
            c.SaveImage(words[0],image)
        else:
            raise ControlError("Unknown mdv command {0}".format(command))
    except makemdv.MDVError as e:
        raise ControlError(str(e))

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except ControlError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
    except (FileNotFoundError,PermissionError) as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
