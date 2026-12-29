# ROMs

The NABU needs one. It isn't in the repository, or built in.

## Where it goes

**`/systems/roms/nabu/` on the SD card**, as `nabu4k.rom`. Make the two directories, and put it there.

- An 8K ROM can be there too, as `nabu8k.rom`. It needn't be. The menu's "ROM" chooses between them.
- If `nabu4k.rom` is missing, or is the wrong size, the display says so. The NABU starts by itself when it is there.
- Or send it from the PC to a board that is running, even one that is waiting for it : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/nabu/` in that. If it isn't there, `build/roms/nabu/`, beside the program, is looked in. That is where `getroms.py` puts it.

## What is needed

| File | Bytes | What it is | Its name in MAME | SHA-256 |
| --- | --- | --- | --- | --- |
| `nabu4k.rom` | 4096 | The boot ROM, RevA | `nabupc-u53-90020060-reva-2732.bin` | `07b59dda4d283c995173d3f341c0ea7a4a5d188d9d0155852e17de3098cd6500` |

No 8K ROM was here to try, so there is no SHA-256 for one, and `getroms.py` doesn't look for it : copy it yourself. It must have 8192 bytes.

## Getting it

- **From your own NABU** : it is the 2732 at U53.
- MAME's `nabupc` set has it. No place was found that is known to be allowed to give it away.

If you have it under another name, or in a zip file, this finds it by its SHA-256, and puts it in `build/roms/nabu` with the right one :

```
python3 source/scripts/getroms.py <directory or .zip>
```

## May it be published?

No permission is known of, so it isn't. It was in this repository until 25th December 2026 : see `development/sources.md`. The programs the NABU loads come from cloud.nabu.ca as it runs, and none is here.
