# readme.py: README.md from README.head.md, with version and changelog as they are in the app
import re,sys
m=open('app/AndroidManifest.xml').read();j=open('app/src/org/iterum/ngage/MainActivity.java').read()
v=re.search(r'versionName="([^"]+)"',m)[1];c=re.search(r'versionCode="(\d+)"',m)[1]
b=j[j.index('CHANGES = String.join('):];b=b[b.index('\n')+1:b.index(');\n')]
b=re.sub(r'"\s*\+\s*FAST\s*\+\s*"','FastBoot™ technology',b)
L=[re.sub(r'\\u([0-9a-f]{4})',lambda x:chr(int(x[1],16)),s).replace('\\"','"') for s in re.findall(r'"((?:[^"\\]|\\.)*)"',b)]
o=[]
for s in L:
    if not s:o.append('')
    elif s.startswith('v0'):o.append('### '+s)
    else:o.append('- '+s.lstrip('• ').replace('*','\\*'))
n=open('/tmp/notices.md').read() if len(sys.argv)<2 else open(sys.argv[1]).read()
a=n.index('Copyright 2026 Michael');z=n.index('## Windows executable')
notice='The DSP cores and related parts are ported from [ngage-emu](https://github.com/ngagesdk/ngage-emu), under the MIT licence:\n\n'+'\n'.join('> '+x if x else '>' for x in n[a:z].strip().split('\n'))
t=open('README.head.md').read().replace('@VERSION@','v'+v).replace('@CODE@',c).replace('@NOTICES@',notice)
open('README.md','w').write(t.rstrip()+'\n\n'+re.sub(r'\n{3,}','\n\n','\n'.join(o)).strip()+'\n')
