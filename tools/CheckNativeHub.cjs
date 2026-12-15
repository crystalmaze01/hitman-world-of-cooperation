// Pass two locally extracted hub pages. Do not redistribute either input.
const fs = require("node:fs"), vm = require("node:vm"), path = require("node:path")
const assert = require("node:assert/strict")
const [base, online, patcher] = process.argv.slice(2)
const load = name => JSON.parse(fs.readFileSync(name,"utf8"))
const apply = require(path.resolve(patcher)).applyPatch
for (const language of ["en","ru","auto"]) {
    const root = path.join(__dirname,"..","NativeMenu",language)
    const offline = load(base), original = JSON.stringify(offline)
    const patch=load(path.join(root,"SMF/WorldOfCooperationMenu/content/chunk0/006431586DD52311.JSON.patch.json"))
    assert.equal(patch.file,"006431586DD52311")
    assert.deepEqual(apply(offline,patch.patch),[null])
    const tabs=offline.$datacontext.do.children.$mergearrays[3].children.$mergearrays
    const [page]=tabs.splice(1,1)
    assert.equal(original,JSON.stringify(offline))
    require("./CheckCoopTiles.cjs")(page,false)
    const install=vm.runInNewContext(fs.readFileSync(path.join(root,"Peacock/plugins/WorldOfCooperation.plugin.js"),"utf8"),{module:{exports:{}}})
    for(const input of [online,base]) for (const stringMode of [true,false]) {
        const hub=load(input), raw=JSON.stringify(hub)
        const manager={configs:{HubPageData:stringMode?raw:hub},getConfig(name){return this.configs[name]}}
        install({configManager:manager})
        const prev=stringMode?JSON.parse(manager.configs.HubPageData):manager.configs.HubPageData
        const groups=prev.$datacontext.do.children
        const oldPanel=(groups.$mergearrays??groups).find(n=>n.controller==="category")
        const prior=(oldPanel.children.$mergearrays??oldPanel.children).find(t=>t.id==="category_woc_p29")
        prior.children=[{id:"old_scrolling_layout"}]
        if (stringMode) manager.configs.HubPageData=JSON.stringify(prev)
        install({configManager:manager})
        install({configManager:manager})
        const applied=stringMode?JSON.parse(manager.configs.HubPageData):manager.configs.HubPageData
        const panels=applied.$datacontext.do.children
        const category=(panels.$mergearrays??panels).find(n=>n.controller==="category")
        const list=category.children.$mergearrays??category.children
        const [added]=list.splice(1,1)
        assert.deepEqual(JSON.parse(JSON.stringify(added)),page)
        assert.equal(JSON.stringify(applied),raw)
    }
    console.log("PASS "+language+" local SMF patch, Peacock and local hub variants, repeat install, 6 co-op tiles, 30 cells, replacement of old tab, object and string configs")
}