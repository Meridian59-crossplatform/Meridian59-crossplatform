// Package maintenancetest has a stand-in for blakserv's maintenance port.
package maintenancetest

import (
	"bufio"
	"net"
	"strings"
	"sync"
)

// Port is a maintenance port for tests: it prompts, records the commands it
// gets and answers them with Reply.
type Port struct {
	// Reply answers a command; nil answers nothing.
	Reply func(command string) string

	listener net.Listener
	mu       sync.Mutex
	commands []string
}

// Listen starts the port on a free local address. The caller sets Reply
// first and closes the port when done.
func (f *Port) Listen() (address string, err error) {
	if err := f.ListenOn("127.0.0.1:0"); err != nil {
		return "", err
	}

	return f.listener.Addr().String(), nil
}

// ListenOn starts the port on this address.
func (f *Port) ListenOn(address string) error {
	listener, err := net.Listen("tcp", address)
	if err != nil {
		return err
	}

	f.listener = listener

	go func() {
		for {
			conn, err := listener.Accept()
			if err != nil {
				return
			}

			go f.serve(conn)
		}
	}()

	return nil
}

func (f *Port) serve(conn net.Conn) {
	defer func() { _ = conn.Close() }()

	reader := bufio.NewReader(conn)
	for {
		line, err := reader.ReadString('\n')
		if err != nil {
			return
		}

		command := strings.TrimRight(line, "\r\n")
		reply := "> "

		if command != "" {
			f.mu.Lock()
			f.commands = append(f.commands, command)
			f.mu.Unlock()

			if f.Reply != nil {
				reply = f.Reply(command) + reply
			}
		}

		if _, err := conn.Write([]byte(reply)); err != nil {
			return
		}
	}
}

// Commands returns the commands received so far, without the empty ones.
func (f *Port) Commands() []string {
	f.mu.Lock()
	defer f.mu.Unlock()

	return append([]string(nil), f.commands...)
}

// Close stops the port.
func (f *Port) Close() error {
	return f.listener.Close()
}
