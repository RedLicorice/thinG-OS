// The phone side of a BLE NET test on Linux: the relay core of the companion app between pipes.
// stdin: the tx notifications of the board as [u16 LE length][bytes]; stdout: the rx writes, the same framing.
// After the first STATE it opens a TCP connection to 10.77.0.2:80 through the link (GET /api/ctl) and logs it.
package main

import (
	"bufio"
	"context"
	"encoding/binary"
	"io"
	"log"
	"os"
	"strings"
	"sync"
	"time"

	"github.com/RedLicorice/thinG-companion/core/relay"
	"github.com/RedLicorice/thinG-companion/core/wire"
)

func main() {
	log.SetOutput(os.Stderr)
	log.SetFlags(log.Lmicroseconds)
	wake := make(chan struct{}, 1)
	ready := make(chan struct{})
	var once sync.Once
	r, err := relay.New(relay.Config{
		OnWake: func() {
			select {
			case wake <- struct{}{}:
			default:
			}
		},
		OnState: func(s wire.State) {
			log.Printf("STATE wifi_ip=%v app=%q", s.WiFiIP, s.AppID)
			once.Do(func() { close(ready) })
		},
		OnClosed: func(reason string) { log.Printf("CLOSED %s", reason) },
	})
	if err != nil {
		log.Fatal(err)
	}
	out := bufio.NewWriter(os.Stdout)
	go func() {
		for range wake {
			for {
				b := r.Next(244)
				if b == nil {
					break
				}
				var h [2]byte
				binary.LittleEndian.PutUint16(h[:], uint16(len(b)))
				out.Write(h[:])
				out.Write(b)
			}
			out.Flush()
		}
	}()
	r.Start()
	go func() {
		<-ready
		time.Sleep(time.Second)
		for i := 0; i < 3; i++ {
			t0 := time.Now()
			ctx, cancel := context.WithTimeout(context.Background(), 20*time.Second)
			c, err := r.DialPebble(ctx, 80)
			cancel()
			if err != nil {
				log.Printf("DIALIN error: %v", err)
				continue
			}
			c.SetDeadline(time.Now().Add(30 * time.Second))
			io.WriteString(c, "GET /api/ctl HTTP/1.0\r\nHost: 10.77.0.2\r\n\r\n")
			body, err := io.ReadAll(c)
			c.Close()
			line := strings.SplitN(string(body), "\r\n", 2)[0]
			log.Printf("DIALIN GET /api/ctl: %q, %d bytes in %v (err %v)", line, len(body), time.Since(t0), err)
			time.Sleep(2 * time.Second)
		}
	}()
	in := bufio.NewReader(os.Stdin)
	for {
		var h [2]byte
		if _, err := io.ReadFull(in, h[:]); err != nil {
			r.Stop()
			return
		}
		b := make([]byte, binary.LittleEndian.Uint16(h[:]))
		if _, err := io.ReadFull(in, b); err != nil {
			return
		}
		if err := r.Receive(b); err != nil {
			log.Printf("receive: %v", err)
		}
	}
}
