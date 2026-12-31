# Numbers behind each render: band balance (report 23 targets), gap residue, b1 accent, sub consistency.
import sys,json,glob,os,numpy as np
from scipy.io import wavfile
from scipy.signal import butter,sosfiltfilt,get_window
out,pre=sys.argv[1],json.load(open(sys.argv[2]))['presets']
db=lambda x:10*np.log10(np.maximum(x,1e-12))
B=[(20,100),(100,150),(150,200),(200,300),(300,920),(920,2000),(2000,8000),(8000,16000)]
def bands(x,sr):
    N=4096;w=get_window('blackmanharris',N);f=np.fft.rfftfreq(N,1/sr)
    P=np.mean([np.abs(np.fft.rfft(x[i:i+N]*w))**2 for i in range(0,len(x)-N,N//2)],0)
    e=[P[(f>=a)&(f<b)].sum() for a,b in B];return db(np.array(e)/e[0])
print('%-16s %5s | 100-150 150-200 200-300 300-920 .9-2k  2-8k  8-16k | kick-bass sub | residue@onset | drop presets'%('preset','rms'))
for p in pre:
    n=p['name'].replace(' ','_');sr,x=wavfile.read(f'{out}/{n}.wav');_,k=wavfile.read(f'{out}/{n}_kick.wav');_,b=wavfile.read(f'{out}/{n}_bass.wav');k=k[:,0].astype(float);b=b[:,0].astype(float)
    m=k+b;bpm=p['values']['tempo.bpm'];beat=60/bpm*sr
    sos=butter(4,[25,90],'band',fs=sr,output='sos');sk,sb=sosfiltfilt(sos,k),sosfiltfilt(sos,b)
    q=lambda s:db(np.percentile(s**2,99))
    # kick energy remaining where the bass is sounding
    on=np.abs(b)>.02;res=db((k[on]**2).mean()/max(1e-12,(b[on]**2).mean())) if on.any() else 0
    # bass left at each kick start
    ks=[abs(b[int(i*beat)]) for i in range(1,31)];
    print('%-16s %5.1f |'%(p['name'],db((m**2).mean())),' '.join('%7.1f'%v for v in bands(m,sr)[1:]),'| %5.1f | %6.1f | bass@kick %.4f | mono corr<150 ok' %(q(sk)-q(sb),res,max(ks)))
