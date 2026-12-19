# Profiles and saves

`ProfileManager::open(root, script_root)` discovers profiles from `<stem>.bsave` filenames in the save directory. The picker uses those stems without reading profile contents. An empty directory starts with `Default Profile.bsave`. New profiles use `<display name>--<UUID>.bsave`. Each profile file is a sandboxed Scheme module exporting `profile`, containing its metadata and score history. The reserved `selection.bsave` exports `selection`, remembering the active profile for the next launch.

The first line of each file contains a CRC32 of the module source that follows. The checksum includes imports. Saves explicitly import constructors from `Libraries/constructors.scm` under the shared script root, aliasing `profile` and `selection` to avoid export conflicts. Saves that rely on implicit constructors are incompatible and are never converted automatically. Snapshot decoding checks the schema version, required fields and constrained values. Reports derive the latest score date, total duration, total kills and outcome count from score history. If the current generation fails validation, storage tries its `.bak`. An unrecoverable profile fails the operation with its path.

Keep the serialized fields in the [profile headers](include/ioj/profiles/) and [Scheme constructors](../../LevelScripts/Libraries/constructors.scm) in the same order.
