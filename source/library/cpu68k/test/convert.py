#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      convert.py
#       Purpose :   The SingleStepTests 680x0 tests, from JSON to lines the harness reads.
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 convert.py <tests directory> <map file> <output directory>
#
#       Each <name>.json.gz becomes <name>.txt : for each test four lines,
#
#           T <A if it is an address error, else -> <the test's name>
#           I d0-d7 a0-a6 usp ssp sr pc prefetch0 prefetch1 <count> (address value)...
#           F the same, after the instruction
#           C <cycles>
#
#       and the opcode map becomes map.txt : <opcode> <instruction name, or None>.
#
# *******************************************************************************************
# *******************************************************************************************

import gzip,json,os,sys

REGISTERS = ["d0","d1","d2","d3","d4","d5","d6","d7","a0","a1","a2","a3","a4","a5","a6","usp","ssp","sr","pc"]

def state(s):
    values = [s[r] for r in REGISTERS] + s["prefetch"] + [len(s["ram"])]
    for address,value in s["ram"]:
        values += [address,value]
    return " ".join(str(v) for v in values)

def addressError(test):                                                         # Vector 3 read
    return any(t[0] == "r" and t[3] in (12,14) and t[2] in (5,6) for t in test["transactions"])

source,mapFile,output = sys.argv[1:4]
os.makedirs(output,exist_ok = True)
for name in sorted(os.listdir(source)):
    if not name.endswith(".json.gz"):
        continue
    target = os.path.join(output,name.replace(".json.gz",".txt"))
    if os.path.exists(target):
        continue
    tests = json.load(gzip.open(os.path.join(source,name)))
    with open(target + ".new","w") as f:
        for t in tests:
            f.write("T {0} {1}\n".format("A" if addressError(t) else "-",t["name"]))
            f.write("I " + state(t["initial"]) + "\n")
            f.write("F " + state(t["final"]) + "\n")
            f.write("C {0}\n".format(t["length"]))
    os.rename(target + ".new",target)
    print(name)
target = os.path.join(output,"map.txt")
if not os.path.exists(target):
    opcodes = json.load(open(mapFile))
    with open(target,"w") as f:
        for opcode in sorted(opcodes):
            f.write("{0} {1}\n".format(opcode,opcodes[opcode].split(" ")[0]))
