package main

import (
	"crypto/tls"
	"encoding/json"
	"flag"
	"fmt"
	"log"
	"net"
	"net/mail"
	"net/smtp"
	"os"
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

func main() {
	config := flag.String("config", "mailaccount.ini", "メールアカウント設定ファイル")
	from := flag.String("from", "", "送信元メールアドレス")
	to := flag.String("to", "", "宛先メールアドレス")
	group := flag.String("group", "239.255.42.99", "マルチキャスト IPv4 アドレス")
	port := flag.Int("port", 5000, "受信 UDP ポート")
	local := flag.String("interface", "0.0.0.0", "受信インターフェースの IPv4 アドレス")
	flag.Parse()

	sender, err := mail.ParseAddress(*from)
	if err != nil {
		log.Fatal("-from に有効な送信元メールアドレスを指定してください")
	}
	recipient, err := mail.ParseAddress(*to)
	if err != nil {
		log.Fatal("-to に有効な宛先メールアドレスを指定してください")
	}
	a, err := loadAccount(*config)
	if err != nil {
		log.Fatal(err)
	}
	conn, err := listen(*group, *port, *local)
	if err != nil {
		log.Fatal(err)
	}
	defer conn.Close()
	log.Printf("Listening on %s:%d", *group, *port)
	queue := make(chan notification, 64)
	done := make(chan struct{})
	go func() {
		defer close(done)
		runWorker(queue, sender, recipient, func(message []byte) error {
			return a.send(sender, recipient, message)
		}, time.Sleep)
	}()
	err = receive(conn, queue)
	close(queue)
	<-done
	if err != nil {
		log.Fatal(err)
	}
}

func listen(group string, port int, local string) (*net.UDPConn, error) {
	ip := net.ParseIP(group).To4()
	if !ip.IsMulticast() || port < 1 || port > 65535 {
		return nil, fmt.Errorf("マルチキャスト IPv4 アドレスまたはポートが不正です: %s:%d", group, port)
	}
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

func receive(conn *net.UDPConn, queue chan<- notification) error {
	var buf [1025]byte // 1024 バイトを超えるデータグラムは破棄する。
	for {
		n, peer, err := conn.ReadFromUDP(buf[:])
		if err != nil {
			return err
		}
		receivedAt := time.Now()
		var message map[string]string
		if n > 1024 || !utf8.Valid(buf[:n]) || json.Unmarshal(buf[:n], &message) != nil || len(message) != 1 {
			continue
		}
		event := message["event"]
		if event != "chime1" && event != "chime2" {
			continue
		}
		ip := peer.IP.String()
		log.Println(ip, event)
		job := notification{event: event, ip: ip, receivedAt: receivedAt}
		select {
		case queue <- job:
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
