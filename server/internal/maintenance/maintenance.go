// Package maintenance talks to blakserv's maintenance port: lines of commands
// in, lines of replies out, without a password.
package maintenance

import (
	"bufio"
	"context"
	"errors"
	"fmt"
	"net"
	"strings"
	"time"
)

// Port is a maintenance port to connect to.
type Port struct {
	// Address is the port's host:port.
	Address string
	// Quiet is how long the server has to say nothing for a reply to be
	// over; the port doesn't mark a reply's end.
	Quiet time.Duration
}

// Local is the maintenance port of the server in this container.
func Local(port string) Port {
	return Port{Address: net.JoinHostPort("127.0.0.1", port), Quiet: time.Second}
}

// Conn is a connection to a maintenance port.
type Conn struct {
	conn   net.Conn
	reader *bufio.Reader
	quiet  time.Duration
}

// Dial connects to the port, trying up to attempts times a pause apart while
// the server isn't listening yet, and reads the server's prompt away.
func (p Port) Dial(ctx context.Context, attempts int, pause time.Duration) (*Conn, error) {
	var dialer net.Dialer

	err := errors.New("no attempts")

	for try := 0; try < attempts; try++ {
		var conn net.Conn

		conn, err = dialer.DialContext(ctx, "tcp", p.Address)
		if err == nil {
			c := &Conn{conn: conn, reader: bufio.NewReader(conn), quiet: p.Quiet}
			if _, err = c.Send(""); err != nil {
				_ = c.Close()

				return nil, err
			}

			return c, nil
		}

		select {
		case <-ctx.Done():
			return nil, ctx.Err()
		case <-time.After(pause):
		}
	}

	return nil, fmt.Errorf("maintenance port: %w", err)
}

// Send sends one command and returns the reply's lines, each ended by a
// newline: what the server says until it has been quiet for a while. A last
// line the server didn't end isn't part of it.
func (c *Conn) Send(command string) (string, error) {
	if _, err := c.conn.Write([]byte(command + "\r\n")); err != nil {
		return "", fmt.Errorf("maintenance port: %w", err)
	}

	var reply strings.Builder

	for {
		if err := c.conn.SetReadDeadline(time.Now().Add(c.quiet)); err != nil {
			return reply.String(), fmt.Errorf("maintenance port: %w", err)
		}

		line, complete := c.line()
		if !complete {
			return reply.String(), nil
		}

		reply.WriteString(strings.TrimSuffix(strings.TrimSuffix(line, "\n"), "\r"))
		reply.WriteByte('\n')
	}
}

// line reads the server's next line and reports whether it came whole,
// before the server went quiet or hung up.
func (c *Conn) line() (line string, complete bool) {
	line, err := c.reader.ReadString('\n')

	return line, err == nil
}

// Close ends the connection.
func (c *Conn) Close() error {
	return c.conn.Close()
}
