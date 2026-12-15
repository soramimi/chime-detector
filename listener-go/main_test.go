package main

import (
	"bytes"
	"encoding/json"
	"io"
	"maps"
	"net"
	"net/mail"
	"testing"
	"time"
)

func TestReceive(t *testing.T) {
	conn, err := net.ListenUDP("udp4", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
	if err != nil {
		t.Fatal(err)
	}
	defer conn.Close()
	for _, data := range []string{
		"bad", `{"event":"other"}`, `{"event":"chime1","extra":1}`, `{"Event":"chime1"}`,
		`{"event":"chime1"}`, `{"event":"chime2"}`,
	} {
		if _, err := conn.WriteToUDP([]byte(data), conn.LocalAddr().(*net.UDPAddr)); err != nil {
			t.Fatal(err)
		}
	}
	if err := conn.SetReadDeadline(time.Now().Add(time.Second)); err != nil {
		t.Fatal(err)
	}
	queue := make(chan notification, 8)
	err = receive(conn, queue)
	close(queue)
	var got []string
	for job := range queue {
		got = append(got, job.ip+" "+job.event)
		if job.receivedAt.IsZero() {
			t.Fatal("missing receive timestamp")
		}
	}
	if ne, ok := err.(net.Error); !ok || !ne.Timeout() || len(got) != 2 || got[0] != "127.0.0.1 chime1" || got[1] != "127.0.0.1 chime2" {
		t.Fatalf("received %v, error %v", got, err)
	}
}

func TestJSONMessage(t *testing.T) {
	addr := &mail.Address{Address: "test@example.com"}
	now := time.Date(2026, 12, 14, 20, 30, 0, 0, time.FixedZone("JST", 9*3600))
	data, err := buildMessage(addr, addr, "chime2", "192.168.1.42", now)
	if err != nil {
		t.Fatal(err)
	}
	msg, err := mail.ReadMessage(bytes.NewReader(data))
	if err != nil {
		t.Fatal(err)
	}
	if msg.Header.Get("Content-Type") != "application/json" || msg.Header.Get("Subject") != "Chime detected: chime2" {
		t.Fatal(msg.Header)
	}
	body, err := io.ReadAll(msg.Body)
	if err != nil {
		t.Fatal(err)
	}
	var got map[string]string
	if err := json.Unmarshal(body, &got); err != nil {
		t.Fatal(err)
	}
	want := map[string]string{"event": "chime2", "source_ip": "192.168.1.42", "received_at": "2026-12-14T20:30:00+09:00"}
	if !maps.Equal(got, want) {
		t.Fatal(got)
	}
}
