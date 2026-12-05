package ico

import (
	"bytes"
	"encoding/binary"
	"image"
	"image/color"
	"testing"
)

// bitmap returns an icon image of the given depth: a 2x2 picture whose top
// row is palette entries 1 and 2 and whose bottom row is entry 3 and a
// masked-out pixel.
func bitmap(bits int) []byte {
	header := make([]byte, 40)
	binary.LittleEndian.PutUint32(header, 40)
	binary.LittleEndian.PutUint32(header[4:], 2)
	binary.LittleEndian.PutUint32(header[8:], 4) // pixels and mask
	binary.LittleEndian.PutUint16(header[12:], 1)
	binary.LittleEndian.PutUint16(header[14:], uint16(bits))

	palette := []byte{0, 0, 0, 0, 30, 20, 10, 0, 60, 50, 40, 0, 90, 80, 70, 0} // blue, green, red

	var pixels []byte

	switch bits {
	case 4:
		binary.LittleEndian.PutUint32(header[32:], 4)

		pixels = []byte{0x30, 0, 0, 0, 0x12, 0, 0, 0} // bottom row first
	case 8:
		binary.LittleEndian.PutUint32(header[32:], 4)

		pixels = []byte{3, 0, 0, 0, 1, 2, 0, 0}
	case 32:
		palette = nil
		pixels = []byte{90, 80, 70, 255, 0, 0, 0, 0, 30, 20, 10, 255, 60, 50, 40, 255}
	}

	mask := []byte{0x40, 0, 0, 0, 0, 0, 0, 0}

	return bytes.Join([][]byte{header, palette, pixels, mask}, nil)
}

// file returns an icon file of the given images, each 2 pixels wide unless
// its entry's width says otherwise.
func file(widths []int, bodies ...[]byte) []byte {
	header := make([]byte, 6)
	binary.LittleEndian.PutUint16(header[2:], 1)
	binary.LittleEndian.PutUint16(header[4:], uint16(len(bodies)))

	parts := [][]byte{header}

	offset := 6 + 16*len(bodies)
	for i, body := range bodies {
		entry := make([]byte, 16)
		entry[0], entry[1] = byte(widths[i]), byte(widths[i])
		binary.LittleEndian.PutUint32(entry[8:], uint32(len(body)))
		binary.LittleEndian.PutUint32(entry[12:], uint32(offset))
		parts = append(parts, entry)
		offset += len(body)
	}

	return bytes.Join(append(parts, bodies...), nil)
}

func TestDecode(t *testing.T) {
	want := []color.NRGBA{{10, 20, 30, 255}, {40, 50, 60, 255}, {70, 80, 90, 255}, {0, 0, 0, 0}}

	for _, bits := range []int{4, 8, 32} {
		f, err := Parse(file([]int{2}, bitmap(bits)))
		if err != nil {
			t.Fatalf("%d bits: Parse: %v", bits, err)
		}

		if got := f.Images[0]; got.Width != 2 || got.Bits != bits {
			t.Errorf("%d bits: image is %dx%d, %d bits", bits, got.Width, got.Width, got.Bits)
		}

		img, err := f.Decode(f.Images[0])
		if err != nil {
			t.Fatalf("%d bits: Decode: %v", bits, err)
		}

		for i, c := range want {
			if got := img.NRGBAAt(i%2, i/2); got != c {
				t.Errorf("%d bits: pixel %d,%d = %v, want %v", bits, i%2, i/2, got, c)
			}
		}
	}
}

func TestParseOrdersBestFirst(t *testing.T) {
	f, err := Parse(file([]int{2, 0, 2, 2}, bitmap(4), bitmap(8), bitmap(32), bitmap(8)))
	if err != nil {
		t.Fatal(err)
	}

	type key struct{ width, bits int }

	want := []key{{256, 8}, {2, 32}, {2, 8}, {2, 4}}
	for i, img := range f.Images {
		if got := (key{img.Width, img.Bits}); got != want[i] {
			t.Errorf("image %d is %v, want %v", i, got, want[i])
		}
	}

	if best, ok := f.Find(2); !ok || best.Bits != 32 {
		t.Errorf("Find(2) = %v, %v, want the 32-bit image", best, ok)
	}

	if _, ok := f.Find(48); ok {
		t.Error("Find(48) found an image")
	}
}

func TestInvalid(t *testing.T) {
	whole := file([]int{2}, bitmap(8))

	tests := []struct {
		name string
		data []byte
	}{
		{"empty", nil},
		{"directory cut short", whole[:10]},
		{"image outside the file", whole[:30]},
	}
	for _, test := range tests {
		if _, err := Parse(test.data); err == nil {
			t.Errorf("%s: Parse succeeded", test.name)
		}
	}

	f, err := Parse(whole[:len(whole)-4])
	if err != nil {
		t.Fatal(err)
	}

	if _, err = f.Decode(f.Images[0]); err == nil {
		t.Error("Decode succeeded on an image cut short")
	}

	f, err = Parse(file([]int{2}, bitmap(24)))
	if err != nil {
		t.Fatal(err)
	}

	if _, err := f.Decode(f.Images[0]); err == nil {
		t.Error("Decode succeeded on a 24-bit image")
	}
}

func TestEncodeRoundTrip(t *testing.T) {
	sizes := []int{1, 16, 33, 256}
	images := make([]*image.NRGBA, 0, len(sizes))

	for _, size := range sizes {
		img := image.NewNRGBA(image.Rect(0, 0, size, size))
		for i := range img.Pix {
			img.Pix[i] = byte(i * 7)
		}

		images = append(images, img)
	}

	data, err := Encode(images)
	if err != nil {
		t.Fatal(err)
	}

	f, err := Parse(data)
	if err != nil {
		t.Fatal(err)
	}

	for _, want := range images {
		size := want.Bounds().Dx()

		source, ok := f.Find(size)
		if !ok {
			t.Fatalf("no %d-pixel image", size)
		}

		got, err := f.Decode(source)
		if err != nil {
			t.Fatalf("%d pixels: %v", size, err)
		}

		if !bytes.Equal(got.Pix, want.Pix) {
			t.Errorf("%d pixels: decoded pixels differ", size)
		}
	}
}

func TestEncodeLayout(t *testing.T) {
	img := image.NewNRGBA(image.Rect(0, 0, 2, 2))
	img.SetNRGBA(0, 0, color.NRGBA{1, 2, 3, 4})
	img.SetNRGBA(1, 1, color.NRGBA{5, 6, 7, 8})

	data, err := Encode([]*image.NRGBA{img})
	if err != nil {
		t.Fatal(err)
	}

	want := bytes.Join([][]byte{
		{0, 0, 1, 0, 1, 0}, // icon, one image
		{2, 2, 0, 0, 1, 0, 32, 0, 64, 0, 0, 0, 22, 0, 0, 0}, // 2x2, 32 bits, 64 bytes at 22
		{40, 0, 0, 0, 2, 0, 0, 0, 4, 0, 0, 0, 1, 0, 32, 0}, make([]byte, 24),
		{0, 0, 0, 0, 7, 6, 5, 8}, {3, 2, 1, 4, 0, 0, 0, 0}, // bottom row first, blue first
		{0x80, 0, 0, 0}, {0x40, 0, 0, 0}, // set where alpha is 0
	}, nil)
	if !bytes.Equal(data, want) {
		t.Errorf("Encode:\n got %v\nwant %v", data, want)
	}

	if _, err := Encode([]*image.NRGBA{image.NewNRGBA(image.Rect(0, 0, 2, 3))}); err == nil {
		t.Error("Encode accepted an image that isn't square")
	}
}
