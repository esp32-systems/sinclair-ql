#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      generate.py
#       Purpose :   Writes the 68000's handlers and decoding patterns.
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 generate.py <include directory> <src directory>
#
#       Writes include/cpu_handlers.h (a C function for each instruction, size and
#       addressing mode : the registers are taken from the opcode as it runs) and
#       src/cpu_patterns.c (which opcodes each handler is for, and the instruction's name,
#       as the 68000 opcode map has it). Both are committed : a build doesn't run this.
#
#       Each instruction is described below : its opcode bits, the sizes and addressing
#       modes it takes, its cycles (from the M68000 Programmer's Reference Manual, section
#       8), and what it does, in C. The C uses the names in cpu_execute.h and
#       cpu_operations.h. The cycles of an effective address are added here, so each
#       handler has one constant, plus what can only be known as it runs (the shift count,
#       the registers MOVEM moves, a branch taken, ...).
#
# *******************************************************************************************
# *******************************************************************************************

import re,sys,os

# *******************************************************************************************
#
#                                   Addressing modes
#
# *******************************************************************************************

#
#       name : (mode field, register field if fixed)
#
MODE = { "Dn":(0,None),"An":(1,None),"AI":(2,None),"PI":(3,None),"PD":(4,None),"DI":(5,None),
         "IX":(6,None),"AW":(7,0),"AL":(7,1),"PCDI":(7,2),"PCIX":(7,3),"IMM":(7,4) }

ALL = ["Dn","An","AI","PI","PD","DI","IX","AW","AL","PCDI","PCIX","IMM"]
DATA = [m for m in ALL if m != "An"]
MEMORY = [m for m in ALL if m not in ("Dn","An")]
ALTERABLE = ["Dn","An","AI","PI","PD","DI","IX","AW","AL"]
DATAALT = ["Dn","AI","PI","PD","DI","IX","AW","AL"]
MEMALT = ["AI","PI","PD","DI","IX","AW","AL"]
CONTROL = ["AI","DI","IX","AW","AL","PCDI","PCIX"]
CTRLALT = ["AI","DI","IX","AW","AL"]

#
#       The cycles to work out (and read) an effective address : byte or word, long.
#
EACYCLES = { "Dn":(0,0),"An":(0,0),"AI":(4,8),"PI":(4,8),"PD":(6,10),"DI":(8,12),"IX":(10,14),
             "AW":(8,12),"AL":(12,16),"PCDI":(8,12),"PCIX":(10,14),"IMM":(4,8) }

def eacycles(mode,size):
    return EACYCLES[mode][1 if size == "l" else 0]

#
#       Sizes : bytes, bits, mask, the read and write functions.
#
SIZE = { "b":(1,8,"0xFFu"),"w":(2,16,"0xFFFFu"),"l":(4,32,"0xFFFFFFFFu") }

def bits(size):
    return SIZE[size][1]

def mask(size):
    return SIZE[size][2]

#
#       The opcode bits for an effective address in bits 0-5 (shifted for MOVE's
#       destination, where the mode is bits 6-8 and the register bits 9-11) : the fixed
#       bits and the free ones.
#
def eafield(mode):
    m,r = MODE[mode]
    return ((m << 3) | r,0) if m == 7 else (m << 3,7)

def movedestfield(mode):
    m,r = MODE[mode]
    return ((m << 6) | (r << 9),0) if m == 7 else (m << 6,7 << 9)

#
#       C to work out an effective address into ea, for a register (C expression : ry or rx).
#
def eaaddress(mode,reg,size):
    step = { "b":"_BSTEP({0})".format(reg),"w":"2","l":"4" }[size]
    return { "AI":["ea = AREG({0});".format(reg)],
             "PI":["ea = AREG({0});AREG({0}) += {1};".format(reg,step)],
             "PD":["AREG({0}) -= {1};ea = AREG({0});".format(reg,step)],
             "DI":["ea = AREG({0}) + (uint32_t)(int32_t)(int16_t)_F16();".format(reg)],
             "IX":["ea = _IndexEA(AREG({0}));".format(reg)],
             "AW":["ea = (uint32_t)(int32_t)(int16_t)_F16();"],
             "AL":["ea = _F32();"],
             "PCDI":["ea = cpu68k.pc;ea += (uint32_t)(int32_t)(int16_t)_F16();"],
             "PCIX":["ea = _IndexEA(cpu68k.pc);"] }[mode]

#
#       Memory reads and writes of a size : words and longs are given the cycles used before
#       them in the instruction, and how the PC pushed differs from the PC at the time, for
#       an address error. Bytes can't have one.
#
def rd(size,address,before,pc = -2):
    if size == "b":
        return "_R8({0})".format(address)
    return "_R{0}({1},{2},{3})".format(bits(size),address,before,pc)

def wr(size,address,value,before,pc = -2):
    if size == "b":
        return "_W8({0},{1});".format(address,value)
    return "_W{0}({1},{2},{3},{4});".format(bits(size),address,value,before,pc)

#
#       The cycles to work out an effective address, before it is read : the extension words
#       and the time inside the 68000.
#
def calc(mode,size):
    if mode in ("Dn","An","IMM"):
        return 0
    return eacycles(mode,size) - (8 if size == "l" else 4)

#
#       C to read an operand into var (masked to the size). Memory : ea is worked out first.
#       base is the cycles the instruction has used before it.
#
def earead(mode,reg,size,var,base = 0):
    if mode == "Dn":
        return ["{0} = DREG({1}){2};".format(var,reg,"" if size == "l" else " & " + mask(size))]
    if mode == "An":
        return ["{0} = AREG({1}){2};".format(var,reg,"" if size == "l" else " & " + mask(size))]
    if mode == "IMM":
        return ["{0} = {1};".format(var,{ "b":"_F16() & 0xFF","w":"_F16()","l":"_F32()" }[size])]
    return eaaddress(mode,reg,size) + ["{0} = {1};".format(var,rd(size,"ea",base + calc(mode,size)))]

#
#       C to write an operand (a memory one's ea already worked out).
#
def eawrite(mode,reg,size,value,before = 0,pc = -2):
    if mode == "Dn":
        if size == "l":
            return ["DREG({0}) = {1};".format(reg,value)]
        return ["DREG({0}) = (DREG({0}) & ~{1}) | ({2});".format(reg,mask(size),value)]
    return [wr(size,"ea",value,before,pc)]

# *******************************************************************************************
#
#                                   Handlers and patterns
#
# *******************************************************************************************

handlers = []                                                                   # (C name, map name, body lines, format)
patterns = []                                                                   # (match, free, handler, map name)
names = []

DECLARE = [ ("ea","uint32_t ea;"),("src","uint32_t src;"),("dst","uint32_t dst;"),("res","uint32_t res;"),
            ("ry","uint32_t ry = op & 7;"),("rx","uint32_t rx = (op >> 9) & 7;"),("pc","uint32_t pc;"),
            ("base","uint32_t base;"),("cnt","uint32_t cnt;") ]

#
#       A handler's disassembly is a format : the mnemonic and operands as text, with these
#       (each % and two characters) for what comes from the opcode and what follows it,
#       which src/cpu_disassemble.c turns into text, in order (it reads the extension words
#       as it goes).
#
#           %Dy %Dx %Ay %Ax     Dn, An : register bits 0-2 (y) or 9-11 (x)
#           %-y %-x %+y %+x     -(An), (An)+
#           %Py                 (d16,An), An bits 0-2 (MOVEP)
#           %Eb %Ew %El         the effective address in bits 0-5, of that size
#           %Fb %Fw %Fl         the effective address in bits 6-11 (MOVE's destination)
#           %Ib %Iw %Il         an immediate, of that size
#           %q9                 1-8 from bits 9-11 (ADDQ, SUBQ, shifts)
#           %Qb                 the byte in bits 0-7 (MOVEQ)
#           %Jb %Jw             a branch's target : bits 0-7, a word after
#           %Tv                 bits 0-3 (TRAP)
#           %Km                 read a MOVEM register mask, then the list : %Ln as it is,
#           %Ln %Lr             %Lr reversed (-(An))
#
def add(name,cname,matches,lines,cycles = None,dis = None):
    #
    #       A handler, the opcodes it is for (a list of (match, free)), its map name, its
    #       disassembly.
    #
    assert dis is not None,cname
    body = []
    text = "\n".join(lines)
    for var,declaration in DECLARE:
        if re.search(r"\b" + var + r"\b",text):
            body.append(declaration)
    body += lines
    if cycles is not None:
        body.append("CYC({0});".format(cycles))
    handlers.append((cname,name,body,dis))
    number = len(handlers)                                                      # (0 is illegal)
    if name not in names:
        names.append(name)
    for match,free in matches:
        assert match & free == 0,cname
        patterns.append((match,free,number,name))

def cid(*parts):
    return "_" + "_".join(str(p) for p in parts if p != "")

def sizebits(size):                                                             # The usual size field, bits 6-7
    return { "b":0,"w":1,"l":2 }[size]

def privileged():                                                               # Supervisor only
    return ["if (!cpu68k.s) { _CPUException(8,cpu68k.pc - 2);_cpuNoTrace = true;CYC(34);return; }"]

def signextend(size,value):
    return { "b":"(uint32_t)(int32_t)(int8_t)({0})","w":"(uint32_t)(int32_t)(int16_t)({0})",
             "l":"({0})" }[size].format(value)

CONDITIONS = [ "1","0","!cpu68k.c && !cpu68k.z","cpu68k.c || cpu68k.z","!cpu68k.c","cpu68k.c",
               "!cpu68k.z","cpu68k.z","!cpu68k.v","cpu68k.v","!cpu68k.n","cpu68k.n",
               "cpu68k.n == cpu68k.v","cpu68k.n != cpu68k.v",
               "!cpu68k.z && cpu68k.n == cpu68k.v","cpu68k.z || cpu68k.n != cpu68k.v" ]
CCNAMES = [ "T","F","HI","LS","CC","CS","NE","EQ","VC","VS","PL","MI","GE","LT","GT","LE" ]
BCCNAMES = [ "ra","sr" ] + [ n.lower() for n in CCNAMES[2:] ]                     # Bcc : 0 is BRA, 1 BSR

# *******************************************************************************************
#
#                                   MOVE, MOVEA, MOVEQ
#
# *******************************************************************************************

MOVEBEFORE = { "Dn":0,"AI":0,"PI":0,"PD":4,"DI":4,"IX":6,"AW":4,"AL":4 }        # Cycles before the write
MOVEDEST = { "Dn":(0,0),"AI":(4,8),"PI":(4,8),"PD":(4,8),"DI":(8,12),"IX":(10,14),"AW":(8,12),"AL":(12,16) }

def genmove():
    for size,line in (("b",1),("l",2),("w",3)):
        for src in ALL:
            if src == "An" and size == "b":
                continue
            sm,sf = eafield(src)
            for dst in DATAALT:
                dm,df = movedestfield(dst)
                #
                #       The flags are set before the write. If it is an address error : for
                #       -(An) the next instruction's prefetch is done first ; for (xxx).l
                #       from memory only one word of the address has been fetched ; (An)+ is
                #       not yet added to ; a long at -(An) is written low word first.
                #
                lines = earead(src,"ry",size,"src") + ["_LOGIC{0}(src);".format(bits(size))]
                before = eacycles(src,size) + MOVEBEFORE[dst]
                pc = { "PD":2 if size == "l" else 0,"AL":-4 }.get(dst,-2)
                if dst == "AL" and src in ("Dn","An","IMM"):
                    before,pc = before + 4,-2
                if dst == "PI":
                    step = { "b":"_BSTEP(rx)","w":"2","l":"4" }[size]
                    lines += ["ea = AREG(rx);"] + eawrite(dst,"rx",size,"src",before,pc) + ["AREG(rx) += {0};".format(step)]
                elif dst == "PD" and size == "l":
                    lines += ["AREG(rx) -= 4;","_PDLONG(rx,false,{0},0);".format(before),"ea = AREG(rx);"]
                    lines += eawrite(dst,"rx",size,"src",before,pc)
                else:
                    if dst != "Dn":
                        lines += eaaddress(dst,"rx",size)
                    lines += eawrite(dst,"rx",size,"src",before,pc)
                cycles = 4 + eacycles(src,size) + MOVEDEST[dst][1 if size == "l" else 0]
                add("MOVE."+size,cid("MOVE",size,src,dst),[((line << 12) | sm | dm,sf | df)],lines,cycles,
                    "move.{0} %E{0},%F{0}".format(size))
            if size != "b":
                lines = earead(src,"ry",size,"src") + ["AREG(rx) = {0};".format(signextend(size,"src"))]
                add("MOVEA."+size,cid("MOVEA",size,src),[((line << 12) | sm | (1 << 6),sf | (7 << 9))],
                    lines,4 + eacycles(src,size),"movea.{0} %E{0},%Ax".format(size))
    add("MOVE.q","_MOVEQ",[(0x7000,0x0EFF)],
        ["DREG(rx) = (uint32_t)(int32_t)(int8_t)op;","_LOGIC32(DREG(rx));"],4,"moveq %Qb,%Dx")

# *******************************************************************************************
#
#               ADD SUB CMP AND OR EOR, their A, I, Q and X forms, MUL, DIV
#
# *******************************************************************************************

def operation(op,size,src,dst):                                                 # C for res = dst op src, with flags
    b = bits(size)
    return { "ADD":["res = _ADDZ({0},{1},{2});".format(b,src,dst)],
             "SUB":["res = _SUBZ({0},{1},{2});".format(b,src,dst)],
             "AND":["res = {0} & {1};".format(src,dst),"_LOGIC{0}(res);".format(b)],
             "OR":["res = {0} | {1};".format(src,dst),"_LOGIC{0}(res);".format(b)],
             "EOR":["res = {0} ^ {1};".format(src,dst),"_LOGIC{0}(res);".format(b)] }[op]

def genarithmetic():
    for op,line in (("ADD",0xD),("SUB",0x9),("CMP",0xB),("AND",0xC),("OR",0x8)):
        for size in "bwl":
            #
            #       <ea>,Dn
            #
            modes = ALL if op in ("ADD","SUB","CMP") else DATA
            for src in modes:
                if src == "An" and size == "b":
                    continue
                sm,sf = eafield(src)
                lines = earead(src,"ry",size,"src") + ["dst = DREG(rx){0};".format("" if size == "l" else " & " + mask(size))]
                if op == "CMP":
                    lines += ["_CMP{0}(src,dst);".format(bits(size))]
                    cycles = (6 if size == "l" else 4) + eacycles(src,size)
                else:
                    lines += operation(op,size,"src","dst") + eawrite("Dn","rx",size,"res")
                    cycles = 4 + eacycles(src,size)
                    if size == "l":
                        cycles = 6 + eacycles(src,size) + (2 if src in ("Dn","An","IMM") else 0)
                add(op+"."+size,cid(op,size,src,"Dn"),[((line << 12) | (sizebits(size) << 6) | sm,sf | (7 << 9))],lines,cycles,
                    "{0}.{1} %E{1},%Dx".format(op.lower(),size))
            #
            #       Dn,<ea> (memory)
            #
            if op != "CMP":
                for dst in MEMALT:
                    dm,df = eafield(dst)
                    lines = ["src = DREG(rx){0};".format("" if size == "l" else " & " + mask(size))]
                    lines += eaaddress(dst,"ry",size) + ["dst = {0};".format(rd(size,"ea",calc(dst,size)))]
                    lines += operation(op,size,"src","dst") + eawrite(dst,"ry",size,"res",calc(dst,size))
                    add(op+"."+size,cid(op,size,"Dn",dst),[((line << 12) | ((4 + sizebits(size)) << 6) | dm,df | (7 << 9))],
                        lines,(12 if size == "l" else 8) + eacycles(dst,size),"{0}.{1} %Dx,%E{1}".format(op.lower(),size))
        #
        #       ADDA SUBA CMPA
        #
        if op in ("ADD","SUB","CMP"):
            for size,opmode in (("w",3),("l",7)):
                for src in ALL:
                    sm,sf = eafield(src)
                    lines = earead(src,"ry",size,"src")
                    if size == "w":
                        lines += ["src = (uint32_t)(int32_t)(int16_t)src;"]
                    if op == "CMP":
                        lines += ["_CMP32(src,AREG(rx));"]
                        cycles = 6 + eacycles(src,size)
                    else:
                        lines += ["AREG(rx) {0}= src;".format("+" if op == "ADD" else "-")]
                        cycles = (8 if size == "w" else 6) + eacycles(src,size)
                        if size == "l" and src in ("Dn","An","IMM"):
                            cycles += 2
                    add(op+"A."+size,cid(op+"A",size,src),[((line << 12) | (opmode << 6) | sm,sf | (7 << 9))],lines,cycles,
                        "{0}a.{1} %E{1},%Ax".format(op.lower(),size))
    #
    #       EOR Dn,<ea>
    #
    for size in "bwl":
        for dst in DATAALT:
            dm,df = eafield(dst)
            lines = ["src = DREG(rx){0};".format("" if size == "l" else " & " + mask(size))]
            if dst == "Dn":
                lines += ["dst = DREG(ry){0};".format("" if size == "l" else " & " + mask(size))]
                cycles = 8 if size == "l" else 4
            else:
                lines += eaaddress(dst,"ry",size) + ["dst = {0};".format(rd(size,"ea",calc(dst,size)))]
                cycles = (12 if size == "l" else 8) + eacycles(dst,size)
            lines += operation("EOR",size,"src","dst") + eawrite(dst,"ry",size,"res",calc(dst,size))
            add("EOR."+size,cid("EOR",size,"Dn",dst),[(0xB000 | ((4 + sizebits(size)) << 6) | dm,df | (7 << 9))],lines,cycles,
                "eor.{0} %Dx,%E{0}".format(size))
    #
    #       Immediates : ORI ANDI SUBI ADDI EORI CMPI
    #
    for op,top in (("OR",0x0000),("AND",0x0200),("SUB",0x0400),("ADD",0x0600),("EOR",0x0A00),("CMP",0x0C00)):
        for size in "bwl":
            for dst in DATAALT:
                dm,df = eafield(dst)
                lines = earead("IMM","",size,"src")
                if dst == "Dn":
                    lines += ["dst = DREG(ry){0};".format("" if size == "l" else " & " + mask(size))]
                else:
                    lines += eaaddress(dst,"ry",size) + ["dst = {0};".format(rd(size,"ea",(8 if size == "l" else 4) + calc(dst,size)))]
                if op == "CMP":
                    lines += ["_CMP{0}(src,dst);".format(bits(size))]
                    if dst == "Dn":
                        cycles = 14 if size == "l" else 8
                    else:
                        cycles = (12 if size == "l" else 8) + eacycles(dst,size)
                else:
                    lines += operation(op,size,"src","dst") + eawrite(dst,"ry",size,"res",(8 if size == "l" else 4) + calc(dst,size))
                    if dst == "Dn":
                        cycles = 16 if size == "l" else 8
                    else:
                        cycles = (20 if size == "l" else 12) + eacycles(dst,size)
                add(op+"."+size,cid(op+"I",size,dst),[(top | (sizebits(size) << 6) | dm,df)],lines,cycles,
                    "{0}i.{1} %I{1},%E{1}".format(op.lower(),size))
    #
    #       ORI ANDI EORI to CCR and SR
    #
    for op,top,sym in (("OR",0x0000,"|"),("AND",0x0200,"&"),("EOR",0x0A00,"^")):
        add(op+"ItoCCR",cid(op+"ItoCCR"),[(top | 0x3C,0)],
            ["src = _F16() & 0xFF;","CPUSetSR((CPUGetSR() & 0xFF00) | ((CPUGetSR() {0} src) & 0xFF));".format(sym)],20,
            "{0}i %Ib,CCR".format(op.lower()))
        add(op+"ItoSR",cid(op+"ItoSR"),[(top | 0x7C,0)],
            privileged() + ["src = _F16();","CPUSetSR(CPUGetSR() {0} src);".format(sym)],20,"{0}i %Iw,SR".format(op.lower()))
    #
    #       ADDQ SUBQ
    #
    for op,top in (("ADD",0x5000),("SUB",0x5100)):
        for size in "bwl":
            for dst in ALTERABLE:
                if dst == "An" and size == "b":
                    continue
                dm,df = eafield(dst)
                lines = ["src = (((op >> 9) & 7) == 0) ? 8 : ((op >> 9) & 7);"]      # 1-8
                if dst == "An":
                    lines += ["AREG(ry) {0}= src;".format("+" if op == "ADD" else "-")]
                    cycles = 6 if size == "l" else 8                            # (As the tests have it.)
                elif dst == "Dn":
                    lines += ["dst = DREG(ry){0};".format("" if size == "l" else " & " + mask(size))]
                    lines += operation(op,size,"src","dst") + eawrite("Dn","ry",size,"res")
                    cycles = 8 if size == "l" else 4
                else:
                    lines += eaaddress(dst,"ry",size) + ["dst = {0};".format(rd(size,"ea",calc(dst,size)))]
                    lines += operation(op,size,"src","dst") + eawrite(dst,"ry",size,"res",calc(dst,size))
                    cycles = (12 if size == "l" else 8) + eacycles(dst,size)
                add(op+"."+size,cid(op+"Q",size,dst),[(top | (sizebits(size) << 6) | dm,df | (7 << 9))],lines,cycles,
                    "{0}q.{1} %q9,%E{1}".format(op.lower(),size))
    #
    #       ADDX SUBX ABCD SBCD, register and -(An) forms. CMPM.
    #
    for op,line in (("ADDX",0xD),("SUBX",0x9)):
        for size in "bwl":
            m = "" if size == "l" else " & " + mask(size)
            fn = "_{0}Z({1},src,dst)".format("ADDX" if op == "ADDX" else "SUBX",bits(size))
            add(op+"."+size,cid(op,size,"Dn"),[((line << 12) | 0x100 | (sizebits(size) << 6),0x0E07)],
                ["src = DREG(ry){0};".format(m),"dst = DREG(rx){0};".format(m),"res = " + fn + ";"] + eawrite("Dn","rx",size,"res"),
                8 if size == "l" else 4,"{0}.{1} %Dy,%Dx".format(op.lower(),size))
            step = { "b":"_BSTEP(ry)","w":"2","l":"4" }[size]
            stepx = { "b":"_BSTEP(rx)","w":"2","l":"4" }[size]
            second = 2 + (8 if size == "l" else 4)
            if size == "l":                                                     # Low word first
                lines = ["AREG(ry) -= 4;_PDLONG(ry,true,2,-2);src = {0};".format(rd(size,"AREG(ry)",2)),
                         "AREG(rx) -= 4;_PDLONG(rx,true,{0},-2);ea = AREG(rx);dst = {1};".format(second,rd(size,"ea",second))]
            else:
                lines = ["AREG(ry) -= {0};src = {1};".format(step,rd(size,"AREG(ry)",2)),
                         "AREG(rx) -= {0};ea = AREG(rx);dst = {1};".format(stepx,rd(size,"ea",second))]
            add(op+"."+size,cid(op,size,"PD"),[((line << 12) | 0x108 | (sizebits(size) << 6),0x0E07)],
                lines + ["res = " + fn + ";",wr(size,"ea","res",second)],30 if size == "l" else 18,"{0}.{1} %-y,%-x".format(op.lower(),size))
    for op,line in (("ABCD",0xC),("SBCD",0x8)):
        add(op,cid(op,"Dn"),[((line << 12) | 0x100,0x0E07)],
            ["res = _{0}(DREG(ry) & 0xFF,DREG(rx) & 0xFF);".format(op)] + eawrite("Dn","rx","b","res"),6,"{0} %Dy,%Dx".format(op.lower()))
        add(op,cid(op,"PD"),[((line << 12) | 0x108,0x0E07)],
            ["AREG(ry) -= _BSTEP(ry);src = _R8(AREG(ry));",
             "AREG(rx) -= _BSTEP(rx);ea = AREG(rx);dst = _R8(ea);",
             "res = _{0}(src,dst);".format(op),"_W8(ea,res);"],18,"{0} %-y,%-x".format(op.lower()))
    for size in "bwl":
        step = { "b":"_BSTEP(ry)","w":"2","l":"4" }[size]
        stepx = { "b":"_BSTEP(rx)","w":"2","l":"4" }[size]
        add("CMP."+size,cid("CMPM",size),[(0xB108 | (sizebits(size) << 6),0x0E07)],
            ["ea = AREG(ry);AREG(ry) += {0};src = {1};".format(step,rd(size,"ea",0)),
             "ea = AREG(rx);AREG(rx) += {0};dst = {1};".format(stepx,rd(size,"ea",8 if size == "l" else 4)),
             "_CMP{0}(src,dst);".format(bits(size))],20 if size == "l" else 12,"cmpm.{0} %+y,%+x".format(size))
    #
    #       MULU MULS DIVU DIVS
    #
    for op,top in (("MULU",0xC0C0),("MULS",0xC1C0),("DIVU",0x80C0),("DIVS",0x81C0)):
        for src in DATA:
            sm,sf = eafield(src)
            lines = earead(src,"ry","w","src")
            if op.startswith("MUL"):
                lines += ["DREG(rx) = _{0}(src,DREG(rx));".format(op)]
            else:
                lines += ["if (!_{0}(src,&DREG(rx))) {{ cpu68k.c = 0;_CPUException(5,cpu68k.pc);CYC(38); }}".format(op)]
            add(op,cid(op,src),[(top | sm,sf | (7 << 9))],lines,eacycles(src,"w"),"{0} %Ew,%Dx".format(op.lower()))

# *******************************************************************************************
#
#                       Single operand : CLR NEG NEGX NOT TST TAS NBCD Scc
#
# *******************************************************************************************

def gensingle():
    for op,top in (("NEGX",0x4000),("CLR",0x4200),("NEG",0x4400),("NOT",0x4600),("TST",0x4A00)):
        for size in "bwl":
            for dst in DATAALT:
                dm,df = eafield(dst)
                b = bits(size)
                if dst == "Dn":
                    lines = [] if op == "CLR" else ["dst = DREG(ry){0};".format("" if size == "l" else " & " + mask(size))]
                elif op == "CLR":                                                   # (Read, as the 68000 does.)
                    lines = eaaddress(dst,"ry",size) + ["{0};".format(rd(size,"ea",calc(dst,size)))]
                else:
                    lines = eaaddress(dst,"ry",size) + ["dst = {0};".format(rd(size,"ea",calc(dst,size)))]
                if op == "TST":
                    lines += ["_LOGIC{0}(dst);".format(b)]
                    cycles = 4 + eacycles(dst,size)
                else:
                    lines += { "NEGX":["res = _SUBXZ({0},dst,0);".format(b)],
                               "CLR":["res = 0;","_LOGIC{0}(res);".format(b)],
                               "NEG":["res = _SUBZ({0},dst,0);".format(b)],
                               "NOT":["res = ~dst & {0};".format(mask(size)),"_LOGIC{0}(res);".format(b)] }[op]
                    lines += eawrite(dst,"ry",size,"res",calc(dst,size))
                    if dst == "Dn":
                        cycles = 6 if size == "l" else 4
                    else:
                        cycles = (12 if size == "l" else 8) + eacycles(dst,size)
                add(op+"."+size,cid(op,size,dst),[(top | (sizebits(size) << 6) | dm,df)],lines,cycles,"{0}.{1} %E{1}".format(op.lower(),size))
    for dst in DATAALT:
        dm,df = eafield(dst)
        if dst == "Dn":
            add("TAS",cid("TAS",dst),[(0x4AC0 | dm,df)],
                ["dst = DREG(ry) & 0xFF;","_LOGIC8(dst);","DREG(ry) |= 0x80;"],4,"tas %Eb")
            add("NBCD",cid("NBCD",dst),[(0x4800 | dm,df)],
                ["res = _SBCD(DREG(ry) & 0xFF,0);"] + eawrite("Dn","ry","b","res"),6,"nbcd %Eb")
        else:
            addr = eaaddress(dst,"ry","b")
            add("TAS",cid("TAS",dst),[(0x4AC0 | dm,df)],
                addr + ["dst = _R8(ea);","_LOGIC8(dst);","_W8(ea,dst | 0x80);"],10 + eacycles(dst,"b"),"tas %Eb")
            add("NBCD",cid("NBCD",dst),[(0x4800 | dm,df)],
                addr + ["dst = _R8(ea);","res = _SBCD(dst,0);","_W8(ea,res);"],8 + eacycles(dst,"b"),"nbcd %Eb")
    for cc in range(16):
        for dst in DATAALT:
            dm,df = eafield(dst)
            if dst == "Dn":
                add("Scc",cid("S"+CCNAMES[cc],dst),[(0x50C0 | (cc << 8) | dm,df)],
                    ["if ({0}) {{ DREG(ry) |= 0xFF;CYC(6); }} else {{ DREG(ry) &= ~0xFFu;CYC(4); }}".format(CONDITIONS[cc])],
                    None,"s{0} %Eb".format(CCNAMES[cc].lower()))
            else:
                add("Scc",cid("S"+CCNAMES[cc],dst),[(0x50C0 | (cc << 8) | dm,df)],
                    eaaddress(dst,"ry","b") + ["_R8(ea);","_W8(ea,({0}) ? 0xFF : 0x00);".format(CONDITIONS[cc])],
                    8 + eacycles(dst,"b"),"s{0} %Eb".format(CCNAMES[cc].lower()))

# *******************************************************************************************
#
#                                   Shifts and rotates
#
# *******************************************************************************************

SHIFTS = [ ("AS","ASR","ASL"),("LS","LSR","LSL"),("ROX","ROXR","ROXL"),("RO","ROR","ROL") ]

def genshifts():
    for kind,(prefix,right,left) in enumerate(SHIFTS):
        for direction,op in ((0,right),(1,left)):
            for size in "bwl":
                b = bits(size)
                m = "" if size == "l" else " & " + mask(size)
                base = 0xE000 | (direction << 8) | (sizebits(size) << 6) | (kind << 3)
                add(op+"."+size,cid(op,size,"imm"),[(base,0x0E07)],
                    ["cnt = (((op >> 9) & 7) == 0) ? 8 : ((op >> 9) & 7);",
                     "res = _{0}(DREG(ry){1},cnt,{2});".format(op,m,b)] + eawrite("Dn","ry",size,"res") +
                    ["CYC({0} + 2 * cnt);".format(8 if size == "l" else 6)],None,"{0}.{1} %q9,%Dy".format(op.lower(),size))
                add(op+"."+size,cid(op,size,"reg"),[(base | 0x20,0x0E07)],
                    ["cnt = DREG(rx) & 63;",
                     "res = _{0}(DREG(ry){1},cnt,{2});".format(op,m,b)] + eawrite("Dn","ry",size,"res") +
                    ["CYC({0} + 2 * cnt);".format(8 if size == "l" else 6)],None,"{0}.{1} %Dx,%Dy".format(op.lower(),size))
            for dst in MEMALT:
                dm,df = eafield(dst)
                add(op+".w",cid(op,"mem",dst),[(0xE0C0 | (kind << 9) | (direction << 8) | dm,df)],
                    eaaddress(dst,"ry","w") + ["dst = {0};".format(rd("w","ea",calc(dst,"w"))),"res = _{0}(dst,1,16);".format(op),wr("w","ea","res",calc(dst,"w"))],
                    8 + eacycles(dst,"w"),"{0}.w %Ew".format(op.lower()))

# *******************************************************************************************
#
#                                   Bit operations
#
# *******************************************************************************************

BITOPS = [ ("BTST",""),("BCHG","^"),("BCLR","&~"),("BSET","|") ]

def bitop(op,sym,target,width):                                                 # bit in src, target in dst
    lines = ["src = 1u << (src & {0});".format(width - 1),"cpu68k.z = (dst & src) == 0;"]
    if sym == "^":
        lines += ["res = dst ^ src;"]
    elif sym == "&~":
        lines += ["res = dst & ~src;"]
    elif sym == "|":
        lines += ["res = dst | src;"]
    return lines

def genbits():
    for kind,(op,sym) in enumerate(BITOPS):
        modes = DATA if op == "BTST" else DATAALT
        for dynamic in (True,False):
            for dst in modes:
                if not dynamic and dst == "IMM":                                # BTST #,# is not.
                    continue
                dm,df = eafield(dst)
                if dynamic:
                    match,free = 0x0100 | (kind << 6) | dm,df | (7 << 9)
                    lines = ["src = DREG(rx);"]
                else:
                    match,free = 0x0800 | (kind << 6) | dm,df
                    lines = ["src = _F16() & 0xFF;"]
                if dst == "Dn":
                    lines += ["dst = DREG(ry);"] + bitop(op,sym,"Dn",32)
                    if op != "BTST":
                        lines += ["DREG(ry) = res;"]
                    #
                    #       Register : BTST 6, BCHG and BSET 6 (8 for bits 16-31), BCLR 8 (10).
                    #       The static forms 4 more.
                    #
                    extra = 0 if dynamic else 4
                    if op == "BTST":
                        lines += ["CYC({0});".format(6 + extra)]
                    else:
                        lines += ["CYC(((src & 0xFFFF0000) ? {0} : {1}));".format((10 if op == "BCLR" else 8) + extra,
                                                                                  (8 if op == "BCLR" else 6) + extra)]
                    add(op,cid(op,"dyn" if dynamic else "imm",dst),[(match,free)],lines,None,
                        "{0} {1},%Eb".format(op.lower(),"%Dx" if dynamic else "%Ib"))
                elif dst == "IMM":
                    lines += ["dst = _F16() & 0xFF;"] + bitop(op,sym,"mem",8)
                    add(op,cid(op,"dyn",dst),[(match,free)],lines,10,"{0} %Dx,%Eb".format(op.lower()))
                else:
                    lines += eaaddress(dst,"ry","b") + ["dst = _R8(ea);"] + bitop(op,sym,"mem",8)
                    if op != "BTST":
                        lines += ["_W8(ea,res);"]
                    cycles = (4 if op == "BTST" else 8) + (0 if dynamic else 4) + eacycles(dst,"b")
                    add(op,cid(op,"dyn" if dynamic else "imm",dst),[(match,free)],lines,cycles,
                        "{0} {1},%Eb".format(op.lower(),"%Dx" if dynamic else "%Ib"))
    #
    #       MOVEP
    #
    add("MOVEP.w",cid("MOVEP","w","toreg"),[(0x0108,0x0E07)],
        ["ea = AREG(ry) + (uint32_t)(int32_t)(int16_t)_F16();",
         "DREG(rx) = (DREG(rx) & 0xFFFF0000u) | (_R8(ea) << 8) | _R8(ea + 2);"],16,"movep.w %Py,%Dx")
    add("MOVEP.l",cid("MOVEP","l","toreg"),[(0x0148,0x0E07)],
        ["ea = AREG(ry) + (uint32_t)(int32_t)(int16_t)_F16();",
         "DREG(rx) = (_R8(ea) << 24) | (_R8(ea + 2) << 16) | (_R8(ea + 4) << 8) | _R8(ea + 6);"],24,"movep.l %Py,%Dx")
    add("MOVEP.w",cid("MOVEP","w","tomem"),[(0x0188,0x0E07)],
        ["ea = AREG(ry) + (uint32_t)(int32_t)(int16_t)_F16();",
         "_W8(ea,DREG(rx) >> 8);_W8(ea + 2,DREG(rx));"],16,"movep.w %Dx,%Py")
    add("MOVEP.l",cid("MOVEP","l","tomem"),[(0x01C8,0x0E07)],
        ["ea = AREG(ry) + (uint32_t)(int32_t)(int16_t)_F16();",
         "_W8(ea,DREG(rx) >> 24);_W8(ea + 2,DREG(rx) >> 16);_W8(ea + 4,DREG(rx) >> 8);_W8(ea + 6,DREG(rx));"],24,"movep.l %Dx,%Py")

# *******************************************************************************************
#
#                           Branches, jumps, subroutines, the stack
#
# *******************************************************************************************

LEACYCLES = { "AI":4,"DI":8,"IX":12,"AW":8,"AL":12,"PCDI":8,"PCIX":12 }
PEACYCLES = { "AI":12,"DI":16,"IX":20,"AW":16,"AL":20,"PCDI":16,"PCIX":20 }
JMPCYCLES = { "AI":8,"DI":10,"IX":14,"AW":10,"AL":12,"PCDI":10,"PCIX":14 }
JSRCYCLES = { "AI":16,"DI":18,"IX":22,"AW":18,"AL":20,"PCDI":18,"PCIX":22 }

def genbranches():
    for cc in range(16):
        add("DBcc",cid("DB"+CCNAMES[cc]),[(0x50C8 | (cc << 8),0x0007)],
            ["base = cpu68k.pc;","src = (uint32_t)(int32_t)(int16_t)_F16();",
             "if ({0}) {{ CYC(12); }} else {{".format(CONDITIONS[cc]),
             "    res = (DREG(ry) - 1) & 0xFFFF;DREG(ry) = (DREG(ry) & 0xFFFF0000u) | res;",
             "    if (res != 0xFFFF) { _CPUJump(base + src,2);CYC(10); } else { CYC(14); }",
             "}"],None,"db{0} %Dy,%Jw".format(CCNAMES[cc].lower()))
        if cc == 1:                                                             # BSR
            add("BSR",cid("BSR","b"),[(0x6100,0x00FF)],
                ["base = cpu68k.pc;","_PUSH32(base,2);",
                 "_CPUJump(base + (uint32_t)(int32_t)(int8_t)op,10);"],18,"bsr.s %Jb")
            add("BSR",cid("BSR","w"),[(0x6100,0)],
                ["base = cpu68k.pc;","src = (uint32_t)(int32_t)(int16_t)_F16();","_PUSH32(cpu68k.pc,2);",
                 "_CPUJump(base + src,10);"],18,"bsr %Jw")
            continue
        add("Bcc",cid("B"+CCNAMES[cc],"b"),[(0x6000 | (cc << 8),0x00FF)],
            ["if ({0}) {{ _CPUJump(cpu68k.pc + (uint32_t)(int32_t)(int8_t)op,2);CYC(10); }} else {{ CYC(8); }}".format(CONDITIONS[cc])],
            None,"b{0}.s %Jb".format(BCCNAMES[cc]))
        add("Bcc",cid("B"+CCNAMES[cc],"w"),[(0x6000 | (cc << 8),0)],
            ["base = cpu68k.pc;","src = (uint32_t)(int32_t)(int16_t)_F16();",
             "if ({0}) {{ _CPUJump(base + src,2);CYC(10); }} else {{ CYC(12); }}".format(CONDITIONS[cc])],
            None,"b{0} %Jw".format(BCCNAMES[cc]))
    for mode in CONTROL:
        m,f = eafield(mode)
        addr = eaaddress(mode,"ry","l")
        before = JMPCYCLES[mode] - 8
        add("JMP",cid("JMP",mode),[(0x4EC0 | m,f)],addr + ["_CPUJump(ea,{0});".format(before)],JMPCYCLES[mode],"jmp %El")
        add("JSR",cid("JSR",mode),[(0x4E80 | m,f)],                         # (Checked before the push.)
            addr + ["_CPUCheckJump(ea,{0});".format(before),"_PUSH32(cpu68k.pc,{0});".format(before),"cpu68k.pc = ea;"],JSRCYCLES[mode],"jsr %El")
        add("LEA",cid("LEA",mode),[(0x41C0 | m,f | (7 << 9))],addr + ["AREG(rx) = ea;"],LEACYCLES[mode],"lea %El,%Ax")
        add("PEA",cid("PEA",mode),[(0x4840 | m,f)],addr + ["_PUSH32(ea,{0});".format(PEACYCLES[mode] - 8)],PEACYCLES[mode],"pea %El")
    add("RTS","_RTS",[(0x4E75,0)],["pc = _R32(cpu68k.r[15],0,-2);cpu68k.r[15] += 4;","_CPUJump(pc,8);"],16,"rts")
    add("RTR","_RTR",[(0x4E77,0)],
        ["src = _R16(cpu68k.r[15],0,-2);cpu68k.r[15] += 2;","pc = _R32(cpu68k.r[15],4,-2);cpu68k.r[15] += 4;",
         "CPUSetSR((CPUGetSR() & 0xFF00) | (src & 0xFF));","_CPUJump(pc,12);"],20,"rtr")
    add("RTE","_RTE",[(0x4E73,0)],
        privileged() + ["src = _R16(cpu68k.r[15],0,-2);cpu68k.r[15] += 2;","pc = _R32(cpu68k.r[15],4,-2);cpu68k.r[15] += 4;",
         "CPUSetSR(src);","_CPUJump(pc,12);"],20,"rte")
    add("LINK","_LINK",[(0x4E50,0x0007)],
        ["src = (uint32_t)(int32_t)(int16_t)_F16();","cpu68k.r[15] -= 4;_W32(cpu68k.r[15],AREG(ry),4,-2);",
         "AREG(ry) = cpu68k.r[15];cpu68k.r[15] += src;"],16,"link %Ay,%Iw")
    add("UNLINK","_UNLK",[(0x4E58,0x0007)],
        ["cpu68k.r[15] = AREG(ry);","src = _R32(cpu68k.r[15],0,-2);cpu68k.r[15] += 4;","AREG(ry) = src;"],12,"unlk %Ay")

# *******************************************************************************************
#
#                                   MOVEM
#
# *******************************************************************************************

MOVEMTOMEM = { "AI":8,"PD":8,"DI":12,"IX":14,"AW":12,"AL":16 }
MOVEMTOREG = { "AI":12,"PI":12,"DI":16,"IX":18,"AW":16,"AL":20,"PCDI":16,"PCIX":18 }

def genmovem():
    for size,szbit in (("w",0),("l",1)):
        b = bits(size)
        n = 2 if size == "w" else 4
        per = 4 if size == "w" else 8
        for mode in ["AI","PD","DI","IX","AW","AL"]:
            m,f = eafield(mode)
            lines = ["src = _F16();"]
            if mode == "PD":
                lines += ["ea = AREG(ry);",
                          "for (int i = 0;i < 16;i++) {",
                          "    if (src & (1 << i)) {{ ea -= {0};{1}{2}CYC({3}); }}".format(n,
                              "_PDLONGW(ea,4);" if size == "l" else "",wr(size,"ea","cpu68k.r[15-i]",4),per),
                          "}",
                          "AREG(ry) = ea;"]
            else:
                lines += eaaddress(mode,"ry",size)
                lines += ["for (int i = 0;i < 16;i++) {",
                          "    if (src & (1 << i)) {{ {0}ea += {1};CYC({2}); }}".format(wr(size,"ea","cpu68k.r[i]",4 + calc(mode,size)),n,per),
                          "}"]
            add("MOVEM."+size,cid("MOVEM",size,"tomem",mode),[(0x4880 | (szbit << 6) | m,f)],lines,MOVEMTOMEM[mode],
                "movem.{0} %Km%L{1},%E{0}".format(size,"r" if mode == "PD" else "n"))
        for mode in ["AI","PI","DI","IX","AW","AL","PCDI","PCIX"]:
            m,f = eafield(mode)
            lines = ["src = _F16();"]
            if mode == "PI":                                                    # An error : An has moved on 2.
                lines += ["ea = AREG(ry);","if (src != 0 && (ea & 1)) AREG(ry) += 2;"]
            else:
                lines += eaaddress(mode,"ry",size)
            lines += ["for (int i = 0;i < 16;i++) {",
                      "    if (src & (1 << i)) {{ cpu68k.r[i] = {0};ea += {1};CYC({2}); }}".format(signextend(size,rd(size,"ea",4 + calc(mode,size))),n,per),
                      "}",
                      rd("w","ea",0) + ";"]                                     # (The 68000 reads a word more.)
            if mode == "PI":
                lines += ["AREG(ry) = ea;"]
            add("MOVEM."+size,cid("MOVEM",size,"toreg",mode),[(0x4C80 | (szbit << 6) | m,f)],lines,MOVEMTOREG[mode],
                "movem.{0} %Km%E{0},%Ln".format(size))

# *******************************************************************************************
#
#                                   Everything else
#
# *******************************************************************************************

def genmisc():
    add("SWAP","_SWAP",[(0x4840,0x0007)],["DREG(ry) = (DREG(ry) >> 16) | (DREG(ry) << 16);","_LOGIC32(DREG(ry));"],4,"swap %Dy")
    add("EXT.w","_EXTW",[(0x4880,0x0007)],
        ["res = (uint32_t)(int32_t)(int8_t)DREG(ry) & 0xFFFF;","DREG(ry) = (DREG(ry) & 0xFFFF0000u) | res;","_LOGIC16(res);"],4,"ext.w %Dy")
    add("EXT.l","_EXTL",[(0x48C0,0x0007)],["DREG(ry) = (uint32_t)(int32_t)(int16_t)DREG(ry);","_LOGIC32(DREG(ry));"],4,"ext.l %Dy")
    add("EXG","_EXG_DD",[(0xC140,0x0E07)],["src = DREG(rx);DREG(rx) = DREG(ry);DREG(ry) = src;"],6,"exg %Dx,%Dy")
    add("EXG","_EXG_AA",[(0xC148,0x0E07)],["src = AREG(rx);AREG(rx) = AREG(ry);AREG(ry) = src;"],6,"exg %Ax,%Ay")
    add("EXG","_EXG_DA",[(0xC188,0x0E07)],["src = DREG(rx);DREG(rx) = AREG(ry);AREG(ry) = src;"],6,"exg %Dx,%Ay")
    add("NOP","_NOP",[(0x4E71,0)],[],4,"nop")
    add("RESET","_RESET",[(0x4E70,0)],privileged() + ["CPU_RESET_DEVICES();"],132,"reset")
    add("STOP","_STOP",[(0x4E72,0)],privileged() + ["src = _F16();","CPUSetSR(src);","cpu68k.stopped = true;"],4,"stop %Iw")
    add("TRAPV","_TRAPV",[(0x4E76,0)],["if (cpu68k.v) { _CPUException(7,cpu68k.pc);CYC(34); } else { CYC(4); }"],None,"trapv")
    add("TRAP","_TRAP",[(0x4E40,0x000F)],["_CPUException(32 + (op & 15),cpu68k.pc);"],34,"trap %Tv")
    add("MOVEtoUSP","_MOVEtoUSP",[(0x4E60,0x0007)],privileged() + ["cpu68k.usp = AREG(ry);"],4,"move %Ay,USP")
    add("MOVEfromUSP","_MOVEfromUSP",[(0x4E68,0x0007)],privileged() + ["AREG(ry) = cpu68k.usp;"],4,"move USP,%Ay")
    for src in DATA:
        sm,sf = eafield(src)
        lines = earead(src,"ry","w","src")
        add("MOVEtoCCR",cid("MOVEtoCCR",src),[(0x44C0 | sm,sf)],
            lines + ["CPUSetSR((CPUGetSR() & 0xFF00) | (src & 0xFF));"],12 + eacycles(src,"w"),"move %Ew,CCR")
        add("MOVEtoSR",cid("MOVEtoSR",src),[(0x46C0 | sm,sf)],privileged() + lines + ["CPUSetSR(src);"],12 + eacycles(src,"w"),"move %Ew,SR")
        add("CHK",cid("CHK",src),[(0x4180 | sm,sf | (7 << 9))],
            lines + ["dst = DREG(rx) & 0xFFFF;",
                     "cpu68k.z = cpu68k.v = cpu68k.c = 0;",
                     "if ((int16_t)dst > (int16_t)src) { cpu68k.n = (dst >> 15) & 1;_CPUException(6,cpu68k.pc);CYC(38); }",
                     "else if ((int16_t)dst < 0) { cpu68k.n = 1;_CPUException(6,cpu68k.pc);CYC(40); }",
                     "else { CYC(10); }"],eacycles(src,"w"),"chk %Ew,%Dx")
    for dst in DATAALT:
        dm,df = eafield(dst)
        if dst == "Dn":
            add("MOVEfromSR",cid("MOVEfromSR",dst),[(0x40C0 | dm,df)],["DREG(ry) = (DREG(ry) & 0xFFFF0000u) | CPUGetSR();"],6,"move SR,%Ew")
        else:
            add("MOVEfromSR",cid("MOVEfromSR",dst),[(0x40C0 | dm,df)],
                eaaddress(dst,"ry","w") + [rd("w","ea",calc(dst,"w")) + ";",wr("w","ea","CPUGetSR()",calc(dst,"w"))],8 + eacycles(dst,"w"),"move SR,%Ew")

# *******************************************************************************************
#
#                                   Writing the files
#
# *******************************************************************************************

HEADER = """// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      {0}
//      Purpose :   {1}
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Generated by scripts/generate.py : don't change it, change that.
//
// *******************************************************************************************
// *******************************************************************************************

"""

def write(includeDir,srcDir):
    with open(os.path.join(includeDir,"cpu_handlers.h"),"w") as h:
        h.write(HEADER.format("cpu_handlers.h","The 68000's instruction handlers (included by cpu_execute.h)."))
        h.write("#pragma once\n\n")
        h.write("//\n//      An illegal opcode : line A ($Axxx) and line F ($Fxxx) have their own vectors. Not traced,\n")
        h.write("//      as it doesn't run.\n//\n")
        h.write("static void _ILLEGAL(uint32_t op) {\n")
        h.write("    int vector = ((op >> 12) == 0xA) ? 10 : ((op >> 12) == 0xF) ? 11 : 4;\n")
        h.write("    _CPUException(vector,cpu68k.pc - 2);\n    _cpuNoTrace = true;\n    CYC(34);\n}\n\n")
        for cname,name,body,dis in handlers:
            h.write("static void {0}(uint32_t op) {{\n".format(cname))
            for line in body:
                h.write("    " + line + "\n")
            h.write("}\n\n")
        h.write("typedef void (*CPUHANDLER)(uint32_t opcode);\n\n")
        h.write("static const CPUHANDLER _cpuHandlers[{0}] = {{\n    _ILLEGAL,\n".format(len(handlers) + 1))
        for cname,name,body,dis in handlers:
            h.write("    {0},\n".format(cname))
        h.write("};\n")
    with open(os.path.join(srcDir,"cpu_patterns.c"),"w") as c:
        c.write(HEADER.format("cpu_patterns.c","The 68000's opcodes : which handler each is, its name, its disassembly."))
        c.write('#include "cpu_module.h"\n#include "cpu_module_local.h"\n\n')
        c.write("const char *const cpuNames[] = {\n")
        for n in names:
            c.write('    "{0}",\n'.format(n))
        c.write("};\n\n")
        c.write("const uint16_t cpuHandlerNames[{0}] = {{\n    0,\n".format(len(handlers) + 1))
        for cname,name,body,dis in handlers:
            c.write("    {0},{1}// {2}\n".format(names.index(name)," " * (6 - len(str(names.index(name)))),cname))
        c.write("};\n\n")
        formats = []
        for cname,name,body,dis in handlers:
            if dis not in formats:
                formats.append(dis)
        c.write("const char *const cpuFormats[] = {\n")
        for f in formats:
            c.write('    "{0}",\n'.format(f))
        c.write("};\n\n")
        c.write("const uint16_t cpuHandlerFormats[{0}] = {{\n    0,\n".format(len(handlers) + 1))
        for cname,name,body,dis in handlers:
            n = formats.index(dis)
            c.write("    {0},{1}// {2}\n".format(n," " * (6 - len(str(n))),cname))
        c.write("};\n\n")
        c.write("const CPUPATTERN cpuPatterns[] = {\n")
        for match,free,handler,name in patterns:
            c.write("    {{ 0x{0:04X},0x{1:04X},{2},{3} }},\n".format(match,free,handler,names.index(name)))
        c.write("};\n\n")
        c.write("const int cpuPatternCount = {0};\n".format(len(patterns)))

genmove()
genarithmetic()
gensingle()
genshifts()
genbits()
genbranches()
genmovem()
genmisc()
write(sys.argv[1],sys.argv[2])
print("{0} handlers, {1} patterns".format(len(handlers),len(patterns)))
