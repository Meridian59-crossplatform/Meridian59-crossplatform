// Package ico reads and writes Windows icon files (.ico) whose images are
// stored as bitmaps: 4, 8 or 32 bits per pixel to read, 32 bits to write.
package ico

import (
	"encoding/binary"
	"errors"
	"fmt"
	"image"
	"image/color"
	"sort"
)

const (
	fileHeaderSize = 6
	entrySize      = 16
	bitmapHeader   = 40
	// maxSize is the widest image an icon holds; its directory says 0 for it.
	maxSize = 256
	// rowBits is what a row's size in bits is a multiple of.
	rowBits      = 32
	bitsPerByte  = 8
	paletteEntry = 4 // bytes: blue, green, red, unused
	pixelSize    = 4 // bytes of a pixel with an alpha channel
	opaque       = 0xff
	// heights is how many times an image's height its bitmap's header says:
	// the pixels' and the mask's.
	heights = 2
	// leftmost is the bit of a mask's byte for the leftmost of its pixels.
	leftmost = 0x80
)

// The colour depths, in bits per pixel: two with a palette and a mask, and
// one with an alpha channel.
const (
	depth16Colors  = 4
	depth256Colors = 8
	depthAlpha     = 32
)

// stride returns the size in bytes of a bitmap's row of so many bits.
func stride(bits int) int {
	return (bits + rowBits - 1) / rowBits * (rowBits / bitsPerByte)
}

// Image describes one image of an icon file.
type Image struct {
	// Width is the image's width (and height) in pixels.
	Width int
	// Bits is its colour depth in bits per pixel.
	Bits int

	offset int
}

// File is a parsed icon file.
type File struct {
	// Images lists the file's images, best first: wider, then deeper.
	Images []Image

	data []byte
}

// Parse reads an icon file's directory.
func Parse(data []byte) (*File, error) {
	if len(data) < fileHeaderSize {
		return nil, errors.New("too short for an icon header")
	}

	count := int(binary.LittleEndian.Uint16(data[4:]))
	if len(data) < fileHeaderSize+count*entrySize {
		return nil, errors.New("truncated icon directory")
	}

	images := make([]Image, 0, count)
	for i := range count {
		entry := data[fileHeaderSize+i*entrySize:]

		width := int(entry[0])
		if width == 0 {
			width = maxSize
		}

		offset := int(binary.LittleEndian.Uint32(entry[12:]))
		if offset < 0 || offset+bitmapHeader > len(data) {
			return nil, fmt.Errorf("image %d: its bitmap header is outside the file", i)
		}

		bits := int(binary.LittleEndian.Uint16(data[offset+14:]))
		images = append(images, Image{Width: width, Bits: bits, offset: offset})
	}

	sort.SliceStable(images, func(i, j int) bool {
		a, b := images[i], images[j]
		if a.Width != b.Width {
			return a.Width > b.Width
		}

		if a.Bits != b.Bits {
			return a.Bits > b.Bits
		}

		return a.offset > b.offset
	})

	return &File{Images: images, data: data}, nil
}

// Find returns the best image of the given width.
func (f *File) Find(width int) (Image, bool) {
	for _, img := range f.Images {
		if img.Width == width {
			return img, true
		}
	}

	return Image{}, false
}

// Decode returns an image's pixels, transparent where its mask says so (or,
// for a 32-bit image, where its alpha channel does).
func (f *File) Decode(img Image) (*image.NRGBA, error) {
	data := f.data
	header := data[img.offset:]
	headerSize := int(binary.LittleEndian.Uint32(header))
	width := img.Width
	height := int(int32(binary.LittleEndian.Uint32(header[8:]))) / heights //nolint:gosec // a signed field's bits

	bits := img.Bits
	if bits != depth16Colors && bits != depth256Colors && bits != depthAlpha {
		return nil, fmt.Errorf("%d bits per pixel is not supported", bits)
	}

	if height <= 0 {
		return nil, fmt.Errorf("invalid height %d", height)
	}

	colors := int(binary.LittleEndian.Uint32(header[32:]))
	if colors == 0 && bits <= depth256Colors {
		colors = 1 << bits
	}

	pos := img.offset + headerSize
	b := stored{bits: bits, stride: stride(width * bits), maskStride: stride(width)}

	need := pos + colors*paletteEntry + b.stride*height
	if bits != depthAlpha {
		need += b.maskStride * height
	}

	if headerSize < bitmapHeader || colors < 0 || need > len(data) {
		return nil, errors.New("truncated image")
	}

	b.palette = make([]color.NRGBA, colors)
	for i := range b.palette {
		entry := data[pos+i*paletteEntry:]
		b.palette[i] = color.NRGBA{R: entry[2], G: entry[1], B: entry[0], A: opaque}
	}

	pos += colors * paletteEntry
	b.xor = data[pos : pos+b.stride*height]
	b.mask = data[pos+b.stride*height:]

	out := image.NewNRGBA(image.Rect(0, 0, width, height))
	for y := range height {
		row := height - 1 - y // bitmaps are stored bottom row first

		for x := range width {
			c, err := b.at(x, row)
			if err != nil {
				return nil, fmt.Errorf("pixel %d,%d: %w", x, y, err)
			}

			out.SetNRGBA(x, y, c)
		}
	}

	return out, nil
}

// stored is an image as its file stores it: rows of pixels, which are
// colours or indices into a palette, and for an image with a palette rows of
// mask bits.
type stored struct {
	bits               int
	palette            []color.NRGBA
	xor, mask          []byte
	stride, maskStride int
}

// at returns the pixel in a column of a stored row.
func (b stored) at(x, row int) (color.NRGBA, error) {
	if b.bits == depthAlpha {
		p := b.xor[row*b.stride+x*pixelSize:]

		return color.NRGBA{R: p[2], G: p[1], B: p[0], A: p[3]}, nil
	}

	var index int
	if b.bits == depth256Colors {
		index = int(b.xor[row*b.stride+x])
	} else {
		index = int(b.xor[row*b.stride+x/2])
		if x%2 == 0 {
			index >>= 4
		}

		index &= 15
	}

	if index >= len(b.palette) {
		return color.NRGBA{}, fmt.Errorf("colour %d is not in the palette", index)
	}

	c := b.palette[index]
	if b.mask[row*b.maskStride+x/bitsPerByte]&(leftmost>>(x%bitsPerByte)) != 0 {
		c.A = 0
	}

	return c, nil
}

// Encode returns an icon file of the given square images, each stored as a
// 32-bit bitmap with a mask that is set where the image is fully transparent.
func Encode(images []*image.NRGBA) ([]byte, error) {
	out := make([]byte, fileHeaderSize, fileHeaderSize+entrySize*len(images))
	binary.LittleEndian.PutUint16(out[2:], 1)
	binary.LittleEndian.PutUint16(out[4:], uint16(len(images))) //nolint:gosec // an icon's few sizes

	var bodies []byte

	offset := fileHeaderSize + entrySize*len(images)
	for i, img := range images {
		size := img.Bounds().Dx()
		if size != img.Bounds().Dy() || size < 1 || size > maxSize {
			return nil, fmt.Errorf("image %d: %dx%d is not a square of at most 256 pixels", i, size, img.Bounds().Dy())
		}

		body := encodeBitmap(img, size)
		entry := make([]byte, entrySize)
		entry[0], entry[1] = byte(size%maxSize), byte(size%maxSize)
		binary.LittleEndian.PutUint16(entry[4:], 1)
		binary.LittleEndian.PutUint16(entry[6:], depthAlpha)
		put32(entry[8:], len(body))
		put32(entry[12:], offset)
		out = append(out, entry...)
		bodies = append(bodies, body...)
		offset += len(body)
	}

	return append(out, bodies...), nil
}

// put32 writes one of an icon file's sizes or offsets.
func put32(b []byte, v int) {
	binary.LittleEndian.PutUint32(b, uint32(v)) //nolint:gosec // of images of at most 256 pixels
}

// encodeBitmap returns an image as an icon's bitmap: the header, the pixels
// and the mask, both bottom row first.
func encodeBitmap(img *image.NRGBA, size int) []byte {
	maskStride := stride(size)
	body := make([]byte, bitmapHeader, bitmapHeader+size*size*pixelSize+size*maskStride)
	put32(body, bitmapHeader)
	put32(body[4:], size)
	put32(body[8:], size*heights)
	binary.LittleEndian.PutUint16(body[12:], 1)
	binary.LittleEndian.PutUint16(body[14:], depthAlpha)

	origin := img.Bounds().Min

	for y := size - 1; y >= 0; y-- {
		for x := range size {
			c := img.NRGBAAt(origin.X+x, origin.Y+y)
			body = append(body, c.B, c.G, c.R, c.A)
		}
	}

	for y := size - 1; y >= 0; y-- {
		line := make([]byte, maskStride)

		for x := range size {
			if img.NRGBAAt(origin.X+x, origin.Y+y).A == 0 {
				line[x/bitsPerByte] |= leftmost >> (x % bitsPerByte)
			}
		}

		body = append(body, line...)
	}

	return body
}
