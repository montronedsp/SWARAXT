# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
from corpus import *
tests=[];result=[];issues=[]
for x in [0,128,254,255]:
    d,rate,_,_=params(6,x,120)
    for hz in [62,250,997,2000,4000,8000,12000,16000,19000]:
        v=tone(hz,4)
        alias=abs(hz-round(hz/rate)*rate)
        parts=dict(series(v,x=x))
        for ch,point in enumerate(['pre','dac','hp']):
            refsig=parts['double'][ch][-fs*2:]
            refgain=db(band(refsig,hz)/8192)
            for tag in parts:
                z=parts[tag][ch][-fs*2:]
                gain=db(band(z,hz)/8192)
                fold=db(band(z,alias)/8192) if alias!=hz else None
                fft=abs(np.fft.rfft(z*np.hanning(z.size)))*4/(z.size*8192)
                fft[max(0,2*hz-3):2*hz+4]=0
                k=1+int(np.argmax(fft[1:]))
                serr=ser(z,refsig) if tag!='double' else None
                row=dict(x=x,frames=d,old_rate=rate,hz=hz,point=point,engine=tag,
                         gain_dB=gain,error_dB=gain-refgain,old_fold_Hz=alias if fold is not None else None,
                         folded_dB=fold,largest_spur_Hz=k/2,spur_dB=db(fft[k]),SER_dB=serr,
                         mean_codes=np.mean(z),peak_codes=np.max(abs(z)))
                tests.append(row)
                if hz in (997,4000) and tag=='91431' and ch!=2:
                    result.append(row)
                    if abs(gain-refgain)>.25 or (fold is not None and fold>=-75) or serr<=40:issues.append(row)
                if hz in (997,4000) and x==254 and ch!=2:print(tag,point,hz,'desired %.3f fold %.3f SER %s'%(gain,fold,round(serr,2) if serr else '-'))
write('spectrum',tests)
print('Worst desired error %.4f, worst fold %.2f, min SER %.2f'%(max(abs(t['error_dB']) for t in result),max(t['folded_dB'] for t in result if t['folded_dB'] is not None),min(t['SER_dB'] for t in result)))
rows=[]
for amp in [8192,130,33,8,2,1]:
    a=tone(997,3,amp)
    data0=dict(series(a))
    for tag in data0:
        u=data0[tag][0][-fs:];after=data0[tag][2][-fs:]
        rows.append(dict(input_codes=amp,engine=tag,wet_rms=rms(u),peak=np.max(abs(u)),wet_unique=len(set(u)),level_997_dbFS=db(band(u,997)/32768),mean=np.mean(u),postHP_rms=rms(after),SER_pre=ser(u,data0['double'][0][-fs:]) if tag!='double' else None))
write('quiet',rows)
samples=np.arange(2*fs)/fs
inputs={'impulse':np.array([8192]+[0]*4409,dtype=np.int16),
        'sweep':np.rint(7000*sig.chirp(samples,35,2,19500,'logarithmic')).astype(np.int16),
        'multitone':np.rint(sum(1450*np.sin(2*np.pi*f*samples) for f in [109,997,2621,4000,8925])).astype(np.int16),
        'saw':np.rint(6000*sig.sawtooth(2*np.pi*110*samples)).astype(np.int16),
        '997':tone(997,2,6400),'4000':tone(4000,2,6400),
        'saw-bass':data(1,2,4200),'resonant':data(10,2,4200),'perc':data(8,2,4200),'flo':data(12,2,4200),'cz':data(4,2,4200)}
rows=[];clip=0
for p in (6,7,8,11,12,13,14):
    for x,bpm in ([(0,120),(128,120),(254,120),(255,120)] if p<9 else [(112,240),(112,120),(112,40)]):
        for name,a in inputs.items():
            inp=tail(a,3)
            engines=dict(series(inp,p,x,176,bpm))
            for tag,channels in engines.items():
                wet=channels[0];code=wet+inp;clipped=int(sum(np.count_nonzero(code==k) for k in (-32768,32767)))
                if tag=='91431':clip+=clipped
                row=dict(program=p,x=x,y=176,bpm=bpm,ideal_frames=params(p,x,bpm)[0],signal=name,engine=tag,board_rail_hits=clipped,board_in_peak=np.max(abs(code)),first_wet_frame=int(np.argmax(abs(wet)>1e-4)) if np.any(abs(wet)>1e-4) else -1,peak_wet_frame=int(np.argmax(abs(wet))),out_peak_dbFS=db(np.max(abs(channels[3]))/131072))
                for i,label in enumerate(['pre','dac','hp']):
                    z=channels[i]
                    row.update({label+'_rms':rms(z),label+'_mean':np.mean(z),label+'_last500ms_mean':np.mean(z[-fs//2:]),label+'_tail500ms_rms':rms(z[-fs//2:]),label+'_SER':ser(z,engines['double'][i]) if tag!='double' else None})
                rows.append(row)
write('matrix',rows)
print('matrix rows',len(rows),'candidate board rail hits',clip)
out=[]
for p in (6,7,8,11,12,13,14):
    a=tail(np.repeat(np.array([32767,-32768],np.int16),fs),3)
    for tag,ch in series(a,p,255,255,40):
        v=ch[0]+a
        out.append(dict(program=p,engine=tag,fullscale_rail_hits=int(np.sum((v>=32767)|(v<=-32768))),out_peak_dbFS=db(np.max(abs(ch[3]))/131072),max_HP_wet=np.max(abs(ch[2])),last500ms_HP_wet_mean=np.mean(ch[2][-fs//2:])))
write('stress',out)
print('Full-scale stress candidate peak dBFS',max(z['out_peak_dbFS'] for z in out if z['engine']=='91431'))
print('tone gate failures',len(issues))
assert not issues and clip==0
print('PASS spectral and comparison screens')
