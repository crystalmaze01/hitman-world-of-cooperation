// SMF 2.32.3 groups entity patches by TEMP alone. These two mounts of
// the same screenplay have identical stock entities AND identical patches.
// Stage the common result once. Never modify a mounted RPKG or a game file.
const fs = require("fs")
const path = require("path")
const factory = "00E82C0CA44519E1"
const blueprint = "002D74D3AF33265F"
const files = [factory + ".TEMP", blueprint + ".TBLU"].flatMap(f => [f, f + ".meta"])
const stage = chunk => path.resolve("staging", "chunk" + chunk)
export const cachingPolicy = { affected: [factory, blueprint] }
export async function analysis() {}

export async function beforeDeploy(context) {
    const entries = context.deployInstruction.content
    const locate = chunk => entries.filter(item => item.source === "disk" &&
        item.type === "entity.patch.json" && Number(item.chunk) === chunk &&
        path.basename(item.path).toUpperCase() === factory + ".ENTITY.PATCH.JSON")
    const a = locate(8), b = locate(28)
    if (a.length !== 1 || b.length !== 1 ||
        !fs.readFileSync(a[0].path).equals(fs.readFileSync(b[0].path)))
        throw new Error("Shared NPC Screenplays needs both matching screenplay patches. Reinstall the full folder.")
    for (const n of [8, 28]) {
        if (files.some(f => fs.existsSync(path.join(stage(n), f))))
            throw new Error("Another mod has staged the shared screenplay in chunk" + n +
                ". Place Shared NPC Screenplays before other mods that edit " + factory + ".")
    }
    entries.splice(entries.indexOf(b[0]), 1)
}

export async function afterDeploy(context, api) {
    const payload = files.map(f => fs.readFileSync(path.join(stage(8), f)))
    if (payload.some(b => !b.length) || files.some(f => fs.existsSync(path.join(stage(28), f))))
        throw new Error("Incomplete or conflicting staging for shared screenplay " + factory)
    fs.mkdirSync(stage(28), {recursive: true})
    files.forEach((f,i) => fs.writeFileSync(path.join(stage(28), f), payload[i], {flag:"wx"}))
    await api.logger.info("Staged shared screenplay in chunk8 and chunk28")
}
