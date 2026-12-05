package appicon

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"image"
	"image/draw"
	"image/png"
	"testing"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/ico"
)

// clientIcon is the icon the app's is made from, in the source tree.
const clientIcon = "../../../clientd3d/bitmap/icon1.ico"

func sum(data []byte) string {
	hash := sha256.Sum256(data)

	return hex.EncodeToString(hash[:])
}

// TestICO pins the icon file made from the client's icon.
func TestICO(t *testing.T) {
	icon, err := Load(clientIcon)
	if err != nil {
		t.Fatal(err)
	}

	data, err := icon.ICO()
	if err != nil {
		t.Fatal(err)
	}

	const want = "c669bc90c9afca4219ee588ad2c4ce2a50657b4a956d96bd1c8bb9b8b2795a63"
	if got := sum(data); got != want {
		t.Errorf("app.ico has SHA-256 %s, want %s", got, want)
	}

	file, err := ico.Parse(data)
	if err != nil {
		t.Fatal(err)
	}

	if len(file.Images) != 6 || file.Images[0].Width != 256 || file.Images[5].Width != 16 {
		t.Errorf("app.ico has images %v, want 6 from 256 to 16 pixels", file.Images)
	}
}

// TestPNG pins the pixels of each size made from the client's icon: the
// SHA-256 of its RGBA bytes, top row first.  The files' own bytes depend on
// the compressor.
func TestPNG(t *testing.T) {
	icon, err := Load(clientIcon)
	if err != nil {
		t.Fatal(err)
	}

	tests := []struct {
		size int
		want string
	}{
		{16, "9a08c8f6a99158751370c0a74f2f4771f39bbce5b1912ede306c8d82d9f399b1"},
		{32, "20288766b53f17ece1f0c2d9b1f9b8f325ffbfdcb1b220e7f21687046fe51200"},
		{48, "e0f8cf0d0f83e620abe1263043dba4d3090b9e1a45f486a04f900abb626bfe84"},
		{64, "1f84e560a51912e02daa3e28ba5e439caaa1d0513007cb011565bd7f5a35b802"},
		{128, "7704856fc521afee989e50892b866acf52d8c433a70cdf4870331a2e14a0603c"},
		{256, "51b5f94e878f3205810010b1d21c2f156e5c5f27ade840e27b5accdf0b7344c6"},
		{512, "c26f5f71c99e3cefdc726f584ab30ad7ecc1b4a72deea6a0534e014ae57d644e"},
		{1024, "f841d278c563544eb5983fee1e5729b509b8169e5277f752f453a4534719266a"},
	}
	for _, test := range tests {
		data, err := icon.PNG(test.size)
		if err != nil {
			t.Errorf("size %d: %v", test.size, err)

			continue
		}

		decoded, err := png.Decode(bytes.NewReader(data))
		if err != nil {
			t.Errorf("size %d: %v", test.size, err)

			continue
		}

		if decoded.Bounds() != image.Rect(0, 0, test.size, test.size) {
			t.Errorf("size %d: the PNG is %v", test.size, decoded.Bounds())

			continue
		}

		pixels := image.NewNRGBA(decoded.Bounds())
		draw.Draw(pixels, pixels.Bounds(), decoded, image.Point{}, draw.Src)

		if got := sum(pixels.Pix); got != test.want {
			t.Errorf("size %d: pixels have SHA-256 %s, want %s", test.size, got, test.want)
		}
	}
}

func TestScaled(t *testing.T) {
	src := image.NewNRGBA(image.Rect(0, 0, 2, 2))
	copy(src.Pix, []byte{1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4})

	tests := []struct {
		size int
		want []byte // the first channel of each pixel
	}{
		{1, []byte{1}},
		{2, []byte{1, 2, 3, 4}},
		{3, []byte{1, 1, 2, 1, 1, 2, 3, 3, 4}},
		{4, []byte{1, 1, 2, 2, 1, 1, 2, 2, 3, 3, 4, 4, 3, 3, 4, 4}},
	}
	for _, test := range tests {
		img := scaled(src, test.size)

		got := make([]byte, 0, len(test.want))
		for i := 0; i < len(img.Pix); i += 4 {
			got = append(got, img.Pix[i])
		}

		if !bytes.Equal(got, test.want) {
			t.Errorf("size %d: %v, want %v", test.size, got, test.want)
		}
	}
}

func TestInvalid(t *testing.T) {
	if _, err := New([]byte("not an icon")); err == nil {
		t.Error("New accepted a file that isn't an icon")
	}

	if _, err := New([]byte{0, 0, 1, 0, 0, 0}); err == nil {
		t.Error("New accepted an icon without a 48-pixel image")
	}

	icon, err := Load(clientIcon)
	if err != nil {
		t.Fatal(err)
	}

	if _, err := icon.Image(0); err == nil {
		t.Error("Image(0) succeeded")
	}
}
