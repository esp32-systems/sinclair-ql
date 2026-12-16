#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      checkdisassembly.py
#       Purpose :   Checks the disassembler against the SingleStepTests' names and lengths.
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 checkdisassembly.py build/disassembly.txt
#
#       Each line (harness -s) is a test's name (e.g. "d06f [ADD.w (d16, A7), D0] 12"), our
#       disassembly of it, its length, how far the test moved the PC, the SR before, and 1 if
#       the test ends in an address error. The
#       name gives the instruction and the kind of each operand, with its registers : our
#       text is made into the same form (values replaced, as the names have them) and must
#       be the same. The length must be how far the PC moved, unless the instruction can
#       jump or take an exception, the trace bit is set, or there is an address error.
#
# *******************************************************************************************
# *******************************************************************************************

import re,sys

def operands(text):                                                             # Split at commas outside ()
    parts,depth,current = [],0,""
    for c in text:
        if c == "," and depth == 0:
            parts.append(current)
            current = ""
            continue
        depth += { "(":1,")":-1 }.get(c,0)
        current += c
    if current != "":
        parts.append(current)
    return parts

HEX = r"-?\$[0-9A-F]+"

def shape(operand,isMovem):                                                     # Our operand, as the names have it
    if operand in ("SR","CCR","USP"):
        return None
    if isMovem and not operand.startswith(("(","-(")) and "$" not in operand:
        return "#"                                                              # A register list
    for pattern,result in ((r"^[DA][0-7]$",None),(r"^\(A[0-7]\)\+?$",None),(r"^-\(A[0-7]\)$",None),
                           (r"^\(" + HEX + r",(A[0-7]|PC)\)$",r"(d16, \1)"),
                           (r"^\(" + HEX + r",(A[0-7]|PC),[DA][0-7]\.[WL]\)$",r"(d8, \1, Xn)"),
                           (r"^\(" + HEX + r"\)\.W$","(xxx).w"),(r"^\(" + HEX + r"\)\.L$","(xxx).l"),
                           (r"^#.*$","#"),(r"^" + HEX + "$","#")):
        m = re.match(pattern,operand)
        if m:
            return operand if result is None else m.expand(result)
    return "?" + operand

#
#       Our mnemonics for each name in the map (the size must match too, where it has one).
#
CC = ["t","f","hi","ls","cc","cs","ne","eq","vc","vs","pl","mi","ge","lt","gt","le"]
SPECIAL = { "Bcc":["b" + c for c in ["ra"] + CC[2:]],"DBcc":["db" + c for c in CC],"Scc":["s" + c for c in CC],
            "BSR":["bsr"],"MOVE.q":["moveq"],"UNLINK":["unlk"],
            "MOVEtoSR":["move"],"MOVEfromSR":["move"],"MOVEtoCCR":["move"],"MOVEtoUSP":["move"],"MOVEfromUSP":["move"] }

def mnemonicOK(ours,name):
    stem = ours.split(".")[0]
    if "." in name and name != "MOVE.q":
        base,size = name.split(".")
        if not ours.endswith("." + size):
            return False
        base = base.lower()
        return stem in (base,base + "q",base + "i",base + "m") if base in ("add","sub","cmp","and","or","eor") else stem == base
    if name in SPECIAL:
        return stem in SPECIAL[name]
    if name.endswith(("ItoCCR","ItoSR")):
        return stem == name[:name.index("I") + 1].lower()
    return stem == name.lower()

#
#       Those that may not go to the next instruction : flow, and possible exceptions.
#
FLOW = re.compile(r"^(b(ra|sr|hi|ls|cc|cs|ne|eq|vc|vs|pl|mi|ge|lt|gt|le)|db|jmp|jsr|rt[sre]|trap|chk|div[us]|stop|reset|" +
                  r"move(\.w)? .*,SR|move USP|move .*USP|(and|or|eor)i .*SR)")

wrong = 0
counts = { "lines":0,"shape":0,"mnemonic":0,"length":0 }
for line in open(sys.argv[1]):
    name,text,length,moved,sr,addressError = line.rstrip("\n").split("|")
    counts["lines"] += 1
    m = re.match(r"^[0-9a-f]{4} \[(\S+) ?(.*)\] \d+$",name)
    testName,testOperands = m.group(1),[o.strip() for o in m.group(2).split(",") if o.strip() != ""]
    testOperands = [("#" if o == "Q" else o) for o in testOperands]
    testOperands = [o for o in [", ".join(testOperands)] if o != ""]
    mnemonic,_,rest = text.partition(" ")
    ours = [shape(o,mnemonic.startswith("movem")) for o in operands(rest)]
    ours = [o for o in [", ".join(o for o in ours if o is not None)] if o != ""]
    problems = []
    if ours != testOperands:
        problems.append("shape")
    if not mnemonicOK(mnemonic,testName):
        problems.append("mnemonic")
    if int(length) != int(moved) and not FLOW.match(text) and not (int(sr,16) & 0x8000) and addressError == "0":
        problems.append("length")
    for p in problems:
        counts[p] += 1
    if problems and wrong < 30:
        print("{0} : {1} ({2} bytes, moved {3}) : {4}".format(name,text,length,moved,", ".join(problems)))
    if problems:
        wrong += 1
print("Disassembly : {lines} tests, {shape} operands wrong, {mnemonic} mnemonics wrong, {length} lengths wrong".format(**counts))
sys.exit(1 if wrong else 0)
