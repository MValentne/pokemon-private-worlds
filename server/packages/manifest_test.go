package packages

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"os"
	"path/filepath"
	"testing"
)

const validManifestYAML = `package_id: pokemon_unbound
package_version: "2.1.3+build.4"
platform: gba
rom:
  filename: pokemon_unbound.gba
  base_sha256: "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
  result_sha256: "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
adapter:
  id: pokemon_unbound
  version: "1.0.0"
emulator:
  core: mgba
  version: "0.10.0"
compatibility:
  presence: true
`

func writeTemp(t *testing.T, data []byte) string {
	t.Helper()
	path := filepath.Join(t.TempDir(), "fixture.bin")
	if err := os.WriteFile(path, data, 0o600); err != nil {
		t.Fatalf("write fixture: %v", err)
	}
	return path
}

func sha256Hex(data []byte) string {
	sum := sha256.Sum256(data)
	return hex.EncodeToString(sum[:])
}

func TestLoadManifestRejectsMissingFields(t *testing.T) {
	missing := bytes.ReplaceAll([]byte(validManifestYAML),
		[]byte(`  result_sha256: "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"`), nil)
	if _, err := LoadManifest(missing); err == nil {
		t.Fatal("expected error for manifest without rom.result_sha256")
	}
	if _, err := LoadManifest([]byte(validManifestYAML)); err != nil {
		t.Fatalf("expected valid manifest to load: %v", err)
	}
}

func TestLoadManifestKeepsPackageVersionImmutable(t *testing.T) {
	m, err := LoadManifest([]byte(validManifestYAML))
	if err != nil {
		t.Fatalf("load manifest: %v", err)
	}
	if want := "2.1.3+build.4"; m.PackageVersion != want {
		t.Fatalf("package_version = %q, want %q", m.PackageVersion, want)
	}
}

func TestVerifySHA256MatchesKnownContent(t *testing.T) {
	content := []byte("rom base fixture")
	path := writeTemp(t, content)
	ok, err := VerifySHA256(path, sha256Hex(content))
	if err != nil || !ok {
		t.Fatalf("VerifySHA256 = (%v, %v), want (true, nil)", ok, err)
	}
}

func TestVerifySHA256RejectsDifferentContent(t *testing.T) {
	path := writeTemp(t, []byte("rom base fixture"))
	ok, err := VerifySHA256(path, sha256Hex([]byte("other rom")))
	if err != nil || ok {
		t.Fatalf("VerifySHA256 = (%v, %v), want (false, nil)", ok, err)
	}
}

// IPS: "PATCH" + 3-byte BE offset + 2-byte BE size + data + "EOF".
func ipsPatch(offset int, data []byte) []byte {
	var b bytes.Buffer
	b.WriteString("PATCH")
	b.Write([]byte{byte(offset >> 16), byte(offset >> 8), byte(offset), byte(len(data) >> 8), byte(len(data))})
	b.Write(data)
	b.WriteString("EOF")
	return b.Bytes()
}

func TestApplyPatchRejectsWrongBaseHash(t *testing.T) {
	base := writeTemp(t, []byte("original base rom"))
	patch := writeTemp(t, ipsPatch(9, []byte("XX")))
	out := filepath.Join(t.TempDir(), "result.gba")
	err := ApplyPatch(base, patch, out, sha256Hex([]byte("different rom")))
	if err == nil {
		t.Fatal("expected error when base hash does not match")
	}
	if _, statErr := os.Stat(out); !os.IsNotExist(statErr) {
		t.Fatalf("output file should not exist on hash mismatch, stat err = %v", statErr)
	}
}

func TestApplyIPSProducesExpectedBytes(t *testing.T) {
	baseData := []byte("original base rom")
	base := writeTemp(t, baseData)
	patch := writeTemp(t, ipsPatch(9, []byte("XX")))
	out := filepath.Join(t.TempDir(), "result.gba")
	if err := ApplyPatch(base, patch, out, sha256Hex(baseData)); err != nil {
		t.Fatalf("ApplyPatch: %v", err)
	}
	got, err := os.ReadFile(out)
	if err != nil {
		t.Fatalf("read result: %v", err)
	}
	want := []byte("original XXse rom")
	if !bytes.Equal(got, want) {
		t.Fatalf("patched = %q, want %q", got, want)
	}
}
