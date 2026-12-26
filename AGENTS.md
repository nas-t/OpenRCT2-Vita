# For AI agents

This is OpenRCT2 with a port to the PS Vita. What belongs to the port is described in [vita/README.md](vita/README.md):
building, packing, the scripts for tests, and debugging.

**To debug it, use VitaDbg** and read its [guide for agents](https://github.com/nas-t/VitaDbg/blob/main/docs/agents.md)
first, above all its rules. Do not write tools for what VitaDbg can do: crash files, breakpoints, stacks and profiles.

| | |
| --- | --- |
| `HOST` | in the variable `VITA_HOST` or in the file `host.txt` in the folder that contains the repository |
| `TITLEID` | `ORCT00002` |
| `ELF` | `build/openrct2`, from the same build as the installed `eboot.bin` |

`rct.py crash`, `rct.py profile` and `rct.py gdb` in `vita/tools` fill these in.

## Rules

A person owns the Vita, and the game on it holds their parks.

- Follow the rules of VitaDbg. Ask before you install or replace the game (`rct.py deploy`, `bench.py`), load VitaDbg's agent
  for the first time after a restart (`--start-agent`), restart the Vita, or make the game crash on purpose.
- `rct.py run`, `deploy`, `reindex`, `clean`, `quit` and `bench.py` end the running game, and a park that is not saved is lost. Take
  a screenshot with `rct.py shot` first to see if somebody plays.
- Do not delete or change the files in `ux0:data/OpenRCT2/save`. Remove your own test files, and run `rct.py clean` at the end.
- If the Vita stops answering, stop as well and tell the person. Do not retry in a loop.
- Do not commit the address of the Vita, the pairing code, or files of the original game. `objdata.cache` contains such files too.
- Change the code of the port only inside `#ifdef __vita__` where other systems would behave differently.
