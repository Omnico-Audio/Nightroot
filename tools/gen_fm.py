#!/usr/bin/env python3
# One list of the FM controls (kfm.*, bfm.*) and of the filter, amp and pitch sections (ksh.*, bsh.*). Writes them into tools/presets.json, Source/FmKnobs.inc and web/fmknobs.json.
# The parameter order must match the enums in Source/dsp/Fm.h and Source/dsp/Shape.h.
import json,os
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..')
co='|'.join(['0.5']+[str(i) for i in range(1,49)]); onoff='Off|On'
G=[ # key,label,lo,hi,default(kick,bass),unit,log,steps,tip
('mix','FM amount',0,1,(0,0),'x',0,None,('Crossfades the kick body from its own sine to the four operators. Click, length and drive still apply.','Crossfades the bass mid layer from saw and growl to the four operators. The sub stays a clean sine.')),
('algo','Algorithm',0,10,(0,0),'',0,'|'.join(str(i) for i in range(1,12)),'How the operators are wired. Operators on the bottom row are heard; the ones above bend the ones below.'),
('tone','Tone',200,20000,(20000,20000),'Hz',1,None,'Weakens modulators above this pitch. Lower is rounder.'),
('time','Time',.25,4,(1,1),'x',1,None,'Stretches every FM envelope at once.'),
('ftype','Filter',0,5,(0,0),'',0,'Off|Low 12|Low 24|High|Band|Notch','Filter on the summed operators.'),
('fcut','Filter cutoff',30,12000,(2000,2000),'Hz',1,None,'Resting cutoff of the FM filter.'),
('freso','Filter reso',0,1,(.1,.1),'x',0,None,'Resonance of the FM filter.'),
('fenv','Filter env',-4,4,(0,0),'oct',0,None,'How far the cutoff starts above or below its resting point.'),
('fdec','Filter decay',5,2000,(80,80),'ms',1,None,'How fast the cutoff returns to its resting point.'),
('lmode','LFO mode',0,2,(2,2),'',0,'Free|Key|Tempo','Free: rate in Hz. Key: rate follows the root note. Tempo: rate in note lengths.'),
('lwave','LFO wave',0,5,(0,0),'',0,'Sine|Triangle|Saw up|Saw down|Square|Random','Shape of the LFO. It restarts with every note.'),
('lhz','LFO rate',.1,2000,(20,20),'Hz',1,None,'Rate in Free and Key mode. High rates act as a fifth operator.'),
('lsync','LFO sync',0,6,(3,3),'',0,'1/4|1/8|1/8T|1/16|1/16T|1/32|1/64','Rate in Tempo mode.'),
('lpitch','LFO pitch',0,24,(0,0),'st',0,None,'How far the LFO bends the operators that have LFO switched on.'),
('ldest','LFO to',0,3,(0,0),'',0,'Off|FM depth|Volume|Filter','A second target for the LFO.'),
('lamt','LFO amount',-1,1,(0,0),'x',0,None,'How far the LFO moves its second target.'),
]
#              A          B          C          D
O=[
('wave','Wave',0,10,((0,0,0,0),)*2,'',0,'Sine|Sine 8 bit|Sine 4 bit|Saw 3|Saw 8|Saw 32|Square 3|Square 8|Square 32|Triangle|Noise','Waveform. The number is how many harmonics it has.'),
('coarse','Coarse',0,48,((1,1,2,3),(1,1,2,3)),'',0,co,'Pitch as a multiple of the note. Whole numbers keep the sound in tune.'),
('fine','Fine',0,1000,((0,)*4,)*2,'',0,None,'Thousandths added to Coarse. Small amounts beat; large amounts sound metallic.'),
('fixed','Fixed',0,1,((0,)*4,)*2,'',0,onoff,'Ignore the note and use Frequency instead.'),
('hz','Frequency',10,8000,((50,200,400,800),)*2,'Hz',1,None,'Pitch when Fixed is on.'),
('level','Level',-60,0,((0,-14,-60,-60),(0,-12,-60,-60)),'dB',0,None,'Loudness of a heard operator, or FM depth of one that bends another.'),
('fb','Feedback',0,1,((0,)*4,)*2,'x',0,None,'The operator bends itself: sine, then saw, then noise.'),
('phase','Phase',0,360,((0,)*4,)*2,'deg',0,None,'Start point of the wave at every note.'),
('att','Attack',.1,2000,((.1,)*4,(.1,)*4),'ms',1,None,'Rise time of this operator.'),
('dec','Decay',1,5000,((300,40,40,40),(200,120,120,120)),'ms',1,None,'Time to fall to Sustain.'),
('sus','Sustain',0,1,((.3,0,0,0),(1,.3,.3,.3)),'x',0,None,'Level held after the decay.'),
('rel','Release',1,1000,((10,10,10,10),(5,5,5,5)),'ms',1,None,'Fade that finishes exactly when the note ends, so the kick never runs into the bass.'),
('loop','Loop',0,7,((0,)*4,)*2,'',0,'Off|Loop|1/8|1/16|1/16T|1/32|1/32T|1/64','Restarts the envelope while the note sounds: when it reaches Sustain, or in time with the beat.'),
('vel','Accent',-1,1,((0,)*4,)*2,'x',0,None,'How much soft and ghost notes, or quiet kicks, turn this operator down. Negative turns it up.'),
('sweep',('Follow sweep','Pitch env'),0,1,((1,1,1,1),(1,1,1,1)),'',0,onoff,("Follow the kick's pitch sweep. Off holds a steady pitch.",'Follow the FM pitch envelope.')),
('lfo','LFO pitch',0,1,((0,)*4,)*2,'',0,onoff,'Let the LFO bend the pitch of this operator.'),
]
# Filter, amp ADSR and pitch envelope: one block for each of kick and bass. Two values = (kick, bass).
S=[
('ftype','Filter type',0,6,(0,0),'',0,('Off|Low 12|Low 24|High 12|High 24|Band|Notch','Original|Low 12|Low 24|High 12|High 24|Band|Notch'),("Filter on the whole kick, click included. The number is the slope in dB per octave.","Original keeps the filter knobs on the Sound page. Any other type replaces them with this section. The sub is never filtered.")),
('fcut','Cutoff',30,18000,(2000,300),'Hz',1,None,'Resting cutoff.'),
('freso','Resonance',0,1,(.1,.2),'x',0,None,'Peak at the cutoff.'),
('ftrack',('Follow sweep','Key follow'),0,1,(0,.5),'x',0,None,("How much the cutoff rides the kick's own pitch sweep.",'How much the cutoff rises with the note.')),
('fvel','Accent',-4,4,(0,0),'oct',0,None,('How much quiet kicks close the filter.','How much soft and ghost notes close the filter.')),
('fenv','Env amount',-6,6,(0,3),'oct',0,None,'How far the envelope moves the cutoff. Negative closes it.'),
('fatt','Attack',.1,1000,(.1,.1),'ms',1,None,'Time for the filter envelope to reach its peak.'),
('fdec','Decay',1,3000,(60,80),'ms',1,None,'Time to fall from the peak to Sustain.'),
('fsus','Sustain',0,1,(0,.1),'x',0,None,'Level the filter envelope holds.'),
('frel','Release',1,1000,(10,10),'ms',1,None,'Return to the resting cutoff. It finishes when the note ends.'),
('aon','Amp shape',0,1,(0,0),'',0,'Original|ADSR',("Original uses Attack, Hold and Tail fall on the Sound page. ADSR replaces them.",'Original uses the preset shape and Sustain on the Sound page. ADSR replaces them.')),
('aatt','Attack',.1,1000,(.1,1),'ms',1,None,'Rise time.'),
('adec','Decay',1,3000,(140,90),'ms',1,None,'Time to fall to Sustain.'),
('asus','Sustain',0,1,(.35,.5),'x',0,None,'Level held until the release.'),
('arel','Release',1,1000,(12,10),'ms',1,None,("Fade at the end. It finishes when the kick must stop, so it never runs into the bass.",'Fade at the end. It finishes before the next note.')),
('pstart','Start',-48,48,(0,0),'st',0,None,("Pitch at the first instant, added to the kick's own sweep.",'Pitch at the first instant, above or below the note.')),
('patt','Attack',.1,1000,(.1,.1),'ms',1,None,'Time from Start to Peak.'),
('ppeak','Peak',-48,48,(0,0),'st',0,None,'Pitch the envelope reaches after Attack.'),
('pdec','Decay',1,3000,(60,60),'ms',1,None,'Time from Peak to Sustain.'),
('psus','Sustain',-24,24,(0,0),'st',0,None,'Pitch held after the decay. 0 is the note itself.'),
('prel','Release',1,1000,(20,20),'ms',1,None,'Time from Sustain to End. It finishes when the note ends.'),
('pend','End',-48,48,(0,0),'st',0,None,'Pitch where the note stops.'),
]
rows=[]   # key,id,label,name,lo,hi,def,unit,log,steps,tip
pick=lambda v,m: v[m] if isinstance(v,tuple) else v
for m,(pre,mod) in enumerate((('kfm','Kick FM'),('bfm','Bass FM'))):
    for k,l,lo,hi,d,u,lg,st,tip in G: rows.append((f'{pre}.{k}',f'{pre}_{k}',l,mod+' '+(l if l!='FM amount' else 'amount'),lo,hi,d[m],u,lg,st,pick(tip,m)))
    for i,c in enumerate('ABCD'):
        for k,l,lo,hi,d,u,lg,st,tip in O: l=pick(l,m); rows.append((f'{pre}.{c.lower()}_{k}',f'{pre}_{c.lower()}_{k}',l,f'{mod} {c} {l}',lo,hi,d[m][i],u,lg,st,pick(tip,m)))
    if m: rows+=[('bfm.pitch','bfm_pitch','Pitch env','Bass FM Pitch env',-48,48,0,'st',0,None,'How far operators with Pitch env on start above or below the note.'),('bfm.ptime','bfm_ptime','Pitch time','Bass FM Pitch time',2,1000,40,'ms',1,None,'How fast the pitch envelope reaches the note.')]
for m,(pre,mod) in enumerate((('ksh','Kick'),('bsh','Bass'))):
    for k,l,lo,hi,d,u,lg,st,tip in S:
        l=pick(l,m); sec={'f':'filter ','a':'amp ','p':'pitch '}[k[0]]; rows.append((f'{pre}.{k}',f'{pre}_{k}',l,mod+' '+(l.lower() if k in('ftype','aon') else sec+l.lower()),lo,hi,d[m],u,lg,pick(st,m),pick(tip,m)))
    if m: rows+=[('bsh.asub','bsh_asub','Sub follows','Bass amp sub follows',0,1,1,'',0,onoff,'On: the ADSR also shapes the sub. Off: only the mid layer.'),('bsh.psub','bsh_psub','Sub follows','Bass pitch sub follows',0,1,0,'',0,onoff,'On: the pitch envelope also bends the sub. Off keeps the low end steady.')]
f=os.path.join(R,'tools/presets.json'); d=json.load(open(f))
for k in [k for k in d['params'] if k[:4] in('kfm.','bfm.','ksh.','bsh.')]: del d['params'][k]
for s in d['styles'].values():
    for k in [k for k in s if k[:4] in('kfm.','bfm.','ksh.','bsh.')]: del s[k]
for r in rows:
    d['params'][r[0]]={'unit':r[7],'min':r[4],'max':r[5],'reports':'fm' if r[0][1:3]=='fm' else 'shape'}
    for s in d['styles'].values(): s[r[0]]=r[6]
json.dump(d,open(f,'w'),indent=1,ensure_ascii=False)
q=lambda s:json.dumps(s,ensure_ascii=False); n=lambda v:('%g'%v if '.' not in '%g'%v else '%gf'%v)
with open(os.path.join(R,'Source/FmKnobs.inc'),'w') as o:
    o.write('// Generated by tools/gen_fm.py. Do not edit.\n')
    for r in rows: o.write(' {%s,%s,p_%s,%s,%s,%s,%s,%s,%s,%s,%s},\n'%(q(r[1]),q(r[3]),r[0].replace('.','_'),n(r[4]),n(r[5]),n(r[6]),q(r[7]),'true' if r[8] else 'false',q(r[10]),q(r[9]) if r[9] else 'nullptr',q(r[2])))
json.dump([[r[1],r[2],r[0].replace('.','_'),r[4],r[5],r[6],r[7],r[8],r[10]]+([r[9].split('|')] if r[9] else []) for r in rows],open(os.path.join(R,'web/fmknobs.json'),'w'),separators=(',',':'),ensure_ascii=False)
print(len(rows),'controls')
