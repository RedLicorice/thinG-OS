# The colour tokens of Minerva

`palette.json` is a copy, byte for byte, of `tools/theme/palette.json` of the Minerva project (the canonical colour
tokens of its looks; its `docs/theme.md` tells the design). TFN OS uses the look `amoled` («AMOLED nero»: the glass
look on pure black) for its theme AMOLED NERO.

- **Source:** the Minerva project, `tools/theme/palette.json`.
- **Commit:** `47740bb53ab6bebc6ff2df6e86a5079a85d0e9b7`
- **Licence:** the same author as TFN OS; in this repo under the [MIT License](../../LICENSE) of TFN OS.

Do not edit the copy. To take a new version, run `python main/theme_gen.py --sync <Minerva checkout>`: it copies the
file and writes its commit above. The build makes the C palette from the copy (`main/theme_gen.py`), so the build does
not need Minerva.
