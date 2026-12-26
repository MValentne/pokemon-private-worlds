// Package packages carga manifiestos versionados de juegos y verifica la
// integridad de los archivos antes de permitir el ingreso a una sala.
package packages

import (
	"bytes"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/binary"
	"encoding/hex"
	"errors"
	"fmt"
	"hash/crc32"
	"io"
	"math"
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
		"package_id":        m.PackageID,
		"package_version":   m.PackageVersion,
		"platform":          m.Platform,
		"rom.filename":      m.ROM.Filename,
		"rom.base_sha256":   m.ROM.BaseSHA256,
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

// ApplyPatch valida el hash de la ROM base antes de aplicar un parche IPS o UPS1
// y escribe el resultado de forma atómica. Otros formatos (p. ej. BPS) requieren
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
	var result []byte
	switch {
	case bytes.HasPrefix(patch, []byte("PATCH")):
		result, err = applyIPS(base, patch)
	case bytes.HasPrefix(patch, []byte("UPS1")):
		result, err = applyUPS(base, patch)
	default:
		err = errors.New("formato de parche no soportado: se requiere IPS o UPS1")
	}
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
		var data []byte
		if size == 0 { // RLE: repeticiones (2 bytes) y el byte a repetir
			if i+3 > len(patch) {
				return nil, errors.New("parche IPS truncado en un registro RLE")
			}
			size = int(patch[i])<<8 | int(patch[i+1])
			data = bytes.Repeat(patch[i+2:i+3], size)
			i += 3
		} else {
			if i+size > len(patch) {
				return nil, errors.New("parche IPS truncado en los datos")
			}
			data = patch[i : i+size]
			i += size
		}
		if offset+size > len(out) {
			if offset > len(out) {
				return nil, errors.New("parche IPS excede el tamaño de la ROM base")
			}
			out = append(out, make([]byte, offset+size-len(out))...)
		}
		copy(out[offset:offset+size], data)
	}
	return nil, errors.New("parche IPS sin marcador EOF")
}

const maxUPSROMSize = 128 << 20

func readUPSVarInt(data []byte, pos int) (uint64, int, error) {
	var result uint64
	var shift uint64 = 1
	for {
		if pos >= len(data) {
			return 0, pos, errors.New("parche UPS truncado en entero variable")
		}
		x := uint64(data[pos])
		pos++
		add := (x & 0x7f) * shift
		if math.MaxUint64-result < add {
			return 0, pos, errors.New("parche UPS con entero variable fuera de rango")
		}
		result += add
		if x&0x80 != 0 {
			return result, pos, nil
		}
		if shift > math.MaxUint64>>7 {
			return 0, pos, errors.New("parche UPS con entero variable fuera de rango")
		}
		shift <<= 7
		if math.MaxUint64-result < shift {
			return 0, pos, errors.New("parche UPS con entero variable fuera de rango")
		}
		result += shift
	}
}

func applyUPS(base, patch []byte) ([]byte, error) {
	const footerSize = 12
	if len(patch) < 4+2+footerSize || string(patch[:4]) != "UPS1" {
		return nil, errors.New("formato de parche no soportado o truncado: se requiere UPS1")
	}
	footerStart := len(patch) - footerSize
	expectedInputCRC := binary.LittleEndian.Uint32(patch[footerStart : footerStart+4])
	expectedOutputCRC := binary.LittleEndian.Uint32(patch[footerStart+4 : footerStart+8])
	expectedPatchCRC := binary.LittleEndian.Uint32(patch[footerStart+8 : footerStart+12])

	if crc32.ChecksumIEEE(patch[:len(patch)-4]) != expectedPatchCRC {
		return nil, errors.New("parche UPS corrupto: CRC32 del parche inválido")
	}
	if crc32.ChecksumIEEE(base) != expectedInputCRC {
		return nil, errors.New("la rom base no coincide con el CRC32 esperado por el parche UPS")
	}

	pos := 4
	body := patch[:footerStart]
	sourceSize, nextPos, err := readUPSVarInt(body, pos)
	if err != nil {
		return nil, err
	}
	pos = nextPos
	targetSize, nextPos, err := readUPSVarInt(body, pos)
	if err != nil {
		return nil, err
	}
	pos = nextPos

	if uint64(len(base)) != sourceSize {
		return nil, errors.New("el tamaño de la rom base no coincide con el parche UPS")
	}
	if targetSize > maxUPSROMSize {
		return nil, errors.New("el tamaño de salida declarado por el parche UPS excede el límite soportado")
	}

	out := make([]byte, int(targetSize))
	copy(out, base)

	var offset uint64
	for pos < len(body) {
		rel, nextPos, err := readUPSVarInt(body, pos)
		if err != nil {
			return nil, err
		}
		pos = nextPos
		if math.MaxUint64-offset < rel {
			return nil, errors.New("parche UPS con desplazamiento fuera de rango")
		}
		offset += rel
		if offset >= targetSize {
			return nil, errors.New("parche UPS con desplazamiento fuera del tamaño de salida")
		}
		terminated := false
		for pos < len(body) {
			b := body[pos]
			pos++
			if b == 0 {
				offset++
				terminated = true
				break
			}
			if offset >= targetSize {
				return nil, errors.New("parche UPS excede el tamaño de salida")
			}
			out[int(offset)] ^= b
			offset++
		}
		if !terminated {
			return nil, errors.New("parche UPS truncado: bloque sin terminador")
		}
	}

	if crc32.ChecksumIEEE(out) != expectedOutputCRC {
		return nil, errors.New("la rom resultante no coincide con el CRC32 esperado por el parche UPS")
	}
	return out, nil
}
