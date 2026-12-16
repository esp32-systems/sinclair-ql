# serial : SER1 and SER2

SER1 is the UEXT connector on the board, and a TCP port on the PC. SER2 is connected to nothing: what is sent to it is lost.

| | Connection |
| --- | --- |
| Board | UEXT pin 3 is TXD (the QL sends), pin 4 is RXD (it receives), pin 2 is GND. 3.3V levels: use a 3.3V USB serial adapter, not RS232 |
| PC | `-serial` listens on 127.0.0.1 port 6511, one connection at a time (`nc localhost 6511`). Without it, what is sent is lost |

The speed is the one `BAUD` sets, 9600 at the start: 8 bits, no parity, 1 stop bit. If a parity is asked for in the device name (`ser1e`), the ROM puts it in bit 7 itself. On TCP there is no speed to set, but the QL still sends at its own.

```
OPEN#5,ser1
PRINT#5,"Hello"
INPUT#5,a$
CLOSE#5
```

## How it works

- **Sending:** the QL writes a byte to the ZX8302 ($18022). `ZX8302Line()` counts its time, 11 bits, down in scanlines. Then `ql_serial.c` sends it, and the transmit interrupt asks for the next.
- **Receiving:** the IPC takes bytes while the QL has the port open, up to 64. Both ROMs ask for them 50 times a second, when they have room for 25, and at most 24 are given each time: 1200 bytes a second, enough for 9600 baud, which is also the most a real QL receives at.
- **Waiting:** what arrives before SER1 is opened, or faster than it is read, waits: up to 4K on the board, in the connection on the PC. After that, the board loses bytes.
- **Handshaking:** there are no handshake lines. The QL always sees the other end ready, and can't tell it to stop.

## Checked

On the PC, with both ROMs: sending at 300 to 19200 baud, 3000 bytes received in order, bytes waiting for SER1 to be opened, SER2, no one connected. Not yet checked on the board's connector.
