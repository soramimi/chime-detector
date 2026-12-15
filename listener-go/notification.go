package main

import (
	"crypto/rand"
	"errors"
	"fmt"
	"io"
	"log"
	"net"
	"net/mail"
	"net/textproto"
	"time"
)

type notification struct {
	event, ip  string
	receivedAt time.Time
}

type uncertainDelivery struct{ error }

func finalDataError(err error) error {
	var reply *textproto.Error
	if errors.As(err, &reply) {
		return err
	}
	return uncertainDelivery{err}
}

func retryable(err error) bool {
	var uncertain uncertainDelivery
	if errors.As(err, &uncertain) {
		return false
	}
	var reply *textproto.Error
	if errors.As(err, &reply) {
		return reply.Code >= 400 && reply.Code < 500
	}
	var network net.Error
	return errors.As(err, &network) || errors.Is(err, io.EOF) || errors.Is(err, io.ErrUnexpectedEOF)
}

func runWorker(queue <-chan notification, from, to *mail.Address, send func([]byte) error, sleep func(time.Duration)) {
	for job := range queue {
		var id [16]byte
		if _, err := rand.Read(id[:]); err != nil {
			log.Printf("通知ID生成失敗: %v", err)
			continue
		}
		message, err := buildMessage(from, to, job.event, job.ip, job.receivedAt)
		if err != nil {
			log.Printf("通知生成失敗: %v", err)
			continue
		}
		message = append([]byte(fmt.Sprintf("Message-ID: <%x@chime-detector.local>\r\n", id)), message...)
		for attempt := 1; attempt <= 3; attempt++ {
			err = send(message)
			if err == nil {
				break
			}
			log.Printf("通知送信失敗 id=%x attempt=%d: %v", id, attempt, err)
			if attempt == 3 || !retryable(err) {
				break
			}
			sleep(time.Second << (attempt - 1))
		}
	}
}
