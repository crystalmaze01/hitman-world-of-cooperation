// SMF 2.32.3 / HM3. QuickEntity can serialize an eight-digit numeric
// property as its decimal name. ResourceTool subsequently hashes that name.
// Repair only the typed properties established by the stock/deploy comparison.
// No game archive is edited here. The normal SMF writer consumes staging.
const fs = require("fs")
const path = require("path")
const cp = require("child_process")
const templates = ["0070350DB311B9D9", "009CE6A414D90A40"]
export const cachingPolicy = { affected: templates }
export async function analysis() {}
export async function beforeDeploy() {}

function count(data, key) {
    const pattern = Buffer.alloc(4)
    pattern.writeUInt32LE(key, 0)
    let matches = 0
    for (let at = data.indexOf(pattern); at >= 0; at = data.indexOf(pattern, at + 4)) matches++
    return matches
}

export async function afterDeploy(context, api) {
    const rt = path.resolve("Third-Party", "ResourceTool.exe")
    const oldKey = 3646490040
    const nativeKey = 12580261
    const folder = context.tempFolder
    function resource(args) {
        cp.execFileSync(rt, ["HM3", ...args], {cwd: folder, windowsHide: true, stdio: "pipe"})
    }
    for (const id of templates) {
        const file = path.resolve("staging", "chunk10", id + ".TEMP")
        const source = fs.readFileSync(file)
        if (!count(source, oldKey) && count(source, nativeKey) === 2) continue
        const json = path.join(folder, id + ".TEMP.json")
        const result = path.join(folder, id + ".TEMP")
        resource(["convert", "TEMP", file, json])
        const original = fs.readFileSync(json, "utf8")
        let repaired = 0
        const updated = original.replace(/"nPropertyID"\s*:\s*3646490040(?=\s*,\s*"value"\s*:\s*\{\s*"\$type"\s*:\s*"ZRuntimeResourceID")/g, () => {
            ++repaired
            return '"nPropertyID":12580261'
        })
        if (!repaired && count(source, nativeKey) >= 2) continue
        if (!repaired || repaired > 2 || count(source, oldKey) !== repaired)
            throw new Error("Unrecognized numeric property layout in " + id + ".TEMP. Check your game and tool versions.")
        fs.writeFileSync(json, updated, "utf8")
        resource(["generate", "TEMP", json, result, "--simple"])
        // Check the whole binary, including entity links and resource indices.
        const bad = Buffer.alloc(4)
        bad.writeUInt32LE(oldKey, 0)
        const expected = Buffer.from(source)
        for (let i=0; i<repaired; ++i) expected.writeUInt32LE(nativeKey, expected.indexOf(bad))
        if (count(expected, nativeKey) < 2 || !fs.readFileSync(result).equals(expected))
            throw new Error("ResourceTool changed unrelated bytes in " + id + ".TEMP. Staging left untouched.")
        fs.copyFileSync(result, file)
        await api.logger.info("Restored " + repaired + " numeric resource properties in " + id + ".TEMP")
    }
}
