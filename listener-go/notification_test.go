package main

import (
	"bytes"
	"io"
	"net"
	"net/mail"
	"net/textproto"
	"testing"
	"time"
)

func TestWorkerRetry(t *testing.T) {
	for _, tc := range []struct {
		name    string
		failure error
		want    int
	}{
		{"temporary", &textproto.Error{Code: 451, Msg: "temporary"}, 2},
		{"permanent", &textproto.Error{Code: 550, Msg: "rejected"}, 1},
		{"lost DATA reply", finalDataError(io.EOF), 1},
		{"connection lost before DATA", io.EOF, 2},
	} {
		t.Run(tc.name, func(t *testing.T) {
			q := make(chan notification, 1)
			stamp := time.Date(2026, 12, 14, 1, 2, 3, 123456789, time.UTC)
			q <- notification{"chime1", "127.0.0.1", stamp}
			close(q)
			calls := 0
			var first []byte
			addr := &mail.Address{Address: "test@example.invalid"}
			runWorker(q, addr, addr, func(msg []byte) error {
				calls++
				if calls == 1 {
					first = append([]byte(nil), msg...)
					return tc.failure
				}
				if !bytes.Equal(first, msg) {
					t.Error("retry changed message")
				}
				return nil
			}, func(time.Duration) {})
			if calls != tc.want {
				t.Fatalf("calls=%d want %d", calls, tc.want)
			}
			if !bytes.Contains(first, []byte(stamp.Format(time.RFC3339Nano))) || !bytes.Contains(first, []byte("Message-ID:")) {
				t.Fatal("missing timestamp or ID")
			}
		})
	}
}

func TestReceiveWhileWorkerBlocked(t *testing.T) {
	conn, err := net.ListenUDP("udp4", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
	if err != nil {
		t.Fatal(err)
	}
	defer conn.Close()
	peer, err := net.DialUDP("udp4", nil, conn.LocalAddr().(*net.UDPAddr))
	if err != nil {
		t.Fatal(err)
	}
	defer peer.Close()
	q := make(chan notification, 1)
	received := make(chan error, 1)
	go func() { received <- new(receiver).receive(conn, q); close(q) }()
	started := make(chan struct{})
	release := make(chan struct{})
	done := make(chan struct{})
	addr := &mail.Address{Address: "test@example.invalid"}
	go func() {
		defer close(done)
		first := true
		runWorker(q, addr, addr, func([]byte) error {
			if first {
				first = false
				close(started)
				<-release
			}
			return nil
		}, func(time.Duration) {})
	}()
	defer func() { close(release); conn.Close(); <-done }()
	write := func() {
		t.Helper()
		if _, err := peer.Write([]byte(`{"event":"chime1"}`)); err != nil {
			t.Fatal(err)
		}
	}
	write()
	select {
	case <-started:
	case <-time.After(2 * time.Second):
		t.Fatal("worker not started")
	}
	write()
	deadline := time.Now().Add(2 * time.Second)
	for len(q) != 1 && time.Now().Before(deadline) {
		time.Sleep(time.Millisecond)
	}
	if len(q) != 1 {
		t.Fatal("UDP reception blocked by SMTP")
	}
	write()
	time.Sleep(20 * time.Millisecond)
	conn.Close()
	select {
	case <-received:
	case <-time.After(2 * time.Second):
		t.Fatal("receive blocked on full queue")
	}
}
