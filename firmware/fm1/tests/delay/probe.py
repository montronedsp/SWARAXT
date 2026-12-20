# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
from pathlib import Path
import numpy as np,ctypes as ct,os
root=Path(os.environ['J'])
work=root/'work'
ev=root/'evidence'
fs=44100
def load(tag):
    a=ct.CDLL(str(work/(tag+'.so')))
    a.dly_render.argtypes=[ct.c_int]*4+[ct.c_void_p,ct.c_int,ct.c_void_p]
    a.dly_render.restype=None
    a.dly_params.argtypes=[ct.c_int]*3+[ct.c_void_p]
    a.dly_params.restype=None
    return a
base=load('live')
def params(p,x,bpm):
    r=np.zeros(4,np.int32);base.dly_params(p,x,bpm,r.ctypes.data)
    dur,dec,fb,lp=map(int,r)
    return dur*dec*22491/20000,fs*20000/(dec*22491),fb/256,lp/32768
def render(a,signal,p=6,x=255,y=252,bpm=120):
    signal=np.asarray(signal,np.int16,order='C')
    out=np.empty((len(signal),5),np.int32)
    a.dly_render(p,x,y,bpm,signal.ctypes.data,len(signal),out.ctypes.data)
    return out
def db(x):return 20*np.log10(np.maximum(np.abs(x),1e-12))
def rms(y):return np.sqrt(np.mean(np.asarray(y,dtype=np.float64)**2))
def tone(f,sec=3,amp=8192):return np.rint(amp*np.sin(2*np.pi*f*np.arange(fs*sec)/fs)).astype(np.int16)
def level(y,f):
    w=np.hanning(len(y));return 2*abs(np.dot(y*w,np.exp((-2j*np.pi*f/fs)*np.arange(len(y)))))/sum(w)
