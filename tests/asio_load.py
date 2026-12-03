"""Compile the pinned backend's loader against a driver declining its private selector."""
from pathlib import Path
import subprocess
import sys
import tempfile

source = Path(sys.argv[1]).read_text()
start = source.index("static cwASIOError cwASIOLoad(")
end = source.index("static cwASIOError cwASIOExit(", start)
fixture = """
#include <stdio.h>
#include <stdlib.h>
typedef long cwASIOError;
enum { ASE_OK, ASE_NoMemory, ASE_InvalidParameter, ASE_SUCCESS, kcwASIOsetInstanceName };
struct Driver;
struct Vtable { long (*future)(struct Driver*, long, void*); };
struct Driver { struct Vtable* lpVtbl; };
static long response;
static long future(struct Driver* d, long op, void* p){return response;}
static struct Vtable methods={future};
static struct Driver instance={&methods}, *theAsioDriver;
static long cwASIOload(const char* key,struct Driver** out){*out=&instance;return 0;}
static void cwASIOunload(struct Driver* d){}
"""
test = """
int main(void){
    for(int repeat=0;repeat<2;++repeat){
        response=repeat ? ASE_SUCCESS : ASE_InvalidParameter;
        if(cwASIOLoad("Test","id")!=ASE_OK || theAsioDriver!=&instance)return 1;
        if(cwASIOUnload()!=ASE_OK || theAsioDriver)return 2;
    }
    puts("PASS: optional selector refused/accepted and both drivers released.");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p = Path(d)
    (p / "test.c").write_text(fixture + source[start:end] + test)
    subprocess.run(["gcc", "test.c", "-o", "test.exe"], cwd=p, check=True)
    subprocess.run([p / "test.exe"], cwd=p, check=True)
