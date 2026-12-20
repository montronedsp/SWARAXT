# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
from rates import *
import wave,random
audio=root/'audio'
rng=random.Random(931)
def wav(path,y):
    # Quantize once at 24 bits. Re-open and decode all three bytes.
    assert np.isfinite(y).all() and np.max(np.abs(y))<.96
    v=np.rint(y*8388608).astype('<i4')
    b=v.view('u1').reshape(-1,4)[:,:3].tobytes()
    with wave.open(str(path),'wb') as f:
        f.setparams((1,3,fs,0,'NONE','not compressed'));f.writeframes(b)
    with wave.open(str(path),'rb') as f:
        assert (f.getframerate(),f.getsampwidth(),f.getnframes())==(44100,3,len(v))
        a=np.frombuffer(f.readframes(len(v)),np.uint8).reshape(-1,3).astype(np.int32)
        z=(a[:,0]|(a[:,1]<<8)|(a[:,2]<<16))<<8>>8
        assert np.array_equal(v,z)
    return z.astype(float)/8388608
def prep(z):
    z=z.copy()
    z[:220]*=np.linspace(0,1,220);z[-2205:]*=np.linspace(1,0,2205)
    return z
def sendtone(f):
    y=tone(f,1,7500);y[-441:]=np.rint(y[-441:]*np.linspace(1,0,441));return y
def match(name,sources):
    a={k:prep(v) for k,v in sources.items()}
    target=min(.079, .86*min(rms(z)/np.max(abs(z)) for z in a.values()))
    labels=list(a);rng.shuffle(labels)
    path=audio/name;path.mkdir(exist_ok=True)
    records={};files={};levels=[]
    for letter,tag in zip('ABCDE',labels):
        z=a[tag]
        v=wav(path/(letter+'.wav'),z*target/rms(z))
        levels.append(float(db(rms(v))))
        records[letter]=dict(engine=tag,raw_dBFS=float(db(rms(z)/131072)),gain_dB=float(db(target*131072/rms(z))),rms_dBFS=levels[-1],peak_dBFS=float(db(np.max(abs(v)))))
        files[tag]=v
    assert max(levels)-min(levels)<.01
    print(name,'matched',round(levels[0],3),'dBFS, spread',round(max(levels)-min(levels),7))
    return records,files
def demo():
    key={};play=[];index=[];blank=np.zeros(round(.45*fs));elapsed=0
    cases=[('01-Saw-clean',data(1,2.25),6,128,220,120,2,False),
           ('02-CZ-long',data(4,2.55),6,254,220,120,2,False),
           ('03-Noise-FB',data(8,2.4),7,220,212,120,3.8,False),
           ('04-Resonant-Dub',data(10,3.75),8,169,180,120,6.6,False),
           ('05-Flo-3-16',data(12,3.9),14,148,174,120,4,False),
           ('06-Perc-1-12',data(8,2.8),12,132,198,120,3,False),
           ('07-Saw-1-16',data(1),11,150,176,120,3,False),
           ('08-CZ-1-8',data(4),13,172,184,120,3.8,False),
           ('09-997-wet',sendtone(997),6,254,252,120,1.35,True),
           ('10-4000-wet',sendtone(4000),6,254,252,120,1.35,True),
           ('11-Resonant-long-wet',data(10,2.8),6,254,230,120,1.5,True)]
    for name,s,p,x,y,bpm,n,wet in cases:
        inp=tail(s,n)
        outputs={tag:ch[2 if wet else 3] for tag,ch in series(inp,p,x,y,bpm)}
        rec,v=match(name,outputs)
        key[name]=dict(program=p,x=x,y=y,bpm=bpm,delay_ms=params(p,x,bpm)[0]/44.1,wet_only=wet,files=rec)
        if name[:2] in ('02','03','04','11'):
            for tag in ('91430','91431','double'):
                index.append('%05.2f s  %s  %s'%(elapsed,name,tag))
                play.extend((v[tag],blank))
                elapsed+=(len(v[tag])+len(blank))/fs
    s=tail(data(4,2.75),1.5)
    variants={'91431':render(new,s,6,254)[:,2]*4.}
    for m in (2,3,4,5):variants[str(fs//m)+' Hz offline']=dc(recon(s+reduced(s,m)))-dc(recon(s))
    key['12-Rates-CZ-wet']=match('12-Rates-CZ-wet',variants)[0]
    wav(audio/'Play-first.wav',np.concatenate(play))
    (audio/'Reveal.json').write_text(json.dumps(key,indent=2)+'\n')
    (audio/'Play-first.txt').write_text('\n'.join(index)+'\n')
    print('PASS 38 blinded files plus reel, 24-bit PCM verified, reel',elapsed,'s')
if __name__=='__main__':demo()
