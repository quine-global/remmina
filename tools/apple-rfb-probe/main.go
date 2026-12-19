// rfbprobe: logs in to a macOS Screen Sharing server with Apple Remote
// Desktop auth (RFB security type 30), offers video encodings first, and
// reports which encodings the server actually uses for its updates.
//
//	RFB_USER=<user> RFB_PASS=<password> RFB_ENCS=<encodings> go run . <host>:5900
package main

import (
	"crypto/aes"
	"crypto/md5"
	"crypto/rand"
	"encoding/binary"
	"encoding/hex"
	"fmt"
	"io"
	"math"
	"math/big"
	"net"
	"os"
	"sort"
	"strings"
	"time"
)

func must(err error) {
	if err != nil {
		fmt.Fprintln(os.Stderr, "error:", err)
		os.Exit(1)
	}
}

var stage = "connect"

func readN(c net.Conn, n int) []byte {
	b := make([]byte, n)
	if _, err := io.ReadFull(c, b); err != nil {
		fmt.Printf("RESULT: connection ended (%v) at stage %q\n", err, stage)
		os.Exit(2)
	}
	return b
}

var names = map[int32]string{
	0: "Raw", 1: "CopyRect", 2: "RRE", 5: "Hextile", 6: "Zlib", 7: "Tight",
	16: "ZRLE", 50: "Open H.264", 0x48323634: "H264 (libvnc)", 1101: "Apple screen info",
	-223: "DesktopSize", -239: "Cursor", -224: "LastRect", -308: "ExtendedDesktopSize",
}

func name(e int32) string {
	if n, ok := names[e]; ok {
		return n
	}
	if e >= 1000 && e <= 1200 {
		return "Apple private"
	}
	return "unknown"
}

func main() {
	if len(os.Args) != 2 {
		must(fmt.Errorf("usage: rfbprobe <host>:<port> (RFB_USER, RFB_PASS and RFB_ENCS in the environment)"))
	}
	addr := os.Args[1]
	user, pass := os.Getenv("RFB_USER"), os.Getenv("RFB_PASS")
	if user == "" || pass == "" {
		must(fmt.Errorf("set RFB_USER and RFB_PASS"))
	}

	c, err := net.DialTimeout("tcp", addr, 5*time.Second)
	must(err)
	defer c.Close()

	ver := readN(c, 12)
	fmt.Printf("server: %q\n", ver)
	_, err = c.Write([]byte("RFB 003.889\n"))
	must(err)
	n := readN(c, 1)[0]
	types := readN(c, int(n))
	fmt.Println("security types:", types)
	_, err = c.Write([]byte{30})
	must(err)

	// ARD auth: DH, MD5 of the shared secret as an AES-128 key, credentials
	// (64 bytes user + 64 bytes password, random-padded) in ECB.
	hdr := readN(c, 4)
	g := new(big.Int).SetUint64(uint64(binary.BigEndian.Uint16(hdr[0:2])))
	keyLen := int(binary.BigEndian.Uint16(hdr[2:4]))
	p := new(big.Int).SetBytes(readN(c, keyLen))
	serverPub := new(big.Int).SetBytes(readN(c, keyLen))
	priv, err := rand.Int(rand.Reader, p)
	must(err)
	pub := new(big.Int).Exp(g, priv, p)
	shared := new(big.Int).Exp(serverPub, priv, p)
	sharedBytes := make([]byte, keyLen)
	shared.FillBytes(sharedBytes)
	key := md5.Sum(sharedBytes)

	creds := make([]byte, 128)
	_, err = rand.Read(creds)
	must(err)
	copy(creds[0:63], user)
	creds[len(user)] = 0
	copy(creds[64:127], pass)
	creds[64+len(pass)] = 0
	blk, err := aes.NewCipher(key[:])
	must(err)
	enc := make([]byte, 128)
	for i := 0; i < 128; i += 16 {
		blk.Encrypt(enc[i:i+16], creds[i:i+16])
	}
	pubBytes := make([]byte, keyLen)
	pub.FillBytes(pubBytes)
	_, err = c.Write(append(enc, pubBytes...))
	must(err)

	res := binary.BigEndian.Uint32(readN(c, 4))
	if res != 0 {
		l := binary.BigEndian.Uint32(readN(c, 4))
		must(fmt.Errorf("auth failed: %s", readN(c, int(l))))
	}
	fmt.Println("auth: OK")

	_, err = c.Write([]byte{1}) // ClientInit, shared
	must(err)
	si := readN(c, 24)
	w, h := binary.BigEndian.Uint16(si[0:2]), binary.BigEndian.Uint16(si[2:4])
	bpp := si[4]
	nameLen := binary.BigEndian.Uint32(si[20:24])
	fmt.Printf("desktop: %dx%d, %d bpp, name %q\n", w, h, bpp, readN(c, int(nameLen)))

	// Preference order: video first, then Apple's private range, then the
	// standard ones, then pseudo-encodings.
	// The encodings to offer, in preference order: RFB_ENCS, comma-separated
	// (ranges as a-b).
	var encs []int32
	for _, part := range strings.Split(os.Getenv("RFB_ENCS"), ",") {
		var a, b int64
		if k, _ := fmt.Sscanf(part, "%d:%d", &a, &b); k == 2 {
			for e := a; e <= b; e++ {
				encs = append(encs, int32(e))
			}
		} else if k, _ := fmt.Sscanf(part, "%d", &a); k == 1 {
			encs = append(encs, int32(a))
		}
	}
	fmt.Println("offering", len(encs), "encodings:", os.Getenv("RFB_ENCS"))
	msg := []byte{2, 0, 0, 0}
	binary.BigEndian.PutUint16(msg[2:4], uint16(len(encs)))
	for _, e := range encs {
		msg = binary.BigEndian.AppendUint32(msg, uint32(e))
	}
	_, err = c.Write(msg)
	must(err)
	stage = "after SetEncodings + update request"
	// FramebufferUpdateRequest, full screen, non-incremental.
	req := []byte{3, 0, 0, 0, 0, 0, 0, 0, 0, 0}
	binary.BigEndian.PutUint16(req[6:8], w)
	binary.BigEndian.PutUint16(req[8:10], h)
	_, err = c.Write(req)
	must(err)

	// Read only the first update's rectangle headers: decoding unknown
	// encodings isn't possible, so stop at the first one whose length we
	// can't know. That first encoding is the answer anyway.
	c.SetReadDeadline(time.Now().Add(10 * time.Second))
	seen := map[int32]int{}
	for {
		t := readN(c, 1)[0]
		if t != 0 {
			fmt.Printf("server message type %d before the first update (Apple extension?)\n", t)
			break
		}
		readN(c, 1)
		nrect := binary.BigEndian.Uint16(readN(c, 2))
		fmt.Printf("update: %d rectangles\n", nrect)
		for i := 0; i < int(nrect); i++ {
			r := readN(c, 12)
			e := int32(binary.BigEndian.Uint32(r[8:12]))
			rw, rh := binary.BigEndian.Uint16(r[4:6]), binary.BigEndian.Uint16(r[6:8])
			seen[e]++
			fmt.Printf("  rect %dx%d encoding %d (%s)\n", rw, rh, e, name(e))
			switch e {
			case 0:
				readN(c, int(rw)*int(rh)*int(bpp)/8)
			case 1:
				readN(c, 4)
			case 16:
				readN(c, int(binary.BigEndian.Uint32(readN(c, 4))))
			case 1101:
				// Screen size (4), display count (4), 14 bytes a display,
				// then a standard 16-byte pixel format (README.md). Only
				// seen with one display, so the per-display size is a guess.
				hd := readN(c, 8)
				nd := binary.BigEndian.Uint32(hd[4:8])
				rest := readN(c, int(nd)*14+16)
				fmt.Printf("  1101: screen %dx%d, %d display(s) % x, pixel format % x\n",
					binary.BigEndian.Uint16(hd[0:2]), binary.BigEndian.Uint16(hd[2:4]), nd,
					rest[:len(rest)-16], rest[len(rest)-16:])
			case -223, -308, -224:
				if e == -308 {
					ns := readN(c, 4)[0]
					readN(c, int(ns)*16)
				}
			default:
				// Unknown length: collect what follows (asking for a few
				// incremental updates too), then look for known formats.
				buf := collect(c, w, h)
				show := len(buf)
				if show > 192 {
					show = 192
				}
				fmt.Printf("  DUMP %d bytes after the header (first update plus 3 incremental, 1s apart); first %d:\n%s", len(buf), show, hex.Dump(buf[:show]))
				sniff(buf)
				// RFB_CAPTURE_DIR: keep the raw bytes for analysis.
				if dir := os.Getenv("RFB_CAPTURE_DIR"); dir != "" {
					name := fmt.Sprintf("%s/enc-%d-%s.bin", dir, e, time.Now().Format("150405"))
					if err := os.WriteFile(name, append(r, buf...), 0o600); err == nil {
						fmt.Println("  SAVED", name, "(the 12-byte rectangle header, then what followed)")
					}
				}
				goto done
			}
		}
		break
	}
done:
	var ks []int
	for e := range seen {
		ks = append(ks, int(e))
	}
	sort.Ints(ks)
	fmt.Print("RESULT: encodings used:")
	for _, e := range ks {
		fmt.Printf(" %d(%s)", e, name(int32(e)))
	}
	fmt.Println()
}

// collect reads everything the server sends for ~4s, asking for an
// incremental update every second.
func collect(c net.Conn, w, h uint16) []byte {
	var out []byte
	buf := make([]byte, 1<<20)
	for i := 0; i < 4; i++ {
		c.SetReadDeadline(time.Now().Add(time.Second))
		for {
			k, err := c.Read(buf)
			out = append(out, buf[:k]...)
			if err != nil {
				break
			}
		}
		req := []byte{3, 1, 0, 0, 0, 0, 0, 0, 0, 0}
		binary.BigEndian.PutUint16(req[6:8], w)
		binary.BigEndian.PutUint16(req[8:10], h)
		c.Write(req)
	}
	return out
}

// sniff reports where known formats' signatures appear in b.
func sniff(b []byte) {
	sigs := []struct {
		name string
		sig  []byte
	}{
		{"H.264 SPS (Annex B)", []byte{0, 0, 0, 1, 0x67}},
		{"H.264 SPS (Annex B, 0x27)", []byte{0, 0, 0, 1, 0x27}},
		{"H.264 IDR slice", []byte{0, 0, 0, 1, 0x65}},
		{"H.264 non-IDR slice", []byte{0, 0, 0, 1, 0x41}},
		{"HEVC VPS (Annex B)", []byte{0, 0, 0, 1, 0x40, 0x01}},
		{"HEVC SPS (Annex B)", []byte{0, 0, 0, 1, 0x42, 0x01}},
		{"avcC/hvcC box", []byte("avcC")},
		{"hvcC box", []byte("hvcC")},
		{"JPEG SOI", []byte{0xff, 0xd8, 0xff}},
		{"PNG", []byte{0x89, 'P', 'N', 'G'}},
		{"zlib (default)", []byte{0x78, 0x9c}},
		{"zlib (best)", []byte{0x78, 0xda}},
		{"zlib (fast)", []byte{0x78, 0x01}},
		{"LZFSE block (bvx2)", []byte("bvx2")},
		{"LZFSE block (bvxn)", []byte("bvxn")},
		{"LZVN block (bvxn)", []byte("bvx-")},
		{"LZ4 frame", []byte{0x04, 0x22, 0x4d, 0x18}},
		{"Apple LZ4 (bv41)", []byte("bv41")},
	}
	found := false
	for _, s := range sigs {
		n, first := 0, -1
		for i := 0; i+len(s.sig) <= len(b); i++ {
			if string(b[i:i+len(s.sig)]) == string(s.sig) {
				if first < 0 {
					first = i
				}
				n++
			}
		}
		if n > 0 {
			found = true
			fmt.Printf("  SIGNATURE %s: %d times, first at offset %d\n", s.name, n, first)
		}
	}
	if !found {
		fmt.Println("  SIGNATURE none of the known ones")
	}
	// Entropy of the whole capture, bits per byte: ~8 means compressed or
	// encrypted, low means raw pixels.
	var cnt [256]int
	for _, x := range b {
		cnt[x]++
	}
	ent := 0.0
	for _, k := range cnt {
		if k > 0 {
			p := float64(k) / float64(len(b))
			ent -= p * math.Log2(p)
		}
	}
	fmt.Printf("  ENTROPY %.2f bits/byte over %d bytes\n", ent, len(b))
}
