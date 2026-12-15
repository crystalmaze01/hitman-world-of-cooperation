// Read a local copy of the active 3.300 pause resource. Ship only the patch.
const fs=require("node:fs"), path=require("node:path"), assert=require("node:assert/strict")
const [base,patcher]=process.argv.slice(2)
const load=file=>JSON.parse(fs.readFileSync(file,"utf8"))
const apply=require(path.resolve(patcher)).applyPatch
for(const lang of ["en","ru","auto"]) {
    const root=path.join(__dirname,"..","NativeMenu",lang,"SMF","WorldOfCooperationPause")
    const manifest=load(path.join(root,"manifest.json"))
    assert.equal(manifest.id,"CrystalMaze.WorldOfCooperation.Pause")
    const patch=load(path.join(root,"content/chunk0/003EAC72BD9402A6.JSON.patch.json"))
    const native=load(base), original=JSON.stringify(native)
    assert.equal(patch.file,"003EAC72BD9402A6")
    assert.equal(patch.patch.length,1)
    assert.equal(patch.patch[0].op,"add")
    assert.deepEqual(apply(native,patch.patch),[null])
    const category=native.children[0].children[0].children[1]
    assert.equal(category.controller,"category")
    const tabs=category.children["$if $not $isludeocloud"].$then
    const [page]=tabs.splice(1,1)
    assert.equal(JSON.stringify(native),original)
    assert(tabs[0].$include.$path.endsWith("pausemenu_maintab.json"))
    assert(tabs[1].$include.$path.endsWith("settings_maintab.json"))
    assert.equal(page.id,"category_woc_pause")
    require("./CheckCoopTiles.cjs")(page,true)
    console.log("PASS",lang,"pause, original branches retained, 6 co-op tiles, 30 cells, no window redirect")
}
