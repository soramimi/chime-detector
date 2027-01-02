package main

import (
	"errors"
	"fmt"
	"log"
	"net"
	"os"
	"slices"
	"time"
)

type heartbeatMonitor struct {
	last     time.Time
	warned   bool
	nextJoin time.Time
}

func (h *heartbeatMonitor) received(now time.Time) {
	if h.warned {
		log.Print("Heartbeat 受信復旧")
	}
	*h = heartbeatMonitor{last: now}
}

func (h *heartbeatMonitor) check(now time.Time) bool {
	elapsed := now.Sub(h.last)
	if elapsed >= 90*time.Second && !h.warned {
		log.Print("Heartbeat 受信途絶（90秒以上）")
		h.warned = true
	}
	if elapsed < 120*time.Second || now.Before(h.nextJoin) {
		return false
	}
	h.nextJoin = now.Add(120 * time.Second)
	return true
}

// Track IPv4 changes even when the OS selects the multicast interface.
func networkState(local string) ([]string, error) {
	interfaces, err := net.Interfaces()
	if err != nil {
		return nil, err
	}
	var state []string
	for _, iface := range interfaces {
		if iface.Flags&net.FlagUp == 0 {
			continue
		}
		addrs, err := iface.Addrs()
		if err != nil {
			return nil, err
		}
		for _, addr := range addrs {
			network, ok := addr.(*net.IPNet)
			if ok && network.IP.To4() != nil && (local == "0.0.0.0" || network.IP.String() == local) {
				state = append(state, fmt.Sprintf("%d/%d/%s", iface.Index, iface.Flags, network))
			}
		}
	}
	slices.Sort(state)
	return state, nil
}

func monitor(group string, port int, local string, queue chan<- notification) {
	var r receiver
	r.heartbeat.last = time.Now()
	var conn *net.UDPConn
	var previous []string
	for {
		rejoin := r.heartbeat.check(time.Now())
		state, err := networkState(local)
		if err == nil {
			if conn != nil && !slices.Equal(state, previous) {
				rejoin = true
			}
			previous = state
		}
		if rejoin && conn != nil {
			log.Print("マルチキャストに再参加します")
			conn.Close()
			conn = nil
		}
		if conn == nil {
			conn, err = listen(group, port, local)
			if err != nil {
				log.Printf("マルチキャスト参加失敗: %v（3秒後に再試行）", err)
				time.Sleep(3 * time.Second)
				continue
			}
			log.Printf("Listening on %s:%d", group, port)
		}
		err = conn.SetReadDeadline(time.Now().Add(3 * time.Second))
		if err == nil {
			err = r.receive(conn, queue)
		}
		if errors.Is(err, os.ErrDeadlineExceeded) {
			continue
		}
		log.Printf("UDP 受信失敗: %v（1秒後に再参加）", err)
		conn.Close()
		conn = nil
		time.Sleep(time.Second)
	}
}
