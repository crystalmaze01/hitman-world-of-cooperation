// Export the local static catalog. Requires Node and msgpackr in the module search path.
const fs = require("node:fs");
const { unpack } = require("msgpackr");
if (process.argv.length !== 4) {
    console.error("Usage: node ExportMissionIndex.cjs contracts.prp index.json");
    process.exit(2);
}
const catalog = unpack(fs.readFileSync(process.argv[2]));
const rows = [...catalog.b, ...catalog.el].map(({ Metadata: m, Data: data }) => ({
    id: m.Id, title: m.Title, scene: m.ScenePath, bricks: data.Bricks,
    location: m.Location, type: m.Type, group: m.GroupDefinition?.Order
}));
fs.writeFileSync(process.argv[3], JSON.stringify(rows));
