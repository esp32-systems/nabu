# HCCA

`source/components/hcca`

The HCCA, the NABU's port to the cable network (a TR1863 UART on port $80, at 111,860 baud), between the emulation and the adaptor.

## Usage

The emulation's side :

```c
HCCAReset();
HCCARun(cycles);                            // Z80 cycles pass : bytes move
uint8_t b = HCCARead();                     // Port $80 : the byte received
HCCAWrite(b);                               // Port $80 : send a byte
bool rx = HCCAReceiveReady();               // A byte is waiting (interrupt 0)
bool tx = HCCATransmitEmpty();              // Ready for another (interrupt 1)
```

The adaptor's side (its own task) :

```c
int b = HCCAAdaptorRead();                  // The next byte the NABU sent, or -1
bool ok = HCCAAdaptorWrite(b);              // Send to the NABU : false if the ring is full
HCCAAdaptorClear();                         // Drop what the NABU sent (a reset)
```

`HCCASetLog(file)` logs every byte, a line each time the direction changes ("N:" the NABU's, "A:" the adaptor's) : `-hccalog`. `HCCALastByte` is for the debugger.

## Details

- A byte takes 320 Z80 cycles each way (10 bits at 111,860 baud), in the NABU's time : so loading is as fast as on a real NABU, and faster flat out.
- `HCCASetQuick(1)` has the next byte ready as soon as the last is read, and the transmitter always empty (`-quick`, and the menu).
- The transmitter is also busy while the ring to the adaptor is full, so no byte is lost.
- Two rings of 8192 bytes, one each way, with a single reader and a single writer each, so the emulation and the adaptor's task need no lock.

## Files

| File | |
| --- | --- |
| `include/hcca_module.h` | The interface |
| `src/hcca.c` | The rings, the timing and the log |
