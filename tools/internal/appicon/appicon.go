// Package appicon makes the app's icon from the client's own
// (clientd3d/bitmap/icon1.ico), marked as this fork's with the "XPLAT" badge
// and transparent where the client's mask is.  The 16, 32 and 48-pixel sizes
// are the client's images of that size with the badge drawn for it; every
// other size is the 48-pixel one scaled pixel by pixel.
package appicon

import (
	"bytes"
	"fmt"
	"image"
	"image/png"
	"os"
	"path/filepath"
	"strconv"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/badge"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/ico"
)

// baseSize is the size every size without an image of its own is scaled from.
const baseSize = 48

// Icon renders the app's icon at any size.
type Icon struct {
	file *ico.File
	base *image.NRGBA
}

// New reads the client's icon file.
func New(data []byte) (*Icon, error) {
	file, err := ico.Parse(data)
	if err != nil {
		return nil, err
	}

	icon := &Icon{file: file}
	if icon.base, err = icon.own(baseSize); err != nil {
		return nil, err
	}

	if icon.base == nil {
		return nil, fmt.Errorf("no %d-pixel image", baseSize)
	}

	return icon, nil
}

// Load reads the client's icon file from disk.
func Load(path string) (*Icon, error) {
	data, err := os.ReadFile(path) //nolint:gosec // the icon the build names
	if err != nil {
		return nil, err
	}

	icon, err := New(data)
	if err != nil {
		return nil, fmt.Errorf("%s: %w", path, err)
	}

	return icon, nil
}

// own returns the client's image of a size with that size's badge, or nil if
// the size has no badge or the client no image of it.
func (i *Icon) own(size int) (*image.NRGBA, error) {
	label, ok := badge.ForSize(size)
	if !ok {
		return nil, nil
	}

	source, ok := i.file.Find(size)
	if !ok {
		return nil, nil
	}

	img, err := i.file.Decode(source)
	if err != nil {
		return nil, fmt.Errorf("%d-pixel image: %w", size, err)
	}

	if !label.Bounds.In(img.Bounds()) {
		return nil, fmt.Errorf("%d-pixel image: the badge doesn't fit in %v", size, img.Bounds().Size())
	}

	for _, cell := range label.Cells() {
		img.SetNRGBA(label.Bounds.Min.X+cell.X, label.Bounds.Min.Y+cell.Y, cell.Kind.Color())
	}

	return img, nil
}

// Image returns the icon at the given size.
func (i *Icon) Image(size int) (*image.NRGBA, error) {
	if size < 1 {
		return nil, fmt.Errorf("invalid icon size %d", size)
	}

	img, err := i.own(size)
	if err != nil || img != nil {
		return img, err
	}

	return scaled(i.base, size), nil
}

// scaled returns a square image of the given size, each pixel the nearest one
// of the source above and to the left.
func scaled(src *image.NRGBA, size int) *image.NRGBA {
	width, height := src.Bounds().Dx(), src.Bounds().Dy()

	out := image.NewNRGBA(image.Rect(0, 0, size, size))
	for y := range size {
		for x := range size {
			out.SetNRGBA(x, y, src.NRGBAAt(x*width/size, y*height/size))
		}
	}

	return out
}

// PNG returns the icon at the given size as a PNG file.
func (i *Icon) PNG(size int) ([]byte, error) {
	img, err := i.Image(size)
	if err != nil {
		return nil, err
	}

	var out bytes.Buffer

	encoder := png.Encoder{CompressionLevel: png.BestCompression}
	if err := encoder.Encode(&out, img); err != nil {
		return nil, err
	}

	return out.Bytes(), nil
}

// WritePNGs writes <dir>/<size>.png for each size.
func (i *Icon) WritePNGs(dir string, sizes []int) error {
	for _, size := range sizes {
		data, err := i.PNG(size)
		if err != nil {
			return err
		}

		if err := artifact.WriteFile(filepath.Join(dir, strconv.Itoa(size)+".png"), data); err != nil {
			return err
		}
	}

	return nil
}

// ICO returns the icon as an icon file of its own, 16 to 256 pixels, for the
// program's windows.
func (i *Icon) ICO() ([]byte, error) {
	sizes := []int{16, 32, 48, 64, 128, 256}
	images := make([]*image.NRGBA, 0, len(sizes))

	for _, size := range sizes {
		img, err := i.Image(size)
		if err != nil {
			return nil, err
		}

		images = append(images, img)
	}

	data, err := ico.Encode(images)
	if err != nil {
		return nil, fmt.Errorf("encoding the icon: %w", err)
	}

	return data, nil
}
