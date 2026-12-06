# S7 level authoring

- Save the map. Open **Space Game Level** and choose **Create Level Script** or **Link Existing Script**. Save the map again to keep its repository-relative script link and Play setup.
- Place a player ship, or enable **Use Observer Camera** and select its targets. Use **Show Collision Grid** and **Show Collision Bounds** to check placements before export and during Play.
- Enable **Details → Level Authoring → Export** to include an actor. Its **Script ID** comes from **Custom Name** when set, otherwise from the Outliner label. Export converts the name to a lowercase Scheme symbol.
- Set **Custom Name** to keep a fighter, capital ship, or turret ID stable across team changes. Update references in handwritten logic when an exported ID changes.
- Run **Check Scene** to validate pending placements, script logic and shared assets. Missing sockets on assigned meshes produce warnings with the mesh path and socket name. Filter the **Output Log** by `LogS7LevelAuthoring` for results.
- Save the map or use **Export Scene** to write placements, overrides and viewpoint to `<level>/editor-config.scm`. Autosave skips export. If export fails, the map still saves.
- Write logic and transformations in **Edit Level Script**. **Play Mission** exports pending scene edits and launches the staged player with the mission's authored viewpoint.
- **View Mission** starts the battle at the active perspective viewport's position and rotation. The player ship stays out of the battle. Fly with WASD, use Q/E to descend or climb, and right-click to toggle mouse look. The mouse wheel changes flight speed and left Shift gives a temporary boost.
- **Rebuild Scene from Script** reloads placements and the viewpoint from disk. Pending scene edits block rebuild and produce an Output Log warning. Use **Export Scene** to keep them.
- **Force Rebuild from Script** asks for confirmation, replaces bound actors and removes newly placed actors with **Export** enabled. Unbound actors with **Export** off stay in the map. You can undo a rebuild. Edit script-only placements in Scheme.
- If export reports a source mismatch, compare the linked `editor-config.scm` with the scene first. To keep the current placements, back up the script, choose **Link Existing Script** with the same `<level>/<level>.scm`, then **Export Scene** and save the map. To use the script’s placements, use **Rebuild Scene from Script**, or **Force Rebuild from Script** if you intend to discard pending scene edits.
- Open **Level → Shared Level Assets** to change meshes, materials or collision class lists for all linked levels.
- After editing Scheme settings, use **Tools → Refresh Scheme Previews** to update the open map. The Output Log command is `ioj.RefreshSchemePreviews`.
- Use **Tools → Export Entity Geometry** after changing shared meshes, sockets or fighter wave size.

On a **Missile Platform** mesh, `Fire` sets the launch position and direction (forward is +X). The platform, turret, points factory and resource buildings use `PowerIn` for the supply endpoint. Both resource building meshes use `Dock`. The current simulation shares the consumer mesh’s exported socket transforms with the producer.

In **Place Actors**, search for **Power Generator** or **Power Relay**. Enable **Show Connection Range** in the actor’s Details panel to see its reach from the `PowerOut` socket. The level’s economy settings set the connection range for each role. Both proxies export as `power-node` with the corresponding `:power-node-mode`. Existing Power Node Proxy actors keep their saved role. To convert them to the matching proxy class, export pending scene edits, then use **Rebuild Scene from Script**.

Geometry export requires both `PowerIn` and `PowerOut` on each assigned node mesh. It also requires `Gun` on the fighter and `Left`, `Middle` and `Right` on the player ship.

Power connections appear as team-coloured lines in the level viewport while you edit. Set `show-power-connections` to `#f` in `LevelScripts/Settings/editor-previews.scm` and click **Refresh Scheme Previews** to hide them across the editor. Set it back to `#t` to show them.

See [Level scripts](../../../../LevelScripts/README.md) for Scheme examples.
