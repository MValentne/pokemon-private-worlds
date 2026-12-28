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
