# import/

A place for your own settings files: copies of the plugin TOML files
(`Auras.toml`, `VSync.toml`, ...) or a `DATA.INI`, to build into the client
with the build wizard (`--<capability>-file`, or Browse / Edit in
`make wizard-gui`). The graphical wizard's Save backup packs this folder
with the selection into a zip; Restore backup unpacks it here.

Everything in this folder except this README is ignored by git, so your
server's settings stay out of commits. Caravan's own defaults are in
`Port/features/defaults/`; the graphical wizard saves an edited default here
unless you choose another folder.
