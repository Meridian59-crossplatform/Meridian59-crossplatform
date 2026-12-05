package fonttables

import (
	"compress/gzip"
	"os"
	"strings"
	"testing"
)

// TestGenerate makes the tables the layer is built with
// (win32/domain/gdi32/fonttables.inc) again.  testdata/fontprobe.csv.gz holds
// fontprobe records that give exactly those tables.
func TestGenerate(t *testing.T) {
	file, err := os.Open("testdata/fontprobe.csv.gz")
	if err != nil {
		t.Fatal(err)
	}
	defer func() { _ = file.Close() }()

	probe, err := gzip.NewReader(file)
	if err != nil {
		t.Fatal(err)
	}

	got, err := Generate(probe)
	if err != nil {
		t.Fatal(err)
	}

	want, err := os.ReadFile("../../../win32/domain/gdi32/fonttables.inc")
	if err != nil {
		t.Fatal(err)
	}

	if got == string(want) {
		return
	}

	gotLines, wantLines := strings.Split(got, "\n"), strings.Split(string(want), "\n")
	for i := range min(len(gotLines), len(wantLines)) {
		if gotLines[i] != wantLines[i] {
			t.Fatalf("line %d:\n got %s\nwant %s", i+1, gotLines[i], wantLines[i])
		}
	}

	t.Fatalf("%d lines, want %d", len(gotLines), len(wantLines))
}

func TestScaleOf(t *testing.T) {
	sizes := []rasterSize{
		{13, 11, 2, 0, 5, 11, 400},
		{16, 13, 3, 0, 7, 14, 400},
		{20, 16, 4, 0, 8, 16, 400},
		{20, 16, 4, 0, 8, 18, 400},
		{26, 22, 4, 0, 9, 20, 400},
	}

	tests := []struct {
		name                 string
		realized             request
		size                 int // index in sizes, or -1 for none
		vertical, horizontal int
	}{
		{"a size itself", request{height: 16, ascent: 13, internal: 3, average: 7}, 1, 1, 1},
		{"the first of two sizes alike", request{height: 20, ascent: 16, internal: 4, average: 8}, 2, 1, 1},
		{"the smallest vertical scale", request{height: 26, ascent: 22, internal: 4, average: 9}, 4, 1, 1},
		{"doubled", request{height: 26, ascent: 22, internal: 4, average: 10}, 0, 2, 2},
		{"tripled", request{height: 48, ascent: 39, internal: 9, average: 21}, 1, 3, 3},
		{"wider than tall", request{height: 16, ascent: 13, internal: 3, average: 14}, 1, 1, 2},
		{"taller than wide", request{height: 32, ascent: 26, internal: 6, average: 7}, 1, 2, 1},
		{"no such size", request{height: 17, ascent: 13, internal: 3, average: 7}, -1, 0, 0},
		{"no such width", request{height: 16, ascent: 13, internal: 3, average: 5}, -1, 0, 0},
	}
	for _, test := range tests {
		run, ok := scaleOf(test.realized, sizes)
		if ok != (test.size >= 0) {
			t.Errorf("%s: found = %v", test.name, ok)

			continue
		}

		if ok && (run.size != sizes[test.size] || run.vertical != test.vertical || run.horizontal != test.horizontal) {
			t.Errorf("%s: %v scaled %dx%d, want %v scaled %dx%d", test.name, run.size, run.vertical, run.horizontal,
				sizes[test.size], test.vertical, test.horizontal)
		}
	}
}

func TestRound(t *testing.T) {
	for x, want := range map[float64]int{0: 0, 0.49: 0, 0.5: 1, 1.5: 2, 2.5: 3, -0.5: 0, -0.51: -1, -1.5: -1} {
		if got := round(x); got != want {
			t.Errorf("round(%v) = %d, want %d", x, got, want)
		}
	}
}

func TestGenerateInvalid(t *testing.T) {
	tests := []struct {
		name, probe, want string
	}{
		{"a record cut short", "req,1,400,0,0,0,Arial\n", "no column 8"},
		{"a value that is no number", "os2,Arial,400,x,1,1,1\n", "column 3"},
		{"a height no size scales to", "size,MS Sans Serif,0,13,11,2,2,0,5,11,400\n" +
			"req,5,400,0,0,0,MS Sans Serif,MS Sans Serif,14,11,3,2,0,5,11,400,0,0,0\n",
			"MS Sans Serif 5: no size scales to"},
		{"no TrueType faces", "", "Arial 400: no os2 record"},
	}
	for _, test := range tests {
		_, err := Generate(strings.NewReader(test.probe))
		if err == nil || !strings.Contains(err.Error(), test.want) {
			t.Errorf("%s: %v, want an error with %q", test.name, err, test.want)
		}
	}
}
