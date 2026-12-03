"""Render identical original plucks through two packaged Windows executables."""
import array
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import wave
import zipfile

rate = 44100
frames = 4 * rate
tones = ["Hallelujah", "Dream Brother", "Change - Intro", "Change", "Afterlife Lead", "Afterlife Rhythm"]
with tempfile.TemporaryDirectory() as work, zipfile.ZipFile("ToneForge-tone-comparison.zip", "w", zipfile.ZIP_DEFLATED) as archive:
    folder = Path(work)
    di = folder / "test-input.wav"
    samples = [0.] * frames
    for start, freq, duration in [(0.05, 98, .51), (.26, 196, .49), (.47, 246.94, .36), (.74, 293.66, .55), (1.36, 73.42, .12), (1.57, 110, .12), (1.83, 293.66, .4)]:
        for i in range(int(duration * rate)):
            t = i / rate
            env = min(t/.002, 1, (duration-t)/.018)*math.exp(-3.5*t)
            samples[int(start*rate)+i] += env*.12*sum(math.sin(2*math.pi*freq*h*t+.12*h)*math.exp(-t*h*1.6)/h for h in range(1,10))
    with wave.open(str(di), "wb") as w:
        w.setparams((1,2,rate,0,"NONE",""))
        w.writeframes(array.array("h",[int(x*32767) for x in samples]).tobytes())
    archive.write(di,di.name)
    report = []
    for tone in tones:
        pair = []
        for exe, version in zip(sys.argv[1:3], ("old","new")):
            preset = "Change" if version=="old" and tone=="Change - Intro" else tone
            path = folder / (tone+"-"+version+".wav")
            subprocess.run([exe,"--render",di,path,preset], check=True, timeout=60)
            data = path.read_bytes()
            # dr_wav produces a RIFF float32 stereo file.
            pos = 12
            while data[pos:pos+4] != b"data":
                size = struct.unpack_from("<I",data,pos+4)[0]
                pos += 8 + size + size%2
            n = struct.unpack_from("<I",data,pos+4)[0]
            mono = array.array("f",data[pos+8:pos+8+n])[::2]
            assert len(mono)==frames and all(math.isfinite(x) for x in mono)
            rms = lambda xs: math.sqrt(sum(x*x for x in xs)/len(xs))
            active = rms(mono[:2*rate])
            assert active > .0001
            tail = rms(mono[round(2.6*rate):3*rate])
            report.append(f"{tone} {version}: late tail / active = {20*math.log10(max(tail,1.e-14)/active):.1f} dB")
            pair.append((mono,active))
        target = min(.085,*(v*.8/max(abs(x) for x in m) for m,v in pair))
        output = folder / (tone+".wav")
        with wave.open(str(output),"wb") as w:
            w.setparams((1,2,rate,0,"NONE",""))
            for mono,active in pair:
                w.writeframes(array.array("h",[round(32767*x*target/active) for x in mono]).tobytes())
        archive.write(output,output.name)
    archive.writestr("README.txt","Same synthetic plucks, level matched: 0-4 s previous, 4-8 s new. Change - Intro compares the previous single Change preset with the new intro.\n"+"\n".join(report))
    print("\n".join(report))
