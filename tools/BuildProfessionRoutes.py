"""Build the optional team-outfit condition from stock condition and outfit graphs.

Use active ResourceTool extracts. candidates.tsv lists templates that reference
StateControl, EnableConditions and ZHeroKeywordCondition. libraries.tsv lists
the templates that directly reference the native outfit kit. All paths in
these two inventories are archive basenames. Generated patches contain deltas.
"""
import argparse
import copy
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import uuid

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckTalkPrompts import find_templates, load_asset
from CheckTalkSetters import local
from CheckStoryRoutes import CONTROL, PLAIN, CONDITIONAL
from CheckStoryTerminals import fields
from CheckStoryAssets import dependencies

ROOT = Path(__file__).resolve().parents[1]
ENABLE, HERO = "00EB5D7E57CE2133", "0087B0B5DD3D9D67"
DRAMA = "0099AE0E12BFC050"
OBJECTIVE = "00A55B7C2269E21C"
KITS = {"0013E1A8723A5817", "00FC774FEA55C5E6"}


def inventory(folder, name):
    return [line.split("\t") for line in (folder / name).read_text().splitlines()]


def identifier(*parts):
    return hashlib.blake2b("/".join(parts).encode(), digest_size=8, person=b"WOC profession").hexdigest()


def role_requirement(g, types, parts):
    root = g["rootEntityIndex"]
    if types.count("0050B8733BCE1DEB") != 1:
        return False
    i = types.index("0050B8733BCE1DEB")
    kw = local(fields(parts[i]).get("m_rKeywordProfession"), len(parts))
    if kw is None or types[kw] != "001E5B4441A2D74B":
        return False
    data = fields(parts[kw])
    return (bool(data.get("m_sKeyword")) and local(data.get("m_rHolder"), len(parts)) == root
            and {"entityID": kw, "sAliasName": "m_aHolders", "sPropertyName": "m_aHolders"}
            in g["subEntities"][root]["propertyAliases"])


def routes(g, types, parts):
    size = len(parts)
    data = [fields(p) for p in parts]
    for i, t in enumerate(types):
        if t != CONTROL:
            continue
        states = [local(v, size) for v in data[i].get("m_States", [])]
        if len(set(states)) != len(states) or len(states) < 2 or any(
                n is None or types[n] not in {PLAIN, CONDITIONAL} for n in states):
            continue
        gate = local(data[i].get("m_rEnableCondition"), size)
        if gate is None or types[gate] != ENABLE:
            continue
        inputs = data[gate].get("m_aValues", [])
        if len(inputs) != 1 or data[gate].get("m_eEvaluation", "ALL") != "ALL":
            continue
        cond = local(inputs[0], size)
        if cond is None or types[cond] != HERO:
            continue
        rule = data[cond]
        if set(rule) - {"m_rRequirements", "m_bUseInventory", "m_eEvaluation"} or rule.get("m_bUseInventory") or rule.get("m_eEvaluation", "ALL") != "ALL":
            continue
        req = local(rule.get("m_rRequirements"), size)
        if req is None or data[req]:
            continue
        yield gate, types[req], i


def outfit_map(folder, metadata, roles):
    found = {r: set() for r in roles}
    for key, _ in inventory(folder, "libraries.tsv"):
        _, types, parts = load_asset(folder, metadata, key)
        for i, role in enumerate(types):
            if role not in found:
                continue
            for ref in fields(parts[i]).get("m_aHolders", []):
                n = local(ref, len(parts))
                if n is None or types[n] not in KITS:
                    continue
                kit = fields(parts[n])
                if not kit.get("m_bHeroDisguiseAvailable") or kit.get("m_bIsHitmanSuit"):
                    continue
                v = kit["m_sId"]
                tail = bytes(v["_" + letter] for letter in "fghijk")
                found[role].add(str(uuid.UUID(fields=(
                    v["_a"], v["_b"], v["_c"], v["_d"], v["_e"], int.from_bytes(tail, "big")))))
    return found


def emit_patch(folder, metadata, tools, output, key, archive, changes, *, stage_conditions=False, edit_entities=None):
    g, types, parts = load_asset(folder, metadata, key)
    nodes = g["subEntities"]
    ids = [f"{n['entityId']:016x}" for n in nodes]
    bp = dependencies(metadata[key])[json.loads((folder / (key+".TEMP.json")).read_bytes())["blueprintIndexInResourceHeader"]]
    chunk = re.fullmatch(r"(chunk\d+)(?:patch\d+)?\.rpkg", archive).group(1)
    target = output / "content" / chunk / (key+".entity.patch.json")
    target.parent.mkdir(parents=True, exist_ok=True)
    records = []
    with tempfile.TemporaryDirectory() as name:
        tmp = Path(name)
        def run(tool, *args):
            p = subprocess.run([tools / tool, *args], cwd=tmp, capture_output=True)
            if p.returncode:
                raise RuntimeError((p.stderr + p.stdout).decode(errors="replace")[-2000:])
        def meta(file):
            shutil.copyfile(file, tmp / file.name)
            run("rpkg-cli.exe", "-hash_meta_to_json", file.name)
            return file.name + ".JSON"
        def convert(f, fm, b, bm, out):
            run("quickentity-rs.exe", "entity", "convert", "-i", f, "-j", fm, "-k", b, "-l", bm, "-o", out, "--lossless")
        convert(folder / (key+".TEMP.json"), meta(metadata[key]), folder / (bp+".TBLU.json"),
                meta(next(folder.rglob(bp+".TBLU.meta"))), "base.json")
        stock = json.loads((tmp/"base.json").read_bytes())
        changed = copy.deepcopy(stock)
        entities = changed["entities"]
        sample = json.loads(next((ROOT/"content/PhysicalHandIns/content").rglob("*.entity.patch.json")).read_bytes())
        extra_bindings = []
        for (gate, role), owners in sorted(changes.items()):
            flag, either = [identifier(key, ids[gate], x) for x in ("wearer", "either")]
            assert flag not in entities and either not in entities and flag != either
            a, b = [copy.deepcopy(op["AddEntity"][1]) for op in sample["patch"][:2]]
            a.update(name="WOC peer profession", parent=entities[ids[gate]]["parent"])
            b.update(name="WOC team profession", parent=a["parent"])
            a["properties"]["m_bValue"]["value"] = False
            b["properties"]["m_eEvaluation"]["value"] = "ANY"
            b["properties"]["m_aValues"]["value"] = [ids[gate], flag]
            entities[flag], entities[either] = a, b
            if stage_conditions:
                # The native keyword condition is an evaluable interface. Poll its
                # actual result, including hidden inventory and per-hand rules.
                observer = identifier(key, ids[gate], "observer")
                poll = identifier(key, ids[gate], "poll")
                assert not {observer, poll} & entities.keys() and observer != poll
                latch = copy.deepcopy(a)
                latch["name"] = "WOC local condition result"
                entities[observer] = latch
                prefix = "[assembly:/_pro/design/logic/valuebool.template?/valuebool_poll.entitytemplate].pc_"
                entities[poll] = dict(parent=a["parent"], name="WOC query local condition",
                    factory=prefix+"entitytype", blueprint=prefix+"entityblueprint",
                    properties={"m_rValueEntity": {"type":"SEntityTemplateReference", "value":ids[gate]}},
                    events={"PollTrue":{"SetTrue":[observer]}, "PollFalse":{"SetFalse":[observer]}})
                extra_bindings.append((ids[g["rootEntityIndex"]], flag, either, ids[gate], observer, poll,
                                       tuple(ids[i] for i in owners)))
            for i in owners:
                if key == OBJECTIVE or stage_conditions:
                    field = entities[ids[i]]["properties"]["Completed"]
                    assert field["value"] == [ids[gate]]
                    field["value"] = [either]
                else:
                    field = entities[ids[i]]["properties"]["m_rEnableCondition"]
                    assert field["value"] == ids[gate]
                    field["value"] = either
            for i, t in enumerate(types):
                if stage_conditions or t != DRAMA:
                    continue
                f = entities[ids[i]].get("properties", {}).get("m_EnableConditions", {})
                if ids[gate] in f.get("value", []):
                    f["value"] = [either if v == ids[gate] else v for v in f["value"]]
            records.append((ids[g["rootEntityIndex"]], flag, either, ids[gate], role))
        verify_edit = edit_entities(entities) if edit_entities else None
        (tmp/"changed.json").write_text(json.dumps(changed, ensure_ascii=False), encoding="utf-8")
        run("quickentity-rs.exe", "patch", "generate", "-i", "base.json", "-j", "changed.json", "-o", "patch.json", "--format-fix")
        patch = json.loads((tmp/"patch.json").read_bytes())
        assert all(set(op) <= {"AddEntity", "SubEntityOperation"} for op in patch["patch"])
        if edit_entities:
            # The stock diff tool may anchor an insertion on another replaced
            # entry. Insert each replacement beside its own still-present input.
            for op in patch["patch"]:
                if "SubEntityOperation" not in op: continue
                node, change = op["SubEntityOperation"]
                array = change.get("PatchArrayPropertyValue")
                if not array or array[0] != "m_aValues": continue
                previous = stock["entities"][node]["properties"][array[0]]["value"]
                wanted = entities[node]["properties"][array[0]]["value"]
                if len(previous) != len(wanted): continue
                updates = []
                for old, new in zip(previous,wanted):
                    if old == new: continue
                    if previous.count(old) != 1 or new in previous:
                        raise ValueError(f"Ambiguous input replacement on {node}")
                    updates.extend(({"AddItemBefore":[old,new]}, {"RemoveItemByValue":old}))
                array[1] = updates
            (tmp/"patch.json").write_text(json.dumps(patch),encoding="utf-8")
        run("quickentity-rs.exe", "patch", "apply", "-i", "base.json", "-j", "patch.json", "-o", "applied.json")
        # QuickEntity normalizes metadata on patch apply. Compare against an
        # empty patch on the independently edited graph, including every entity.
        (tmp/"empty.json").write_text(json.dumps(dict(patch, patch=[])))
        run("quickentity-rs.exe", "patch", "apply", "-i", "changed.json", "-j", "empty.json", "-o", "expected.json")
        assert json.loads((tmp/"applied.json").read_bytes()) == json.loads((tmp/"expected.json").read_bytes())
        run("quickentity-rs.exe", "entity", "generate", "-i", "applied.json", "-o", "f.json","-p","fm.json","-q","b.json","-r","bm.json")
        for t, prefix in (("TEMP","f"),("TBLU","b")):
            run("ResourceTool.exe","HM3","generate",t,prefix+".json",prefix+".bin")
            run("ResourceTool.exe","HM3","convert",t,prefix+".bin",prefix+"2.json")
        convert("f2.json","fm.json","b2.json","bm.json","decoded.json")
        decoded = json.loads((tmp/"decoded.json").read_bytes())["entities"]
        for _, flag, either, gate, _ in records:
            assert decoded[flag]["properties"]["m_bValue"]["value"] is False
            assert decoded[either]["properties"]["m_aValues"]["value"] == [gate,flag]
            assert decoded[either]["properties"]["m_eEvaluation"]["value"] == "ANY"
        for i in range(len(ids)):
            for field in ("m_rEnableCondition","m_EnableConditions","Completed"):
                p = entities[ids[i]].get("properties",{}).get(field)
                if p and p != stock["entities"][ids[i]].get("properties",{}).get(field):
                    assert decoded[ids[i]]["properties"][field]["value"] == p["value"]
        for _, _, _, source, observer, poll, owners in extra_bindings:
            assert decoded[poll]["properties"]["m_rValueEntity"]["value"] == source
            assert decoded[poll]["events"] == entities[poll]["events"]
            assert decoded[observer]["properties"]["m_bValue"]["value"] is False
        if verify_edit:
            verify_edit(decoded)
        target.write_text(json.dumps(patch, indent=2, ensure_ascii=False)+"\n", encoding="utf-8")
    print(f"PASS {key} {archive}: full normalized graph and native TEMP/TBLU round trip", flush=True)
    return extra_bindings if stage_conditions else records


def objective_slots(folder, metadata):
    graph, types, parts = load_asset(folder, metadata, OBJECTIVE)
    nodes = graph["subEntities"]
    i = next(i for i, t in enumerate(types) if t == HERO)
    step = next(i for i, t in enumerate(types) if t == "00D8783FBF1D06A4")
    values = fields(parts[step])["Completed"]
    assert len(values)==1 and local(values[0],len(nodes))==i
    root = nodes[graph["rootEntityIndex"]]
    for name in ("m_rRequirements","m_eEvaluation"):
        assert {"entityID":i,"sAliasName":name,"sPropertyName":name} in root["propertyAliases"]
    return {(i, "0000000000000000"):[step]}


def build(folder, kits, tools, output, header, objectives, runtime=None, placements=None):
    metas = [{p.name[:16]:p for p in d.rglob("*.TEMP.meta")} for d in (folder, kits)]
    candidates = inventory(folder,"candidates.tsv")
    if runtime:
        by_type = {t:set(find_templates(runtime,t)) for t in (CONTROL,ENABLE,HERO,OBJECTIVE,*sorted(KITS))}
        assert by_type[CONTROL] & by_type[ENABLE] & by_type[HERO] == set(map(tuple,candidates))
        assert by_type[OBJECTIVE] == set(map(tuple,inventory(objectives,"candidates.tsv")))
        assert set.union(*(by_type[t] for t in KITS)) == set(map(tuple,inventory(kits,"libraries.tsv")))
        print("PASS extracted inventories match active archive dependencies.", flush=True)
    wanted = {}
    verified = {}
    for key, archive in candidates:
        graph, types, parts = load_asset(folder, metas[0], key)
        for gate, role, owner in routes(graph, types, parts):
            if role not in verified:
                verified[role] = role in metas[1] and role_requirement(*load_asset(kits, metas[1], role))
            if verified[role]:
                wanted.setdefault((key,archive),{}).setdefault((gate,role),[]).append(owner)
    outfits = outfit_map(kits, metas[1], {r for r in verified if verified[r]})
    records = []
    for (key, archive), changes in sorted(wanted.items()):
        valid = {pair: owners for pair, owners in changes.items() if outfits[pair[1]]}
        if valid:
            records.extend(emit_patch(folder, metas[0], tools, output, key, archive, valid))
    if not records:
        raise ValueError("No compatible team profession graph was found")
    meta = {p.name[:16]:p for p in objectives.rglob("*.TEMP.meta")}
    archive, = {p.name + ".rpkg" for p in meta[OBJECTIVE].parents if re.fullmatch(r"chunk\d+(?:patch\d+)?",p.name,re.I)}
    probed = emit_patch(objectives,meta,tools,output,OBJECTIVE,archive,objective_slots(objectives,meta),stage_conditions=True)
    rows = []
    missions = inventory(objectives,"candidates.tsv")
    for template, source in missions:
        graph, types, parts = load_asset(objectives,meta,template)
        for i, t in enumerate(types):
            if t != OBJECTIVE:
                continue
            node = graph["subEntities"][i]
            rows.append((template, source, f"{node['entityId']:016X}", node["entityName"],
                         fields(parts[i]).get("m_eEvaluation","ALL"), "IMPLEMENTED — NOT TESTED"))
    if placements:
        with placements.open("w",encoding="utf-8",newline="") as stream:
            writer = csv.writer(stream,delimiter="\t",lineterminator="\n")
            writer.writerow(("mission_template","active_archive","placement","name","native_evaluation","paired_game"))
            writer.writerows(rows)
    print(f"PASS {len(rows)} stock outfit objective placements in {len(missions)} active templates.", flush=True)
    lines = ["// Generated by tools/BuildProfessionRoutes.py from stock role and outfit links.",
             "constexpr ProfessionBinding kProfessionBindings[] = {"]
    lines += [f"    {{0x{root}ull, 0x{f}ull, 0x{e}ull, 0x{g}ull, 0x{r}ull}}," for root,f,e,g,r in sorted(records)]
    for root, flag, team, gate, observer, poll, (owner,) in probed:
        lines.append("    {" + ", ".join("0x"+x+"ull" for x in
                                         (root, flag, team, gate, "0", observer, poll, owner)) + "},")
    lines += ["};","constexpr ProfessionKit kProfessionKits[] = {"]
    lines += [f'    {{0x{r}ull, "{kit}"}},' for r in sorted(outfits) for kit in sorted(outfits[r])]
    header.write_text("\n".join(lines+["};",""]), encoding="utf-8")
    print(f"PASS {len(candidates)} route candidate templates, {len(records)} gated route and one generic objective, "
          f"{sum(map(len,outfits.values()))} eligible role/kit pairs in {len(inventory(kits,'libraries.tsv'))} outfit libraries.")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("mission_assets","outfit_assets","tools","output","header","objectives"):
        cli.add_argument(name, type=Path)
    cli.add_argument("--runtime",type=Path,help="Verify all three extraction inventories against installed archives")
    cli.add_argument("--placements",type=Path,help="Write the per-instance native test matrix")
    args = cli.parse_args()
    build(*(p.resolve() if p else None for p in vars(args).values()))
