#!/usr/bin/env python3
# Builds web/index.html from web/page.html, web/engine.js and web/data.json.
import sys,os
w=sys.argv[1] if len(sys.argv)>1 else os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','web')
page=open(os.path.join(w,'page.html')).read(); eng=open(os.path.join(w,'engine.js')).read(); data=open(os.path.join(w,'data.json')).read().strip()
assert page.count('/*ENGINE*/')==1 and page.count('/*DATA*/')==1 and page.count('/*FMKNOBS*/')==1
open(os.path.join(w,'index.html'),'w').write(page.replace('/*ENGINE*/',eng.replace('if (typeof module','if (typeof module')).replace('/*DATA*/',data).replace('/*FMKNOBS*/',open(os.path.join(w,'fmknobs.json')).read().strip()))
print('index.html', os.path.getsize(os.path.join(w,'index.html')),'bytes')
