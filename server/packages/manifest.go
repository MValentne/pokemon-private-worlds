// Package packages carga manifiestos versionados de juegos y verifica la
// integridad de los archivos antes de permitir el ingreso a una sala.
package packages

import (
	"crypto/sha256"
	"crypto/subtle"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"os"
	"strings"

	"gopkg.in/yaml.v3"
)

type Manifest struct {
	PackageID      string            `yaml:"package_id"`
	PackageVersion string            `yaml:"package_version"`
	Platform       string            `yaml:"platform"`
	ROM            ROMInfo           `yaml:"rom"`
	Adapter        AdapterInfo       `yaml:"adapter"`
	Emulator       EmulatorInfo      `yaml:"emulator"`
	Compatibility  map[string]string `yaml:"compatibility"`
}

type ROMInfo struct {
	Filename     string `yaml:"filename"`
	ResultSHA256 string `yaml:"result_sha256"`
}

type AdapterInfo struct {
	ID      string `yaml:"id"`
	Version string `yaml:"version"`
}

type EmulatorInfo struct {
	Core    string `yaml:"core"`
	Version string `yaml:"version"`
}

func LoadManifest(data []byte) (Manifest, error) {
	var m Manifest
	if err := yaml.Unmarshal(data, &m); err != nil {
		return Manifest{}, fmt.Errorf("parse manifest: %w", err)
	}
	required := map[string]string{
		"package_id":        m.PackageID,
		"package_version":   m.PackageVersion,
		"platform":          m.Platform,
		"rom.filename":      m.ROM.Filename,
		"rom.result_sha256": m.ROM.ResultSHA256,
		"adapter.id":        m.Adapter.ID,
		"adapter.version":   m.Adapter.Version,
		"emulator.core":     m.Emulator.Core,
		"emulator.version":  m.Emulator.Version,
	}
	for field, value := range required {
		if value == "" || value == "PENDIENTE" {
			return Manifest{}, fmt.Errorf("manifest: campo obligatorio %q ausente o sin verificar", field)
		}
	}
	if !validSHA256Hex(m.ROM.ResultSHA256) {
		return Manifest{}, errors.New("manifest: sha256 de ROM inválido")
	}
	return m, nil
}

func validSHA256Hex(s string) bool {
	if len(s) != sha256.Size*2 {
		return false
	}
	_, err := hex.DecodeString(strings.ToLower(s))
	return err == nil
}

func VerifySHA256(path, expected string) (bool, error) {
	if !validSHA256Hex(expected) {
		return false, errors.New("expected sha256 inválido")
	}
	f, err := os.Open(path)
	if err != nil {
		return false, err
	}
	defer f.Close()
	h := sha256.New()
	if _, err := io.Copy(h, f); err != nil {
		return false, err
	}
	got := hex.EncodeToString(h.Sum(nil))
	return subtle.ConstantTimeCompare([]byte(strings.ToLower(got)), []byte(strings.ToLower(expected))) == 1, nil
}
