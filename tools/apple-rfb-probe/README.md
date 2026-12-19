# apple-rfb-probe

Finds out what macOS Screen Sharing's VNC server (RFB) will send a non-Apple
client, toward Apple's Standard-mode encodings in libvncclient (our fork,
quine-global/libvncserver), and so in Remmina's VNC plugin and guacd. Go,
standard library only.

It logs in with Apple Remote Desktop auth (RFB security type 30: DH, the MD5
of the shared secret as an AES-128 key, user and password encrypted in ECB),
offers encodings in a chosen order (`RFB_ENCS`, comma-separated, `a:b` for a
range), asks for screen updates, and reports which encodings the server used.
For an encoding it can't parse it captures ~4 s of what follows (asking for
incremental updates every second), hex-dumps the start, looks for known
formats' signatures (H.264/HEVC start codes, JPEG, PNG, zlib, LZFSE, LZVN,
LZ4), measures entropy, and with `RFB_CAPTURE_DIR` set saves the bytes. It
sends no input.

```sh
# The password from the keyring (stored once), or asked for:
secret-tool store --label "Screen Sharing" service apple-screen-sharing host <host> user <user>
./probe.sh <host>[:port] <user>                        # captures 1000-1002 into ./captures
ENCODINGS="1101" ./probe.sh <host> <user>              # others
RFB_USER=… RFB_PASS=… RFB_ENCS="1101,16,0" go run . <host>:5900
```

Captures hold screenshots of the remote screen: `captures/` is mode 700 and
ignored by git. Never commit them.

## Findings (macOS on Apple silicon, 2026-12-08)

- Server version `RFB 003.889` (Apple's), security types 30, 33, 35, 36:
  Apple's only; no VNC password (type 2) unless "VNC viewers may control
  screen with password" is on. With type 30 only the login is encrypted;
  the screen data is not.
- **No standard H.264:** Open H.264 (`50`) and libvncserver's H264
  (`0x48323634`) offered first are ignored; it answers with ZRLE (`16`).
- **`1000`, `1001`, `1002`: reduced-colour screens, zlib.** Each rectangle's
  data is a 4-byte big-endian length, then one zlib stream of the whole
  rectangle's pixels, row by row:

  | Encoding | Pixels | zlib level seen |
  |---|---|---|
  | `1000` | 1 bit (black and white, dithered) | best (`78 da`) |
  | `1001` | 4-bit grey, two pixels a byte, high nibble first | default (`78 9c`) |
  | `1002` | 16-bit colour, RGB 5-5-5, big-endian | fast (`78 01`) |

  Confirmed by rendering `1001` and `1002`; `1000` by its size (one bit a
  pixel). These are Apple Remote Desktop's lower quality settings, not its
  fast path: they look worse than ZRLE's 32-bit colour.
- **`1101` is not a picture encoding** (corrected 2026-12-18): a 38-byte
  pseudo-rectangle covering the whole screen. Screen size (2+2), display
  count (4, `1`), one 14-byte display entry
  (`00 01 00 00 00 08 0f 00 08 70 00 00 00 00`, not decoded), then a
  standard RFB pixel format (32 bpp, depth 32, true colour, RGB shifts
  16/8/0). Everything after it is ordinary FramebufferUpdates in ZRLE: a
  4-second capture (1.39 MB, three updates) parses to the byte as ZRLE.
  The first reading took the 3840×2160 header for a picture because the
  probe stopped at the first encoding it couldn't parse; it parses 1101 and
  ZRLE now.
- **`1102`:** a 32×32 rectangle, probably the cursor.
- **`1105`:** answered with a DesktopSize rectangle.
- **`1010`, `1011`, `1107`, `1109`, `1110`:** pseudo-encodings (0×0
  rects). 1010 carries ~4.7 KB: what looks like session data (5900 and
  5901 appear: `17 0c`, `17 0d`) and a 28×40 cursor with hotspot (5,5) in
  32-bit pixels.
- `1003`–`1009`, `1012`–`1099`: ignored. The rest of `1100`–`1200`: being
  scanned one at a time.

**So for a non-Apple client, Standard mode is ZRLE**, which libvncclient
already decodes. Of the encodings scanned (all but some of 1100–1200), none
is a faster picture format to add to it. Stock
libvncclient 0.9.15 logs in (type 30) and shows the screen correctly.

macOS's "High Performance" Screen Sharing (HEVC, Apple silicon at both ends)
is a different, private transport, not these RFB encodings.
