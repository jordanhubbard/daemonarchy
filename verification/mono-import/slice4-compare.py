import sys,os,re,hashlib,subprocess
sys.argv_=sys.argv
pairs,sbin,mbin=sys.argv[1:4]
def norm(p):
    out=subprocess.run(["llvm-objdump","-d","--no-show-raw-insn",p],capture_output=True,text=True).stdout
    r=[]
    for l in out.splitlines():
        if not l.startswith(" "): continue
        l=re.sub(r"^\s*[0-9a-f]+:\s*","",l).split("#")[0]
        l=re.sub(r"<[^>]*>","<S>",l); l=re.sub(r"0x[0-9a-f]+","N",l); l=re.sub(r"\b[0-9a-f]{5,}\b","N",l)
        r.append(re.sub(r"\s+"," ",l.strip()))
    return r
def sha(p): return hashlib.sha256(open(p,"rb").read()).hexdigest()
runs=re.compile(rb"[\x20-\x7e]{4,}")
def strs(p): return [m for m in runs.findall(open(p,"rb").read()) if b"/" not in m]
cnt={"identical":0,"code-identical":0,"script/data path-only":0,"different":0,"missing":0}; rows=[]
for l in open(pairs):
    f=l.rstrip("\n").split("\t")
    if len(f)<5: continue
    sp,mp,n=f[2],f[3],f[4]
    a=os.path.join(sbin,sp,n); b=os.path.join(mbin,mp,n)
    if not(os.path.isfile(a) and os.path.isfile(b)): cnt["missing"]+=1; rows.append("missing\t%s:%s"%(sp,n)); continue
    if sha(a)==sha(b): cnt["identical"]+=1; continue
    head=open(a,"rb").read(4)
    if head==b"\x7fELF":
        if norm(a)==norm(b): cnt["code-identical"]+=1
        else: cnt["different"]+=1; rows.append("different\t%s:%s"%(sp,n))
    else:
        if strs(a)==strs(b): cnt["script/data path-only"]+=1
        else: cnt["different"]+=1; rows.append("different\t%s:%s"%(sp,n))
print(cnt); print("\n".join(sorted(rows)))
