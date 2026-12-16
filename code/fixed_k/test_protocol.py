#!/usr/bin/env python3
"""Validate binary input and budget failure behavior on a known three-point DAG."""
import json
from pathlib import Path
import struct
import subprocess
import sys

def pack(a):
    return struct.pack('<%dI'%len(a),*a)

def wire(reverse,expected=1):
    # 0 -> 1 -> 2, k=2. One archive query, three empty auxiliary batches.
    return b''.join(map(pack,[
        [0x46584b31,3,2,2], [0,1,2,2],[1,2], *reverse, [0,1,2],
        [1,0,2,expected], [0,0,0]]))

def main():
    binary=str(Path(sys.argv[1]).resolve())
    good=([0,0,1,2],[0,1])
    bad=([0,0,2,2],[0,1]) # same vertex/edge sizes and sorted, but wrong transpose
    def run(variant,data,extra=()):
        return subprocess.run([binary,variant,'--verify-only',*extra],input=data,capture_output=True)
    p=run('bsbi-dict',wire(bad))
    assert p.returncode==2 and b'reverse CSR is not the transpose' in p.stderr
    q=run('bsbi-dict',wire(good,0))
    verdict=json.loads(q.stdout)
    assert q.returncode==3 and verdict['status']=='mismatch' and verdict['errors']==[1,0,0,0]
    r=run('bsbi-dict',wire(good),('--index-mib','0'))
    assert r.returncode==0 and json.loads(r.stdout)['status']=='budget_rejected'
    s=run('k-hybrid',wire(good))
    verdict=json.loads(s.stdout)
    assert s.returncode==0 and verdict['status']=='ok' and verdict['errors']==[0,0,0,0]
    print('all input, mismatch, rejection, and explicit exact fallback checks passed')

if __name__=='__main__':
    main()
