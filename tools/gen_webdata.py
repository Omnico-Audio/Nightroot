#!/usr/bin/env python3
# Turns Source/dsp/PresetData.h into ../web/data.json, so the browser engine reads exactly the numbers the plugin compiles.
import re,json,sys
src=open(sys.argv[1]).read(); out=sys.argv[2]
info=re.findall(r'\{"([^"]+)",([-\d.e+]+),([-\d.e+]+)\}', re.search(r'kPInfo\[kNumP\] = \{(.*?)\};',src).group(1))
num=lambda x: float(x) if ('.' in x or 'e' in x) else int(x)
deg=[int(x) for x in re.search(r'kDegrees\[8\] = \{(.*?)\};',src).group(1).split(',')]
dw=[[num(v) for v in r.split(',')] for r in re.findall(r'\{([^{}]*)\}', re.search(r'kDegreeWeights\[\d+\]\[8\] = \{(.*)\};',src).group(1))]
names=re.findall(r'"([^"]+)"', re.search(r'kStyleNames\[\d+\] = \{(.*?)\};',src).group(1))
pres=[]
for m in re.finditer(r'^\{"(.*?)",(\d+),(\d+),"(.*?)","(.*?)",([-\d.e+]+),\{(.*?)\}\},$',src,re.M):
    pres.append({'name':m.group(1),'style':int(m.group(2)),'row':int(m.group(3)),'home':m.group(4),'turns':m.group(5),'trimDb':num(m.group(6)),'v':[num(v) for v in m.group(7).split(',')]})
d={'keys':[k for k,_,_ in info],'lo':[num(a) for _,a,_ in info],'hi':[num(b) for _,_,b in info],'degrees':deg,'degreeWeights':dw,'styleNames':names,'presets':pres}
assert len(pres)==int(re.search(r'kNumPresets = (\d+)',src).group(1)) and all(len(p['v'])==len(info) for p in pres)
json.dump(d,open(out,'w'),separators=(',',':'))
print(len(info),'params',len(pres),'presets',len(names),'styles')
