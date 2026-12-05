// Package badge is the "XPLAT" (cross-platform) label that marks the app icon
// and the splash screen as this fork's: a blue label with white text in a 3x5
// pixel font, laid out for each icon size that has one.
package badge

import (
	"image"
	"image/color"
	"strings"
)

// Kind is the part of the badge a cell belongs to.
type Kind int

// The parts of a badge.
const (
	Edge Kind = iota // the label's outline
	Fill             // the label's inside
	Mark             // the text
)

// The parts' colours: red, green, blue and alpha.
var (
	edgeColor = color.NRGBA{14, 38, 84, 255}
	fillColor = color.NRGBA{36, 102, 204, 255}
	markColor = color.NRGBA{255, 255, 255, 255}
)

// Color returns the colour a part of the badge is drawn in.
func (k Kind) Color() color.NRGBA {
	switch k {
	case Edge:
		return edgeColor
	case Fill:
		return fillColor
	default:
		return markColor
	}
}

// Cell is one pixel of a badge, relative to the badge's top left corner.
type Cell struct {
	X, Y int
	Kind Kind
}

// Badge is the label's layout in an icon of one size.
type Badge struct {
	// Bounds is the label's rectangle in the icon.
	Bounds image.Rectangle
	// Text is what the label says.
	Text string
	// Origin is the top left corner of the text in the icon.
	Origin image.Point
}

// ForSize returns the badge of an icon of the given size, if that size has
// one of its own: the bottom right corner at 32 and 48 pixels, and "X" alone
// at 16.
func ForSize(size int) (Badge, bool) {
	l, ok := layouts[size]
	if !ok {
		return Badge{}, false
	}

	return Badge{
		Bounds: image.Rect(l.left, l.top, l.right, l.bottom),
		Text:   l.text,
		Origin: image.Pt(l.textLeft, l.textTop),
	}, true
}

// label is what the badge says where it has the room.
const label = "XPLAT"

// layouts are the badges by icon size: the label's rectangle, what it says
// and the text's top left corner.
var layouts = map[int]struct {
	left, top, right, bottom int
	text                     string
	textLeft, textTop        int
}{
	48: {21, 37, 48, 46, label, 25, 39},
	32: {9, 21, 32, 30, label, 11, 23},
	16: {9, 6, 16, 15, "X", 11, 8},
}

// Cells returns the badge's pixels: the label without its four corners, then
// the text, so drawing them in order leaves the text on top.
func (b Badge) Cells() []Cell {
	w, h := b.Bounds.Dx(), b.Bounds.Dy()

	cells := make([]Cell, 0, w*h)
	for y := range h {
		for x := range w {
			onRow, onColumn := y == 0 || y == h-1, x == 0 || x == w-1
			switch {
			case onRow && onColumn:
			case onRow || onColumn:
				cells = append(cells, Cell{X: x, Y: y, Kind: Edge})
			default:
				cells = append(cells, Cell{X: x, Y: y, Kind: Fill})
			}
		}
	}

	text := b.Origin.Sub(b.Bounds.Min)
	for i, letter := range b.Text {
		for row, line := range glyph(letter) {
			for column, cell := range line {
				if cell == '#' {
					cells = append(cells, Cell{X: text.X + i*4 + column, Y: text.Y + row, Kind: Mark})
				}
			}
		}
	}

	return cells
}

// glyph returns a letter's rows in the badge's font, or none for a letter the
// font lacks.
func glyph(letter rune) []string {
	return strings.Fields(glyphs[letter])
}

// glyphs are the font's letters, top row first.
var glyphs = map[rune]string{
	'X': "#.# #.# .#. #.# #.#",
	'P': "##. #.# ##. #.. #..",
	'L': "#.. #.. #.. #.. ###",
	'A': ".#. #.# ### #.# #.#",
	'T': "### .#. .#. .#. .#.",
}
