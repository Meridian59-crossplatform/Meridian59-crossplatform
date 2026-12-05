package maintenance

import (
	"context"
	"net"
	"reflect"
	"testing"
	"time"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/maintenance/maintenancetest"
)

const quiet = 50 * time.Millisecond

func dial(t *testing.T, address string) *Conn {
	t.Helper()

	conn, err := (Port{Address: address, Quiet: quiet}).Dial(context.Background(), 1, time.Millisecond)
	if err != nil {
		t.Fatal(err)
	}

	t.Cleanup(func() { _ = conn.Close() })

	return conn
}

func TestSend(t *testing.T) {
	fake := &maintenancetest.Port{Reply: func(command string) string {
		if command == "who" {
			return "Name  Act Ver Sess Port\r\nMaintenance  0  0  1\r\n"
		}

		return ""
	}}

	address, err := fake.Listen()
	if err != nil {
		t.Fatal(err)
	}
	defer func() { _ = fake.Close() }()

	conn := dial(t, address)

	reply, err := conn.Send("who")
	if err != nil {
		t.Fatal(err)
	}

	if want := "Name  Act Ver Sess Port\nMaintenance  0  0  1\n"; reply != want {
		t.Errorf("reply = %q, want %q", reply, want)
	}
	// The prompt after the first reply, which no newline ended, isn't part of
	// the next one.
	reply, err = conn.Send("save game")
	if err != nil {
		t.Fatal(err)
	}

	if reply != "" {
		t.Errorf("reply = %q, want none", reply)
	}

	if got, want := fake.Commands(), []string{"who", "save game"}; !reflect.DeepEqual(got, want) {
		t.Errorf("the server got %q, want %q", got, want)
	}
}

func TestSendAfterTheServerHungUp(t *testing.T) {
	listener, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}

	defer func() { _ = listener.Close() }()

	go func() {
		conn, acceptErr := listener.Accept()
		if acceptErr != nil {
			return
		}

		buf := make([]byte, 16)
		_, _ = conn.Read(buf)
		_, _ = conn.Write([]byte("bye\r\n"))
		_ = conn.Close()
	}()

	conn, err := (Port{Address: listener.Addr().String(), Quiet: quiet}).Dial(context.Background(), 1, time.Millisecond)
	if err != nil {
		t.Fatal(err)
	}
	defer func() { _ = conn.Close() }()
}

func TestDialWaitsForTheServer(t *testing.T) {
	// A free port: nothing listens on it once the listener is closed.
	listener, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}

	address := listener.Addr().String()
	_ = listener.Close()

	_, err = (Port{Address: address, Quiet: quiet}).Dial(context.Background(), 2, time.Millisecond)
	if err == nil {
		t.Fatal("connected to a closed port")
	}

	go func() {
		time.Sleep(50 * time.Millisecond)

		listener, listenErr := net.Listen("tcp", address)
		if listenErr != nil {
			return
		}
		defer func() { _ = listener.Close() }()

		conn, acceptErr := listener.Accept()
		if acceptErr != nil {
			return
		}

		time.Sleep(4 * quiet)

		_ = conn.Close()
	}()

	conn, err := (Port{Address: address, Quiet: quiet}).Dial(context.Background(), 200, 10*time.Millisecond)
	if err != nil {
		t.Fatal(err)
	}

	_ = conn.Close()
}

func TestDialStopsWhenCancelled(t *testing.T) {
	listener, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}

	address := listener.Addr().String()
	_ = listener.Close()

	ctx, cancel := context.WithCancel(context.Background())

	go func() {
		time.Sleep(20 * time.Millisecond)
		cancel()
	}()

	started := time.Now()

	if _, err := (Port{Address: address, Quiet: quiet}).Dial(ctx, 1000, time.Second); err == nil {
		t.Fatal("no error")
	}

	if time.Since(started) > 900*time.Millisecond {
		t.Error("kept waiting after it was cancelled")
	}
}
