# Tests

| Test | |
| --- | --- |
| `make -C source/tests/z80test` | The LD H,H break, ZEXDOC and ZEXALL. A minute and a half |
| `python3 source/tests/adaptor/run.py` | The adaptor : NHACP, its server, directories, names, and a page that has moved, at the link's real speed and quickly. Half a minute. It needs `build/nabu` and its ROM, but no internet |
| `make -C source/tests/aytest` | The sound chip's pitch, and two envelopes |

To see that a change has altered nothing, run some programs before and after, and compare the files :

```
build/nabu -headless -storage disks -speed 0 -frames 2400 -load nabu/programs/hero.nabu -type ' \w1' -screenshot 1.ppm -dump 1.mem -wav 1.wav
```

It is the same every time, if the program doesn't use the network. The network goes at its own speed, so for that leave out `-speed 0`, and look at the picture. Eight can be run at once, and take a second.

`python3 source/scripts/control.py -r` tries everything else, with the emulator started with `-control`.
