# get-engine.py ROOT PACKAGE...: unpacks Arch packages and what they need into ROOT, each checked against the list.
import os,sys,subprocess,re
D={};P={}
for r in('core','extra'):
  for d in os.listdir('db'+r):
    t=open(f'db{r}/{d}/desc').read();f=dict(re.findall(r'%(\w+)%\n((?:.+\n)+)',t));n=f['NAME'].strip()
    D[n]=(r,f['FILENAME'].strip(),f['SHA256SUM'].strip(),[re.split('[<>=:]',x)[0] for x in f.get('DEPENDS','').split()])
    for p in f.get('PROVIDES','').split(): P.setdefault(re.split('[<>=]',p)[0],n)
ROOT=sys.argv[1];q=sys.argv[2:];s=set()
while q:
  n=q.pop();n=n if n in D else P.get(n)
  if not n or n in s: continue
  s.add(n);q+=D[n][3]
print(len(s),sorted(s))
for n in s:
  r,f,h,_=D[n];o='pk/'+f
  if not os.path.exists(o): subprocess.check_call(['curl','-sSfL','-o',o,f'https://geo.mirror.pkgbuild.com/{r}/os/x86_64/{f}'])
  assert subprocess.check_output(['sha256sum',o]).split()[0].decode()==h,f
  subprocess.check_call(['tar','--zstd','-xf',o,'-C',ROOT,'--exclude=.*'])
