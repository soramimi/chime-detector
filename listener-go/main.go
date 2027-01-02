package main

import (
	"crypto/tls"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"net/mail"
	"net/smtp"
	"os"
	"path/filepath"
	"slices"
	"strconv"
	"strings"
	"time"
	"unicode/utf8"
)

type account struct {
	host, port, username, password string
}

func loadAccount(path string) (account, error) {
	data, err := os.ReadFile(path)
	if err != nil {
		return account{}, err
	}
	var a account
	fields := map[string]*string{
		"host": &a.host, "port": &a.port,
		"username": &a.username, "password": &a.password,
	}
	for i, line := range strings.Split(string(data), "\n") {
		line = strings.TrimSpace(line)
		if line == "" || strings.HasPrefix(line, "#") || strings.HasPrefix(line, ";") {
			continue
		}
		key, value, ok := strings.Cut(line, "=")
		field := fields[strings.TrimSpace(key)]
		if !ok || field == nil {
			return account{}, fmt.Errorf("%s:%d: 設定項目が不正です", path, i+1)
		}
		*field = strings.TrimSpace(value)
	}
	for key, field := range fields {
		if *field == "" {
			return account{}, fmt.Errorf("%s: %s が未設定です", path, key)
		}
	}
	if port, err := strconv.ParseUint(a.port, 10, 16); err != nil || port == 0 {
		return account{}, fmt.Errorf("%s: port は 1〜65535 で指定してください", path)
	}
	return a, nil
}

type mailConfig struct {
	account  account
	from, to *mail.Address
}

type settings struct {
	configPath string
	logPath    string
	mail       map[string]string
}

func readSettings(configPath string) (settings, error) {
	data, err := os.ReadFile(configPath)
	if err != nil {
		return settings{}, err
	}
	var section string
	cfg := settings{configPath: configPath, mail: make(map[string]string)}
	for i, line := range strings.Split(string(data), "\n") {
		line = strings.TrimSpace(line)
		if line == "" || strings.HasPrefix(line, "#") || strings.HasPrefix(line, ";") {
			continue
		}
		if strings.HasPrefix(line, "[") && strings.HasSuffix(line, "]") {
			section = strings.TrimSpace(line[1 : len(line)-1])
			continue
		}
		key, value, ok := strings.Cut(line, "=")
		if !ok || strings.TrimSpace(key) == "" {
			return settings{}, fmt.Errorf("%s:%d: 設定項目が不正です", configPath, i+1)
		}
		key = strings.TrimSpace(key)
		value = strings.TrimSpace(value)
		switch section {
		case "logging":
			if key != "path" {
				continue
			}
			if value == "" || cfg.logPath != "" {
				return settings{}, fmt.Errorf("%s:%d: [logging] の path にファイルを1つ指定してください", configPath, i+1)
			}
			cfg.logPath = cfg.resolve(value)
		case "mail":
			if key != "send" && key != "from" && key != "to" {
				continue
			}
			if _, exists := cfg.mail[key]; exists {
				return settings{}, fmt.Errorf("%s:%d: [mail] の %s が重複しています", configPath, i+1, key)
			}
			cfg.mail[key] = value
		}
	}
	return cfg, nil
}

func (cfg settings) resolve(path string) string {
	if filepath.IsAbs(path) {
		return path
	}
	return filepath.Join(filepath.Dir(cfg.configPath), path)
}

func (cfg settings) loadMailConfig() (mailConfig, error) {
	configPath, fields := cfg.configPath, cfg.mail
	path := fields["send"]
	if path == "" {
		return mailConfig{}, fmt.Errorf("%s: [mail] の send が未設定です", configPath)
	}
	from, err := mail.ParseAddress(fields["from"])
	if err != nil {
		return mailConfig{}, fmt.Errorf("%s: [mail] の from に有効な送信元メールアドレスを指定してください", configPath)
	}
	to, err := mail.ParseAddress(fields["to"])
	if err != nil {
		return mailConfig{}, fmt.Errorf("%s: [mail] の to に有効な宛先メールアドレスを1つ指定してください", configPath)
	}
	a, err := loadAccount(cfg.resolve(path))
	if err != nil {
		return mailConfig{}, err
	}
	return mailConfig{account: a, from: from, to: to}, nil
}

func main() {
	config := flag.String("config", "config.ini", "設定ファイル（[mail] の send、from、to と [logging] の path）")
	flag.Usage = func() {
		fmt.Fprintf(os.Stderr, "Usage of %s:\n", os.Args[0])
		var defaults strings.Builder
		flag.CommandLine.SetOutput(&defaults)
		flag.PrintDefaults()
		flag.CommandLine.SetOutput(os.Stderr)
		fmt.Fprint(os.Stderr, strings.Replace(defaults.String(), "  -config ", "  --config ", 1))
	}
	group := flag.String("group", "239.255.42.99", "マルチキャスト IPv4 アドレス")
	port := flag.Int("port", 5000, "受信 UDP ポート")
	local := flag.String("interface", "0.0.0.0", "受信インターフェースの IPv4 アドレス")
	// flag は通常ハイフンの数を区別しないため、-config も未知のオプションと同じ形式で報告する。
	for _, arg := range os.Args[1:] {
		if arg == "-config" || strings.HasPrefix(arg, "-config=") {
			fmt.Fprintln(os.Stderr, "flag provided but not defined: -config")
			flag.Usage()
			os.Exit(2)
		}
	}
	flag.Parse()

	settings, err := readSettings(*config)
	if err != nil {
		log.Fatal(err)
	}
	if settings.logPath != "" {
		file, err := os.OpenFile(settings.logPath, os.O_CREATE|os.O_WRONLY|os.O_APPEND, 0600)
		if err != nil {
			log.Fatal(err)
		}
		defer file.Close()
		log.SetOutput(io.MultiWriter(file, os.Stderr))
	}
	cfg, err := settings.loadMailConfig()
	if err != nil {
		log.Fatal(err)
	}
	if !net.ParseIP(*group).To4().IsMulticast() || *port < 1 || *port > 65535 || net.ParseIP(*local).To4() == nil {
		log.Fatal("マルチキャスト IPv4 アドレス、ポート、または受信インターフェースが不正です")
	}
	queue := make(chan notification, 64)
	go runWorker(queue, cfg.from, cfg.to, func(message []byte) error {
		return cfg.account.send(cfg.from, cfg.to, message)
	}, time.Sleep)
	monitor(*group, *port, *local, queue)
}

func listen(group string, port int, local string) (*net.UDPConn, error) {
	ip := net.ParseIP(group).To4()
	var iface *net.Interface
	if local != "0.0.0.0" {
		addr := net.ParseIP(local).To4()
		interfaces, err := net.Interfaces()
		if err != nil {
			return nil, err
		}
		for i := range interfaces {
			addrs, err := interfaces[i].Addrs()
			if err != nil {
				return nil, err
			}
			for _, a := range addrs {
				if network, ok := a.(*net.IPNet); ok && network.IP.Equal(addr) {
					iface = &interfaces[i]
					break
				}
			}
			if iface != nil {
				break
			}
		}
		if iface == nil {
			return nil, fmt.Errorf("受信インターフェースが見つかりません: %s", local)
		}
	}
	return net.ListenMulticastUDP("udp4", iface, &net.UDPAddr{IP: ip, Port: port})
}

type packetID struct {
	ip        string
	timestamp uint64
}

// Keep history across socket replacements and read deadlines.
type receiver struct {
	recent    [256]packetID
	next      int
	heartbeat heartbeatMonitor
}

func (r *receiver) receive(conn *net.UDPConn, queue chan<- notification) error {
	var buf [1025]byte // 1024 バイトを超えるデータグラムは破棄する。
	for {
		n, peer, err := conn.ReadFromUDP(buf[:])
		if err != nil {
			return err
		}
		receivedAt := time.Now()
		var message map[string]json.RawMessage
		if n > 1024 || !utf8.Valid(buf[:n]) || json.Unmarshal(buf[:n], &message) != nil {
			continue
		}
		var event string
		if json.Unmarshal(message["event"], &event) != nil || (event != "chime1" && event != "chime2" && event != "heartbeat") {
			continue
		}
		ip := peer.IP.String()
		id := packetID{ip: ip}
		raw, stamped := message["timestamp"]
		if stamped {
			timestamp, err := strconv.ParseUint(string(raw), 10, 64)
			if len(message) != 2 || err != nil {
				continue
			}
			if event == "heartbeat" {
				r.heartbeat.received(receivedAt)
				continue
			}
			id.timestamp = timestamp
			if slices.Contains(r.recent[:], id) {
				continue
			}
		} else if len(message) != 1 || event == "heartbeat" {
			continue
		}
		log.Println(ip, event)
		job := notification{event: event, ip: ip, receivedAt: receivedAt}
		select {
		case queue <- job:
			// 満杯で破棄した場合は次の再送を受け付ける。
			if stamped {
				r.recent[r.next] = id
				r.next = (r.next + 1) % len(r.recent)
			}
		default:
			log.Printf("通知キュー満杯: %s %s %s", ip, event, receivedAt.Format(time.RFC3339Nano))
		}
	}
}

func (a account) send(from, to *mail.Address, message []byte) error {
	conn, err := tls.DialWithDialer(&net.Dialer{Timeout: 10 * time.Second},
		"tcp", net.JoinHostPort(a.host, a.port), &tls.Config{ServerName: a.host})
	if err != nil {
		return fmt.Errorf("TLS 接続失敗: %w", err)
	}
	defer conn.Close()
	if err := conn.SetDeadline(time.Now().Add(30 * time.Second)); err != nil {
		return err
	}

	client, err := smtp.NewClient(conn, a.host)
	if err != nil {
		return err
	}
	if err := client.Auth(smtp.PlainAuth("", a.username, a.password, a.host)); err != nil {
		return fmt.Errorf("SMTP 認証失敗: %w", err)
	}
	if err := client.Mail(from.Address); err != nil {
		return fmt.Errorf("送信元の指定失敗: %w", err)
	}
	if err := client.Rcpt(to.Address); err != nil {
		return fmt.Errorf("宛先の指定失敗: %w", err)
	}
	w, err := client.Data()
	if err != nil {
		return err
	}
	_, err = w.Write(message)
	if err != nil {
		return err
	}
	if err := w.Close(); err != nil {
		return finalDataError(err)
	}
	// DATA が受理された後の切断エラーで再送しないようにする。
	_ = client.Quit()
	return nil
}

func buildMessage(from, to *mail.Address, event, ip string, receivedAt time.Time) ([]byte, error) {
	body, err := json.Marshal(map[string]string{
		"event":       event,
		"source_ip":   ip,
		"received_at": receivedAt.Format(time.RFC3339Nano),
	})
	if err != nil {
		return nil, err
	}
	return fmt.Appendf(nil, "From: %s\r\nTo: %s\r\nDate: %s\r\nSubject: Chime detected: %s\r\n"+
		"MIME-Version: 1.0\r\nContent-Type: application/json\r\n\r\n%s\r\n",
		from, to, receivedAt.Format(time.RFC1123Z), event, body), nil
}
