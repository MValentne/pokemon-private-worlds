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
	"path/filepath"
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
	BaseSHA256   string `yaml:"base_sha256"`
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
		"package_id":           m.PackageID,
		"package_version":      m.PackageVersion,
		"platform":             m.Platform,
		"rom.filename":         m.ROM.Filename,
		"rom.base_sha256":      m.ROM.BaseSHA256,
		"rom.result_sha256":    m.ROM.ResultSHA256,
		"adapter.id":           m.Adapter.ID,
		"adapter.version":      m.Adapter.Version,
		"emulator.core":        m.Emulator.Core,
		"emulator.version":     m.Emulator.Version,
	}
	for field, value := range required {
		if value == "" || value == "PENDIENTE" {
			return Manifest{}, fmt.Errorf("manifest: campo obligatorio %q ausente o sin verificar", field)
		}
	}
	if !validSHA256Hex(m.ROM.BaseSHA256) || !validSHA256Hex(m.ROM.ResultSHA256) {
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

// ApplyPatch valida el hash de la ROM base antes de aplicar un parche IPS y
// escribe el resultado de forma atómica. Otros formatos (p. ej. BPS) requieren
// soporte explícito antes de habilitarse.
func ApplyPatch(basePath, patchPath, outPath, expectedBaseSHA256 string) error {
	ok, err := VerifySHA256(basePath, expectedBaseSHA256)
	if err != nil {
		return fmt.Errorf("verificar rom base: %w", err)
	}
	if !ok {
		return errors.New("la rom base no coincide con el sha256 esperado")
	}
	base, err := os.ReadFile(basePath)
	if err != nil {
		return err
	}
	patch, err := os.ReadFile(patchPath)
	if err != nil {
		return err
	}
	result, err := applyIPS(base, patch)
	if err != nil {
		return err
	}
	tmp, err := os.CreateTemp(filepath.Dir(outPath), ".patch-*")
	if err != nil {
		return err
	}
	defer os.Remove(tmp.Name())
	if _, err := tmp.Write(result); err != nil {
		tmp.Close()
		return err
	}
	if err := tmp.Close(); err != nil {
		return err
	}
	return os.Rename(tmp.Name(), outPath)
}

func applyIPS(base, patch []byte) ([]byte, error) {
	if len(patch) < 12 || string(patch[:5]) != "PATCH" {
		return nil, errors.New("formato de parche no soportado: se requiere IPS")
	}
	out := append([]byte(nil), base...)
	for i := 5; i < len(patch); {
		if string(patch[i:]) == "EOF" {
			return out, nil
		}
		if i+5 > len(patch) {
			return nil, errors.New("parche IPS truncado")
		}
		offset := int(patch[i])<<16 | int(patch[i+1])<<8 | int(patch[i+2])
		size := int(patch[i+3])<<8 | int(patch[i+4])
		i += 5
		if i+size > len(patch) {
			return nil, errors.New("parche IPS truncado en los datos")
		}
		if offset+size > len(out) {
			if offset > len(out) {
				return nil, errors.New("parche IPS excede el tamaño de la ROM base")
			}
			out = append(out, make([]byte, offset+size-len(out))...)
		}
		copy(out[offset:offset+size], patch[i:i+size])
		i += size
	}
	return nil, errors.New("parche IPS sin marcador EOF")
}
