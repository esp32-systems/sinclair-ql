#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      makemdv.py
#       Purpose :   Make MDV images (microdrive cartridges) from files, and look in them.
#       Date :      14th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       makemdv.py <image> [file ...]       A new image with those files in it
#       makemdv.py -l <image>               List an image
#       makemdv.py -x <image> [name ...]    Copy files out of an image (all of them if none)
#
#       The image format is documented in source/components/ql/src/ql_mdv.c. Files on the PC
#       are named as on the QL with '.' as '_' (hello.bas is hello_bas). An executable
#       (file type 1) is kept on the PC with its data space after it : "XTcc" and 4 bytes,
#       as QL cross compilers make them. control.py uses the MDVImage class for its mdv
#       commands.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,random,struct,sys

RECORD_SIZE = 686
RECORDS = 255
SECTORS = 255
BLOCK_SIZE = 512
FILE_FREE = 0xFD
FILE_MAP = 0xF8

class MDVError(Exception):
    pass

def Checksum(data):
    total = (sum(data) + 0x0F0F) & 0xFFFF
    return bytes([total & 0xFF,total >> 8])

def ToQDOS(name):                                                               # hello.bas is hello_bas
    return os.path.basename(name).replace(".","_")[:36]

def SplitTrailer(data):                                                         # (data, type, data space)
    if len(data) >= 8 and data[-8:-4] == b"XTcc":
        return data[:-8],1,struct.unpack(">I",data[-4:])[0]
    return data,0,0

class MDVImage:
    def __init__(self,data = None,medium = "BLANK"):
        if data is None:
            self.Format(medium)
        else:
            self.data = bytearray(data[:len(data) - len(data) % RECORD_SIZE])
            self.swapped = False
            if not self._FindSectors():                                         # Its bytes swapped in pairs ?
                self._Swap()
                self.swapped = True
                if not self._FindSectors():
                    raise MDVError("Not a formatted MDV image")

    #
    #       A sector : $FF at 12, and a good header checksum, or block header checksum
    #       (some images, made by other tools, have every header checksum wrong).
    #
    def _FindSectors(self):
        self.records = {}
        for r in range(len(self.data) // RECORD_SIZE):
            p = self.data[r * RECORD_SIZE:(r + 1) * RECORD_SIZE]
            good = Checksum(p[12:26]) == p[26:28] or Checksum(p[40:42]) == p[42:44]
            if p[12] == 0xFF and good and p[13] < SECTORS and p[13] not in self.records:
                self.records[p[13]] = r
        return 0 in self.records

    def _Swap(self):
        self.data[0::2],self.data[1::2] = self.data[1::2],self.data[0::2]

    #
    #       Sectors and blocks
    #
    def _At(self,sector,offset):
        return self.records[sector] * RECORD_SIZE + offset

    def Block(self,sector):
        a = self._At(sector,52)
        return self.data[a:a + BLOCK_SIZE]

    def SetBlock(self,sector,block):
        a = self._At(sector,52)
        self.data[a:a + BLOCK_SIZE] = block
        self.data[a + BLOCK_SIZE:a + BLOCK_SIZE + 2] = Checksum(block)

    def Map(self):
        return self.Block(0)

    def Assign(self,sector,file,block):
        a = self._At(sector,40)
        self.data[a:a + 2] = bytes([0x80 if file == FILE_MAP else file,block])
        self.data[a + 2:a + 4] = Checksum(self.data[a:a + 2])
        m = self.Map()
        m[sector * 2:sector * 2 + 2] = bytes([file,block])
        self.SetBlock(0,m)

    def Blocks(self,file):                                                      # block : sector
        m = self.Map()
        return { m[s * 2 + 1]:s for s in self.records if s != 0 and m[s * 2] == file }

    def ReadFile(self,file):                                                    # Header and data
        blocks = self.Blocks(file)
        if not blocks:
            return b""
        return b"".join(bytes(self.Block(blocks[b])) if b in blocks else bytes(BLOCK_SIZE) for b in range(max(blocks) + 1))

    def WriteFile(self,file,data):                                              # Header and data
        self.FreeFile(file)
        m = self.Map()
        free = [s for s in sorted(self.records) if s != 0 and m[s * 2] == FILE_FREE]
        count = (len(data) + BLOCK_SIZE - 1) // BLOCK_SIZE
        if count > len(free):
            raise MDVError("The cartridge is full")
        for b in range(count):
            self.Assign(free[b],file,b)
            self.SetBlock(free[b],data[b * BLOCK_SIZE:(b + 1) * BLOCK_SIZE].ljust(BLOCK_SIZE,b"\0"))

    def FreeFile(self,file):
        for s in self.Blocks(file).values():
            self.Assign(s,FILE_FREE,0)

    #
    #       The directory
    #
    def Medium(self):
        a = self._At(0,14)
        return self.data[a:a + 10].decode("latin-1").rstrip()

    def Entries(self):                                                          # [(number, header)]
        d = self.ReadFile(0)
        length = struct.unpack(">I",d[:4])[0] if len(d) >= 4 else 0
        return [(n,d[n * 64:n * 64 + 64]) for n in range(1,length // 64)]

    def Header(self,n,entry):                                                   # A file's header : its own, from its
        d = self.ReadFile(n)[:64]                                               # block 0, as QDOS reads it (the
        return d if len(d) == 64 and struct.unpack(">I",d[:4])[0] >= 64 else entry   # directory's copy can differ).

    def Files(self):                                                            # [(name, length, type, data space)]
        out = []
        for n,e in self.Entries():
            length = struct.unpack(">I",e[:4])[0]
            if length > 0:
                name = e[16:16 + struct.unpack(">H",e[14:16])[0]].decode("latin-1")
                e = self.Header(n,e)
                length = struct.unpack(">I",e[:4])[0]
                out.append((name,length - 64,e[5],struct.unpack(">I",e[6:10])[0]))
        return out

    def Find(self,name):
        for n,e in self.Entries():
            l = struct.unpack(">H",e[14:16])[0]
            if struct.unpack(">I",e[:4])[0] > 0 and e[16:16 + l].decode("latin-1").lower() == name.lower():
                return n
        return None

    def Get(self,name):                                                         # (data, type, data space)
        n = self.Find(name)
        if n is None:
            raise MDVError("{0} is not on the cartridge".format(name))
        e = self.Header(n,dict(self.Entries())[n])
        length = struct.unpack(">I",e[:4])[0]
        return self.ReadFile(n)[64:length],e[5],struct.unpack(">I",e[6:10])[0]

    def Put(self,name,data,type = 0,dataSpace = 0):
        if len(name) > 36:
            raise MDVError("{0} : names are 36 characters at most".format(name))
        n = self.Find(name)
        directory = bytearray(self.ReadFile(0))
        length = struct.unpack(">I",directory[:4])[0]
        if n is None:
            n = next((m for m,e in self.Entries() if struct.unpack(">I",e[:4])[0] == 0),length // 64)
        header = struct.pack(">IBBII",len(data) + 64,0,type,dataSpace,0) + struct.pack(">H",len(name)) + name.encode("latin-1")
        header = header.ljust(64,b"\0")
        self.WriteFile(n,header + data)
        directory = directory[:max(length,64)]
        if (n + 1) * 64 > len(directory):
            directory = directory.ljust((n + 1) * 64,b"\0")
            directory[:4] = struct.pack(">I",len(directory))
        directory[n * 64:n * 64 + 64] = header
        self.WriteFile(0,bytes(directory))

    def Delete(self,name):
        n = self.Find(name)
        if n is None:
            raise MDVError("{0} is not on the cartridge".format(name))
        self.FreeFile(n)
        directory = bytearray(self.ReadFile(0))
        directory[n * 64:n * 64 + 64] = bytes(64)
        self.WriteFile(0,bytes(directory))

    def Sectors(self):                                                          # (empty, good)
        m = self.Map()
        return sum(1 for s in self.records if m[s * 2] == FILE_FREE),len(self.records)

    #
    #       A new cartridge, as the emulator's FORMAT makes it
    #
    def Format(self,medium):
        self.data = bytearray(RECORDS * RECORD_SIZE)
        self.records = {}
        name = medium.encode("latin-1")[:10].ljust(10,b" ")
        rnd = random.randrange(0x10000).to_bytes(2,"big")
        for r in range(RECORDS):
            s = (SECTORS - r) % SECTORS
            p = bytearray(RECORD_SIZE)
            p[10:12] = b"\xff\xff"
            p[12:14] = bytes([0xFF,s])
            p[14:24] = name
            p[24:26] = rnd
            p[26:28] = Checksum(p[12:26])
            p[38:40] = b"\xff\xff"
            p[50:52] = b"\xff\xff"
            p[564:566] = Checksum(bytes(BLOCK_SIZE))
            p[566:] = b"\x5a" * (RECORD_SIZE - 566)
            self.data[r * RECORD_SIZE:(r + 1) * RECORD_SIZE] = p
            self.records[s] = r
        for s in range(SECTORS):
            self.Assign(s,FILE_FREE,0)
        self.Assign(0,FILE_MAP,0)
        self.WriteFile(0,struct.pack(">I",64).ljust(64,b"\0"))

    def Bytes(self):                                                            # (Swapped back, if it was.)
        if not getattr(self,"swapped",False):
            return bytes(self.data)
        d = bytearray(self.data)
        d[0::2],d[1::2] = self.data[1::2],self.data[0::2]
        return bytes(d)

def PutFile(image,path,name = None):                                            # A PC file onto a cartridge
    data,type,dataSpace = SplitTrailer(open(path,"rb").read())
    image.Put(name or ToQDOS(path),data,type,dataSpace)

def GetData(image,name):                                                        # A file, as kept on the PC
    data,type,dataSpace = image.Get(name)
    return data + (b"XTcc" + struct.pack(">I",dataSpace) if type == 1 else b"")

def Main():
    parser = argparse.ArgumentParser(description = "Make MDV images (QL microdrive cartridges), list them, copy files out.")
    parser.add_argument("-l","--list",action = "store_true",help = "list the image")
    parser.add_argument("-x","--extract",action = "store_true",help = "copy files out of the image")
    parser.add_argument("-n","--name",help = "the medium's name (default : the image's name)")
    parser.add_argument("image")
    parser.add_argument("files",nargs = "*")
    args = parser.parse_args()
    if args.list or args.extract:
        image = MDVImage(open(args.image,"rb").read())
        if args.list:
            empty,good = image.Sectors()
            print("{0}  {1}/{2} sectors".format(image.Medium(),empty,good))
            for name,length,type,dataSpace in image.Files():
                print("{0:>8}  {1}{2}".format(length,name,"  (executable, data space {0})".format(dataSpace) if type == 1 else ""))
        else:
            for name in args.files or [f[0] for f in image.Files()]:
                open(name,"wb").write(GetData(image,name))
                print(name)
        return 0
    medium = args.name or os.path.splitext(os.path.basename(args.image))[0]
    image = MDVImage(medium = medium)
    for path in args.files:
        PutFile(image,path)
    open(args.image,"wb").write(image.Bytes())
    empty,good = image.Sectors()
    print("{0} : {1} files, {2}/{3} sectors free".format(args.image,len(args.files),empty,good))
    return 0

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except (MDVError,OSError) as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
