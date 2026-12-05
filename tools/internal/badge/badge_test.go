package badge

import (
	"strings"
	"testing"
)

// render draws a badge's rows as text.
func render(b Badge) string {
	return strings.Join(b.Rows(), "\n")
}

func TestCells(t *testing.T) {
	tests := []struct {
		size int
		want string
	}{
		{16, strings.Join([]string{
			" +++++ ",
			"+.....+",
			"+.#.#.+",
			"+.#.#.+",
			"+..#..+",
			"+.#.#.+",
			"+.#.#.+",
			"+.....+",
			" +++++ ",
		}, "\n")},
		{32, strings.Join([]string{
			" +++++++++++++++++++++ ",
			"+.....................+",
			"+.#.#.##..#....#..###.+",
			"+.#.#.#.#.#...#.#..#..+",
			"+..#..##..#...###..#..+",
			"+.#.#.#...#...#.#..#..+",
			"+.#.#.#...###.#.#..#..+",
			"+.....................+",
			" +++++++++++++++++++++ ",
		}, "\n")},
	}
	for _, test := range tests {
		b, ok := ForSize(test.size)
		if !ok {
			t.Fatalf("no badge for size %d", test.size)
		}

		if got := render(b); got != test.want {
			t.Errorf("size %d:\n%s\nwant:\n%s", test.size, got, test.want)
		}
	}
}

func TestForSize(t *testing.T) {
	for _, size := range []int{16, 32, 48} {
		b, ok := ForSize(size)
		if !ok {
			t.Errorf("no badge for size %d", size)

			continue
		}

		if b.Bounds.Max.X > size || b.Bounds.Max.Y > size || b.Bounds.Empty() {
			t.Errorf("size %d: badge %v is outside the icon", size, b.Bounds)
		}
	}

	for _, size := range []int{0, 24, 64, 256} {
		if _, ok := ForSize(size); ok {
			t.Errorf("size %d has a badge", size)
		}
	}
}

func TestHeader(t *testing.T) {
	got, err := Header(16)
	if err != nil {
		t.Fatal(err)
	}

	want := strings.Join([]string{
		"// Made by tools/cmd/icon: the 16-pixel app icon's badge.",
		"#define M59_BADGE_WIDTH 7",
		"#define M59_BADGE_HEIGHT 9",
		"// The colours of its outline, inside and text, as COLORREFs.",
		"#define M59_BADGE_EDGE 0x0054260E",
		"#define M59_BADGE_FILL 0x00CC6624",
		"#define M59_BADGE_MARK 0x00FFFFFF",
		"// A character per pixel: '+' outline, '.' inside, '#' text, ' ' none.",
		"static const char *const m59_badge[M59_BADGE_HEIGHT] = {",
		`   " +++++ ",`,
		`   "+.....+",`,
		`   "+.#.#.+",`,
		`   "+.#.#.+",`,
		`   "+..#..+",`,
		`   "+.#.#.+",`,
		`   "+.#.#.+",`,
		`   "+.....+",`,
		`   " +++++ ",`,
		"};",
		"",
	}, "\n")
	if string(got) != want {
		t.Errorf("got:\n%s\nwant:\n%s", got, want)
	}

	if _, err := Header(24); err == nil {
		t.Error("a size without a badge made a header")
	}
}
