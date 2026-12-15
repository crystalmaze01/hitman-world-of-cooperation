// Check large native targets against the complete ten-column group.
const assert=require("node:assert/strict")
module.exports=function check(page,pause) {
    assert.equal(page.data.icon,"challenge")
    const group=page.children[0]
    assert.equal(group.controller,"group")
    assert.equal(group.ncols,10)
    assert.equal(group.nrows,3)
    assert.equal(group.layoutchildren,true)
    assert.equal(group.view,undefined)
    const cells=new Set()
    const prefix=pause?"WocP29Pause_":"WocP29Hub_"
    const leaves=new Set()
    let dialogs=0
    function walk(node,depth) {
        if(node["fire-page-pin"]) {
            const name=node["fire-page-pin"].name
            assert(name.startsWith(prefix) && !leaves.has(name))
            assert.deepEqual(node,{"fire-page-pin":{name}})
            leaves.add(name)
            return
        }
        const modal=node["show-modal"]
        assert(depth<=2 && modal)
        ++dialogs
        assert.equal(modal.config.view,"menu3.modal.ModalDialogGeneric")
        assert.equal(modal.config.id,undefined)
        assert(modal.config.data.title && modal.config.data.description)
        const buttons=modal.config.buttons
        assert(buttons.length===3 || buttons.length===4 ||
            (buttons.length===5 && modal.onbutton.at(-1)["fire-page-pin"].name===prefix+"leave"))
        assert(buttons.every(x=>x.label))
        assert.equal(buttons.at(-1).type,"cancel")
        assert.equal(modal.onbutton.length,buttons.length-1)
        for(const child of modal.onbutton) walk(child,depth+1)
    }
    const keys=["host","join","play","mission","settings","controls"]
    assert.deepEqual(group.children.map(t=>t.id),keys.map(k=>(pause?"pause_woc_":"woc_")+k))
    for (const [i,icon] of [[0,"arrowright"],[2,"profile"]]) {
        const tile=group.children[i]
        assert.equal(tile.data.icon,icon)
        assert.equal(tile.actions.select["replace-children"].children[0].data.typeicon,icon)
    }
    const images=[
        "gamemodes/tile_multiplayer_invite.jpg", "gamemodes/tile_multiplayer_matchmaking.jpg",
        "gamemodes/presets/tile_invite_category.jpg", "woc/mission.png",
        "gamemodes/briefing_ghostmode.jpg", "woc/controls.png"
    ]
    for (const [i,tile] of group.children.entries()) {
        assert(tile.pressable && tile.selectable)
        assert.equal(tile.view,"menu3.basic.MenuTile"+(i===0?"Large":i===1?"Tall":"Small"))
        assert.equal(tile.ncols,i===0?4:2)
        assert.equal(tile.nrows,i<2?3:1.5)
        assert(tile.data.title && tile.data.header && tile.data.image.startsWith("$res images/"))
        assert.equal(tile.data.image,"$res images/"+images[i])
        const name=(pause?"WocP29Pause_":"WocP29Hub_")+keys[i]
        walk(tile.actions.accept,0)
        if (["play","settings"].includes(keys[i])) assert(tile.actions.accept["show-modal"])
        else assert.deepEqual(tile.actions.accept,{"fire-page-pin":{name}})
        assert(!JSON.stringify(tile.actions.select).includes("fire-page-pin"))
        assert(!JSON.stringify(tile.actions.deselect).includes("fire-page-pin"))
        assert(!JSON.stringify(tile.actions.select).includes("show-modal"))
        for(let x=tile.col;x<tile.col+tile.ncols;x++)
            for(let y=tile.row*2;y<2*(tile.row+tile.nrows);y++) {
                assert(x>=0 && x<10 && Number.isInteger(y) && y>=0 && y<6)
                const id=x+":"+y
                assert(!cells.has(id))
                cells.add(id)
            }
    }
    assert.equal(cells.size,60)
    assert.equal(dialogs,13)
    assert.equal(leaves.size,27)
}
