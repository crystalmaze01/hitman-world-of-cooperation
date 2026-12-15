"""Verify deployment order against pristine resources shared by P29 companions."""
import argparse
from itertools import permutations
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies

MISSING=object()


def merge(base, left, right, path=()):
    if base==left or left==right: return right
    if base==right: return left
    if not all(isinstance(v,dict) for v in (base,left,right)):
        raise ValueError(f"Competing writes at {path}")
    merged={}
    for k in set(base)|set(left)|set(right):
        value=merge(base.get(k,MISSING),left.get(k,MISSING),right.get(k,MISSING),path+(k,))
        if value is not MISSING: merged[k]=value
    return merged


def check(assets,tools,content):
    by_key={}
    for path in sorted(content.glob("*/content/*/*.entity.patch.json")):
        variants=by_key.setdefault(path.name[:16],[])
        same=next((p for p in variants if p.parents[2]==path.resolve().parents[2]),None)
        if same:
            if same.read_bytes()!=path.read_bytes():raise ValueError(f"Divergent mount variants for {path.name}")
            continue
        variants.append(path.resolve())
    checked=0
    for key,patches in sorted(by_key.items()):
        if len(patches)<2: continue
        template=assets/(key+".TEMP.json")
        fmeta,=assets.rglob(key+".TEMP.meta")
        bp=dependencies(fmeta)[json.loads(template.read_bytes())["blueprintIndexInResourceHeader"]]
        bmeta,=assets.rglob(bp+".TBLU.meta")
        with TemporaryDirectory() as folder:
            tmp=Path(folder)
            def run(tool,*args):
                subprocess.run([tools/tool,*args],cwd=tmp,capture_output=True,check=True)
            def data(name): return json.loads((tmp/name).read_bytes())
            for p in (fmeta,bmeta):
                shutil.copyfile(p,tmp/p.name)
                run("rpkg-cli.exe","-hash_meta_to_json",p.name)
            def convert(f,fm,b,bm,name):
                run("quickentity-rs.exe","entity","convert","-i",f,"-j",fm,"-k",b,"-l",bm,"-o",name,"--lossless")
            convert(template,fmeta.name+".JSON",assets/(bp+".TBLU.json"),bmeta.name+".JSON","base.json")
            def apply(source,patch,dest):
                run("quickentity-rs.exe","patch","apply","-i",source,"-j",patch,"-o",dest)
            base=data("base.json")["entities"]
            desired=base
            for patch in patches:
                apply("base.json",patch,"single.json")
                desired=merge(base,desired,data("single.json")["entities"])
            for order in permutations(patches):
                source="base.json"
                for i,patch in enumerate(order):
                    dest=f"stage{i}.json"
                    apply(source,patch,dest)
                    source=dest
                assert data(source)["entities"]==desired
                run("quickentity-rs.exe","entity","generate","-i",source,"-o","f.json","-p","fm.json","-q","b.json","-r","bm.json")
                for tag,kind in (("f","TEMP"),("b","TBLU")):
                    run("ResourceTool.exe","HM3","generate",kind,tag+".json",tag+".bin")
                    run("ResourceTool.exe","HM3","convert",kind,tag+".bin",tag+"2.json")
                convert("f2.json","fm.json","b2.json","bm.json","decoded.json")
                decoded=data("decoded.json")["entities"]
                for node in desired:
                    if node in base and base[node]==desired[node]:continue
                    for prop in ("events","inputCopying","properties"):
                        for field,value in desired[node].get(prop,{}).items():
                            if node in base and base[node].get(prop,{}).get(field,MISSING)==value:continue
                            if decoded[node][prop][field]!=value:raise ValueError((key,node,prop,field))
                print("PASS",key," -> ".join(p.parents[2].name for p in order),flush=True)
                checked+=1
    if not checked:raise ValueError("No common mission templates found")
    return checked


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    for name in ("assets","tools","content"):cli.add_argument(name,type=Path)
    args=cli.parse_args()
    print(check(*(p.resolve() for p in vars(args).values())),"composed native round trips")
