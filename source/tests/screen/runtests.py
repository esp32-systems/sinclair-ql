#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      runtests.py
#       Purpose :   Run the QL tests in source/tests/screen, headless, checking the screen.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 runtests.py [-e <emulator>] [test.txt ...]
#
#       Each test is a text file. A line is typed (with ENTER), and the QL waited for until it is ready
#       again. The lines after it starting "= " must then be in window #1, on the right of the screen, in
#       that order. Spaces at their ends, and how many there are together, don't matter. "#" starts a
#       comment. "! command" runs control.py with that command. After "$ command" the "= " lines must be
#       in what it printed. SuperBASIC is started in monitor mode.
#
#       Each is run with both ROMs, flat out, each on an emulator of its own, all at once. MDV1_ is an
#       empty directory. The ROMs are from build/roms/sinclair-ql. With no tests given, all the .txt files here are
#       run. The exit status is the number that failed.
#
# *******************************************************************************************
# *******************************************************************************************

import sys,os,re,subprocess,time,glob,tempfile
from concurrent.futures import ThreadPoolExecutor

PORT = 6590                                                                     # Not the one that a person's would use
WINDOW = 42                                                                     # The column that #1 starts at
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))

class Test:
    def __init__(self,port): self.port = port

    def Control(self,*args):
        r = subprocess.run([sys.executable,os.path.join(ROOT,"source/scripts/control.py"),"--port","tcp:localhost:{0}".format(self.port),"-t","20"] +
                           list(args),capture_output = True,text = True,timeout = 60)
        if r.returncode != 0: raise RuntimeError("control.py {0} : {1}".format(" ".join(args),(r.stderr or r.stdout).strip()))
        return r.stdout

    def Run(self,fileName):
        failures = []
        lines = [l.rstrip("\n") for l in open(fileName,encoding = "utf-8") if l.strip() != "" and not l.startswith("#")]
        i = 0
        while i < len(lines):
            line = lines[i];i += 1
            expected = []
            while i < len(lines) and lines[i].startswith("= "): expected.append(" ".join(lines[i][2:].split()));i += 1
            if line[:2] in ("! ","$ "): shown = self.Control(*line[2:].split())
            else:
                self.Control("type",line + "\\n");self.Control("ready")
                shown = "\n".join(l[WINDOW:] for l in self.Control("screen").split("\n")) if expected else ""
            shown = [" ".join(l.split()) for l in shown.split("\n")]
            for e in expected:
                if e in shown: shown = shown[shown.index(e) + 1:]
                else: failures.append("after {0!r} : {1!r} isn't shown".format(line,e))
        return failures

def RunAlone(number,job,emulator):
    fileName,rom = job
    test = Test(PORT + number)
    with tempfile.TemporaryDirectory(prefix = "qltests") as storage:
        os.mkdir(os.path.join(storage,"default"))
        process = subprocess.Popen([emulator,"-headless","-storage",storage,"-control",str(test.port),"-speed","0",rom,"-monitor","-mdv1","default"],
                                   stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
        try:
            time.sleep(1)
            if process.poll() is not None: return ["the emulator didn't start"]
            test.Control("ready")
            return test.Run(fileName)
        except (RuntimeError,subprocess.TimeoutExpired) as e: return [str(e)]
        finally:
            process.terminate();process.wait()

def Main(args):
    emulator,tests = os.path.join(ROOT,"build","ql"),[]
    while args:
        a = args.pop(0)
        if a == "-e" and args: emulator = args.pop(0)
        else: tests.append(a)
    jobs = [(t,rom) for t in tests or sorted(glob.glob(os.path.join(HERE,"*.txt"))) for rom in ("-minerva","-js")]
    failed = 0
    with ThreadPoolExecutor(8) as pool:
        for (t,rom),failures in zip(jobs,pool.map(lambda j: RunAlone(j[0],j[1],emulator),enumerate(jobs))):
            print("{0:<20} {1:<8} {2}".format(os.path.basename(t),rom[1:],"FAILED" if failures else "ok"))
            for f in failures: print("    " + f)
            failed += 1 if failures else 0
    print("{0} of {1} passed".format(len(jobs) - failed,len(jobs)))
    sys.exit(failed)

if __name__ == "__main__": Main(sys.argv[1:])
