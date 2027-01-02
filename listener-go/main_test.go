package main

import (
	"bytes"
	"encoding/json"
	"io"
	"maps"
	"net"
	"net/mail"
	"os"
	"path/filepath"
	"slices"
	"testing"
	"time"
)

func TestReceive(t *testing.T) {
	conn, err := net.ListenUDP("udp4", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
	if err != nil {
		t.Fatal(err)
	}
	defer conn.Close()
	packets := []string{
		"bad", `{"event":"other"}`, `{"event":"chime1","extra":1}`, `{"Event":"chime1"}`,
		`{"event":"chime1"}`, `{"event":"chime2"}`,
		`{"event":"chime1","timestamp":null}`, `{"event":"chime1","timestamp":-1}`,
		`{"event":"chime1","timestamp":1,"extra":1}`,
		`{"event":"chime1","timestamp":5000000000}`,
		`{"event":"chime2","timestamp":5000000001}`,
	}
	for i := 0; i < 9; i++ {
		packets = append(packets, `{"event":"chime1","timestamp":5000000000}`)
	}
	packets = append(packets, `{"event":"chime1","timestamp":5000000002}`)
	for _, data := range packets {
		if _, err := conn.WriteToUDP([]byte(data), conn.LocalAddr().(*net.UDPAddr)); err != nil {
			t.Fatal(err)
		}
	}
	if err := conn.SetReadDeadline(time.Now().Add(time.Second)); err != nil {
		t.Fatal(err)
	}
	queue := make(chan notification, 8)
	err = new(receiver).receive(conn, queue)
	close(queue)
	var got []string
	for job := range queue {
		got = append(got, job.ip+" "+job.event)
		if job.receivedAt.IsZero() {
			t.Fatal("missing receive timestamp")
		}
	}
	one, two := "127.0.0.1 chime1", "127.0.0.1 chime2"
	if ne, ok := err.(net.Error); !ok || !ne.Timeout() || !slices.Equal(got, []string{one, two, one, two, one}) {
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

func TestLoadMailConfig(t *testing.T) {
	dir := t.TempDir()
	config := filepath.Join(dir, "config.ini")
	file := filepath.Join(dir, "mailaccount.ini")
	write := func(path, text string) {
		t.Helper()
		if err := os.WriteFile(path, []byte(text), 0600); err != nil {
			t.Fatal(err)
		}
	}
	loadMailConfig := func(path string) (mailConfig, error) {
		settings, err := readSettings(path)
		if err != nil {
			return mailConfig{}, err
		}
		return settings.loadMailConfig()
	}
	write(file, "host = mail.example.com\nport = 465\nusername = testuser\npassword = testpass\n")
	for _, path := range []string{file, "mailaccount.ini"} {
		write(config, "; comment\n[other]\nsend=ignored\n[mail]\nsend = "+path+"\nfrom = sender@example.com\nto = recipient@example.com\n")
		cfg, err := loadMailConfig(config)
		if err != nil || cfg.from.Address != "sender@example.com" || cfg.to.Address != "recipient@example.com" || cfg.account != (account{"mail.example.com", "465", "testuser", "testpass"}) {
			t.Fatalf("loadMailConfig failed: %v", err)
		}
	}
	const addresses = "from=a@example.com\nto=b@example.com\n"
	const header = "[mail]\nsend=mailaccount.ini\n"
	for _, text := range []string{
		"send=mailaccount.ini\n" + addresses, "[mail]\nsend=\n" + addresses, "[mail]\nsend=missing\n" + addresses,
		header + addresses + "send=mailaccount.ini", header + "from=a@example.com", header + "to=b@example.com",
		header + "from=bad\nto=b@example.com", header + "from=a@example.com\nto=bad",
		header + addresses + "to=c@example.com", header + addresses + "from=c@example.com",
	} {
		write(config, text)
		if _, err := loadMailConfig(config); err == nil {
			t.Errorf("accepted %q", text)
		}
	}
}

func TestLogPath(t *testing.T) {
	dir := t.TempDir()
	config := filepath.Join(dir, "config.ini")
	for _, tc := range []struct {
		data, want string
		invalid    bool
	}{
		{"[mail]\npath=ignored", "", false},
		{"[logging]\npath = events.log\n[mail]\nsend=account.ini", filepath.Join(dir, "events.log"), false},
		{"[logging]\npath=/tmp/chime-detector.log", "/tmp/chime-detector.log", false},
		{"[logging]\npath= ", "", true},
		{"[logging]\npath=a\npath=b", "", true},
	} {
		if err := os.WriteFile(config, []byte(tc.data), 0600); err != nil {
			t.Fatal(err)
		}
		cfg, err := readSettings(config)
		if (err != nil) != tc.invalid || cfg.logPath != tc.want {
			t.Errorf("%q: path=%q err=%v", tc.data, cfg.logPath, err)
		}
	}
}

func TestHeartbeatMonitor(t *testing.T) {
	start := time.Now()
	h := heartbeatMonitor{last: start}
	for _, tc := range []struct {
		seconds        int
		warned, rejoin bool
	}{
		{89, false, false}, {90, true, false}, {119, true, false}, {120, true, true}, {121, true, false}, {239, true, false}, {240, true, true},
	} {
		if h.check(start.Add(time.Duration(tc.seconds)*time.Second)) != tc.rejoin || h.warned != tc.warned {
			t.Fatalf("unexpected state at %ds", tc.seconds)
		}
	}
	h.received(start.Add(241 * time.Second))
	if h.warned || h.check(start.Add(300*time.Second)) {
		t.Fatal("heartbeat did not reset monitor")
	}
}

func TestReceiverRejoin(t *testing.T) {
	var r receiver
	q := make(chan notification, 8)
	for i := 0; i < 2; i++ {
		conn, err := net.ListenUDP("udp4", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
		if err != nil {
			t.Fatal(err)
		}
		defer conn.Close()
		packets := []string{`{"event":"heartbeat"}`, `{"event":"heartbeat","timestamp":-1}`, `{"event":"chime1","timestamp":12}`}
		if i == 1 {
			packets = append(packets, `{"event":"heartbeat","timestamp":12}`)
		}
		for _, packet := range packets {
			if _, err := conn.WriteToUDP([]byte(packet), conn.LocalAddr().(*net.UDPAddr)); err != nil {
				t.Fatal(err)
			}
		}
		if err := conn.SetReadDeadline(time.Now().Add(100 * time.Millisecond)); err != nil {
			t.Fatal(err)
		}
		if err := r.receive(conn, q); !os.IsTimeout(err) {
			t.Fatal(err)
		}
		if r.heartbeat.last.IsZero() != (i == 0) || len(q) != 1 {
			t.Fatalf("round %d: heartbeat=%v queue=%d", i, r.heartbeat.last, len(q))
		}
	}
}
