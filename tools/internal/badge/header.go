package badge

import (
	"fmt"
	"strings"
)

// kindMarks are the characters Rows draws each part of the badge with, by
// Kind.
const kindMarks = "+.#"

// Rows returns the badge's pixels as text, top row first: '+' for the
// outline, '.' for the inside, '#' for the text and ' ' for the four corners.
func (b Badge) Rows() []string {
	rows := make([][]byte, b.Bounds.Dy())
	for y := range rows {
		rows[y] = []byte(strings.Repeat(" ", b.Bounds.Dx()))
	}

	for _, cell := range b.Cells() {
		rows[cell.Y][cell.X] = kindMarks[cell.Kind]
	}

	lines := make([]string, len(rows))
	for y, row := range rows {
		lines[y] = string(row)
	}

	return lines
}

// Header returns the badge of an icon of the given size as a C header, for
// the client to draw over its splash screen: the badge's size, its colours as
// COLORREFs and its rows as Rows gives them.
func Header(size int) ([]byte, error) {
	b, ok := ForSize(size)
	if !ok {
		return nil, fmt.Errorf("no badge for a %d-pixel icon", size)
	}

	var out strings.Builder

	fmt.Fprintf(&out, "// Made by tools/cmd/icon: the %d-pixel app icon's badge.\n", size)
	fmt.Fprintf(&out, "#define M59_BADGE_WIDTH %d\n", b.Bounds.Dx())
	fmt.Fprintf(&out, "#define M59_BADGE_HEIGHT %d\n", b.Bounds.Dy())
	out.WriteString("// The colours of its outline, inside and text, as COLORREFs.\n")

	for _, part := range []struct {
		name string
		kind Kind
	}{{"EDGE", Edge}, {"FILL", Fill}, {"MARK", Mark}} {
		c := part.kind.Color()
		fmt.Fprintf(&out, "#define M59_BADGE_%s 0x00%02X%02X%02X\n", part.name, c.B, c.G, c.R)
	}

	fmt.Fprintf(&out, "// A character per pixel: '%c' outline, '%c' inside, '%c' text, ' ' none.\n",
		kindMarks[Edge], kindMarks[Fill], kindMarks[Mark])
	out.WriteString("static const char *const m59_badge[M59_BADGE_HEIGHT] = {\n")

	for _, row := range b.Rows() {
		fmt.Fprintf(&out, "   %q,\n", row)
	}

	out.WriteString("};\n")

	return []byte(out.String()), nil
}
