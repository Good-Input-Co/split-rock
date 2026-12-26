import json,sys,urllib.request,subprocess
repo,tag=sys.argv[1],sys.argv[2]; out=sys.argv[3] if len(sys.argv)>3 else None
g=lambda u,h={}:json.load(urllib.request.urlopen(urllib.request.Request(u,headers=h)))
t=g(f"https://auth.docker.io/token?service=registry.docker.io&scope=repository:{repo}:pull")['token']
H={"Authorization":"Bearer "+t,"Accept":"application/vnd.oci.image.manifest.v1+json,application/vnd.docker.distribution.manifest.v2+json,application/vnd.oci.image.index.v1+json"}
m=g(f"https://registry-1.docker.io/v2/{repo}/manifests/{tag}",H)
for l in m.get('layers',[]): print(l['mediaType'],l['size'],l['digest'])
if out:
  l=max((l for l in m['layers'] if 'weight' in l['mediaType'] or 'gguf' in l['mediaType']),key=lambda l:l['size'])
  subprocess.check_call(["curl","-sSL","--retry","4","-C","-","-H","Authorization: Bearer "+t,"-o",out,"-w","%{http_code} %{speed_download}\n",f"https://registry-1.docker.io/v2/{repo}/blobs/{l['digest']}"])
  h=subprocess.check_output(["sha256sum",out]).split()[0].decode(); print("sha ok" if "sha256:"+h==l['digest'] else "SHA MISMATCH")
