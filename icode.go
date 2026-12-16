package icode

import (
	"fmt"
	"regexp"
	"slices"
	"unicode/utf8"
)

const (
	Version   = 1
	checkBits = 12
)

const (
	kindSettings = 0
	kindWifi     = 1
)

const (
	typeUint = iota
	typeString
	typeList
	typeBits
)

const (
	fieldLayout     = 1
	fieldFilesystem = 2
	fieldSoftware   = 3
	fieldHostname   = 4
	fieldUsername   = 5
	fieldEncrypt    = 6
)

const fieldHidden = 1

type Settings struct {
	ICode      int      `json:"icode"`
	Timezone   string   `json:"timezone,omitempty"`
	Keyboard   string   `json:"keyboard,omitempty"`
	Locale     string   `json:"locale,omitempty"`
	Layout     string   `json:"layout,omitempty"`
	Filesystem string   `json:"filesystem,omitempty"`
	Software   []string `json:"software,omitempty"`
	Hostname   string   `json:"hostname,omitempty"`
	Username   string   `json:"username,omitempty"`
	Encrypt    bool     `json:"encrypt,omitempty"`
	Wifi       []Wifi   `json:"wifi,omitempty"`
}

type Wifi struct {
	Security string `json:"security"`
	SSID     string `json:"ssid"`
	Password string `json:"password,omitempty"`
	Hidden   bool   `json:"hidden,omitempty"`
}

type Error struct {
	Msg        string
	Incomplete bool
}

func (e *Error) Error() string {
	return e.Msg
}

func fail(format string, args ...any) error {
	return &Error{Msg: fmt.Sprintf(format, args...)}
}

var (
	hostnameRe = regexp.MustCompile(`^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$`)
	usernameRe = regexp.MustCompile(`^[a-z_][a-z0-9_-]{0,31}$`)
	hexKeyRe   = regexp.MustCompile(`^[0-9a-fA-F]{64}$`)
)

func lookup(r Registry, what, code string) (int, error) {
	i := r.Index(code)
	if i < 0 {
		return 0, fail("“%s” is not a known %s.", code, what)
	}
	return i, nil
}

func (s *Settings) hasSettings() bool {
	return s.Timezone != "" || s.Keyboard != "" || s.Locale != "" || s.Layout != "" || s.Filesystem != "" ||
		len(s.Software) > 0 || s.Hostname != "" || s.Username != "" || s.Encrypt
}

type field struct {
	w    *bitWriter
	prev int
}

func (f *field) tag(id, typ int) {
	f.w.varint(uint64((id-f.prev)<<2 | typ))
	f.prev = id
}

func encodeSettings(s *Settings) (*bitWriter, error) {
	w := &bitWriter{}
	w.varint(kindSettings)
	for _, c := range []struct {
		r          Registry
		what, code string
	}{{Timezones, "timezone", s.Timezone}, {Keyboards, "keyboard layout", s.Keyboard}, {Locales, "locale", s.Locale}} {
		if c.code == "" {
			w.varint(0)
			continue
		}
		i, err := lookup(c.r, c.what, c.code)
		if err != nil {
			return nil, err
		}
		w.varint(uint64(i + 1))
	}
	f := &field{w: w}
	if s.Layout != "" {
		i, err := lookup(Layouts, "disk layout", s.Layout)
		if err != nil {
			return nil, err
		}
		f.tag(fieldLayout, typeUint)
		w.varint(uint64(i))
	}
	if s.Filesystem != "" {
		i, err := lookup(Filesystems, "filesystem", s.Filesystem)
		if err != nil {
			return nil, err
		}
		f.tag(fieldFilesystem, typeUint)
		w.varint(uint64(i))
	}
	if len(s.Software) > 0 {
		var idx []int
		for _, a := range s.Software {
			i, err := lookup(Software, "kind of software", a)
			if err != nil {
				return nil, err
			}
			if slices.Contains(idx, i) {
				return nil, fail("“%s” is listed twice.", a)
			}
			idx = append(idx, i)
		}
		slices.Sort(idx)
		f.tag(fieldSoftware, typeList)
		w.varint(uint64(len(idx)))
		for _, i := range idx {
			w.varint(uint64(i))
		}
	}
	if s.Hostname != "" {
		if !hostnameRe.MatchString(s.Hostname) {
			return nil, fail("The hostname must be 1 to 63 lowercase letters, digits and dashes, not starting or ending with a dash.")
		}
		f.tag(fieldHostname, typeString)
		w.str(s.Hostname)
	}
	if s.Username != "" {
		if !usernameRe.MatchString(s.Username) {
			return nil, fail("The username must be 1 to 32 lowercase letters, digits, dashes and underscores, starting with a letter or underscore.")
		}
		f.tag(fieldUsername, typeString)
		w.str(s.Username)
	}
	if s.Encrypt {
		f.tag(fieldEncrypt, typeUint)
		w.varint(1)
	}
	return w, nil
}

func encodeWifi(n *Wifi) (*bitWriter, error) {
	sec, err := lookup(WifiSecurity, "Wi-Fi security", n.Security)
	if err != nil {
		return nil, err
	}
	if n.SSID == "" || len(n.SSID) > 32 || !utf8.ValidString(n.SSID) {
		return nil, fail("The Wi-Fi name must be 1 to 32 bytes of UTF-8.")
	}
	w := &bitWriter{}
	w.varint(kindWifi)
	w.varint(uint64(sec))
	w.str(n.SSID)
	if sec == 0 {
		if n.Password != "" {
			return nil, fail("An open Wi-Fi network has no password.")
		}
	} else {
		ok := len(n.Password) >= 8 && len(n.Password) <= 63
		for _, c := range []byte(n.Password) {
			ok = ok && c >= 0x20 && c < 0x7f
		}
		if !ok && !hexKeyRe.MatchString(n.Password) {
			return nil, fail("The Wi-Fi password must be 8 to 63 printable ASCII characters, or 64 hex digits.")
		}
		w.str(n.Password)
	}
	f := &field{w: w}
	if n.Hidden {
		f.tag(fieldHidden, typeUint)
		w.varint(1)
	}
	return w, nil
}

func sentence(payload *bitWriter) string {
	words := wordsFor(len(payload.bits) + checkBits)
	total := bitsFor(words)
	body := make([]byte, total-checkBits)
	copy(body, payload.bits)
	check := checksum(body, total)
	whiten(body, check)
	all := &bitWriter{}
	all.put(check, checkBits)
	all.bits = append(all.bits, body...)
	r := &bitReader{bits: all.bits}
	idx := make([]int, words)
	for i := range idx {
		v, _ := r.get(slots[i%unitWords].bits)
		idx[i] = int(v)
	}
	return render(idx)
}

func Encode(s Settings) ([]string, error) {
	var out []string
	if s.ICode != 0 && s.ICode != Version {
		return nil, fail("Only icode version %d is supported.", Version)
	}
	if s.hasSettings() || len(s.Wifi) == 0 {
		w, err := encodeSettings(&s)
		if err != nil {
			return nil, err
		}
		out = append(out, sentence(w))
	}
	for i := range s.Wifi {
		w, err := encodeWifi(&s.Wifi[i])
		if err != nil {
			return nil, err
		}
		out = append(out, sentence(w))
	}
	return out, nil
}

func unsentence(idx []int) (*bitReader, bool) {
	all := &bitWriter{}
	for i, d := range idx {
		all.put(uint64(d), slots[i%unitWords].bits)
	}
	r := &bitReader{bits: all.bits}
	check, _ := r.get(checkBits)
	body := slices.Clone(all.bits[checkBits:])
	whiten(body, check)
	if checksum(body, len(all.bits)) != check {
		return nil, false
	}
	return &bitReader{bits: body}, true
}

type decoded struct {
	kind     int
	settings Settings
	wifi     Wifi
	warnings []string
}

func registryValue(r Registry, what string, v uint64, d *decoded) string {
	if v >= uint64(len(r)) {
		d.warnings = append(d.warnings, fmt.Sprintf("The %s is newer than this decoder (number %d) and was left out.", what, v))
		return ""
	}
	return r[v].Code
}

func skipValue(r *bitReader, typ int) error {
	switch typ {
	case typeUint:
		_, err := r.varint()
		return err
	case typeString:
		_, err := r.str(1 << 16)
		return err
	case typeList:
		n, err := r.varint()
		for i := uint64(0); err == nil && i < n; i++ {
			_, err = r.varint()
		}
		return err
	default:
		n, err := r.varint()
		if err != nil {
			return err
		}
		if uint64(r.left()) < n {
			return errShort
		}
		r.pos += int(n)
		return nil
	}
}

func fields(r *bitReader, d *decoded, handle func(id, typ int) (bool, error)) error {
	prev := 0
	for r.left() >= 4 {
		tag, err := r.varint()
		if err != nil {
			return err
		}
		if tag == 0 {
			break
		}
		if tag>>2 == 0 {
			return fail("A field in the code is out of order.")
		}
		id, typ := prev+int(tag>>2), int(tag&3)
		prev = id
		known, err := handle(id, typ)
		if err != nil {
			return err
		}
		if !known {
			d.warnings = append(d.warnings, fmt.Sprintf("Setting number %d is newer than this decoder and was left out.", id))
			if err := skipValue(r, typ); err != nil {
				return err
			}
		}
	}
	for r.left() > 0 {
		if b, _ := r.get(1); b != 0 {
			return fail("The code has extra data at the end.")
		}
	}
	return nil
}

func wantType(id, typ, want int) error {
	if typ != want {
		return fail("Setting number %d has the wrong type.", id)
	}
	return nil
}

func decodePayload(r *bitReader) (*decoded, error) {
	d := &decoded{}
	kind, err := r.varint()
	if err != nil {
		return nil, err
	}
	d.kind = int(kind)
	switch kind {
	case kindSettings:
		s := &d.settings
		for _, c := range []struct {
			r    Registry
			what string
			dst  *string
		}{{Timezones, "timezone", &s.Timezone}, {Keyboards, "keyboard layout", &s.Keyboard}, {Locales, "locale", &s.Locale}} {
			v, err := r.varint()
			if err != nil {
				return nil, err
			}
			if v > 0 {
				*c.dst = registryValue(c.r, c.what, v-1, d)
			}
		}
		err = fields(r, d, func(id, typ int) (bool, error) {
			switch id {
			case fieldLayout, fieldFilesystem, fieldEncrypt:
				if err := wantType(id, typ, typeUint); err != nil {
					return true, err
				}
				v, err := r.varint()
				if err != nil {
					return true, err
				}
				switch id {
				case fieldLayout:
					s.Layout = registryValue(Layouts, "disk layout", v, d)
				case fieldFilesystem:
					s.Filesystem = registryValue(Filesystems, "filesystem", v, d)
				default:
					s.Encrypt = v != 0
				}
			case fieldSoftware:
				if err := wantType(id, typ, typeList); err != nil {
					return true, err
				}
				n, err := r.varint()
				for i := uint64(0); err == nil && i < n; i++ {
					var v uint64
					if v, err = r.varint(); err == nil {
						if a := registryValue(Software, "kind of software", v, d); a != "" {
							s.Software = append(s.Software, a)
						}
					}
				}
				if err != nil {
					return true, err
				}
			case fieldHostname, fieldUsername:
				if err := wantType(id, typ, typeString); err != nil {
					return true, err
				}
				v, err := r.str(64)
				if err != nil {
					return true, err
				}
				if id == fieldHostname {
					s.Hostname = v
				} else {
					s.Username = v
				}
			default:
				return false, nil
			}
			return true, nil
		})
	case kindWifi:
		n := &d.wifi
		sec, err := r.varint()
		if err != nil {
			return nil, err
		}
		if sec >= uint64(len(WifiSecurity)) {
			return nil, fail("This Wi-Fi network uses a kind of security that is newer than this decoder.")
		}
		n.Security = WifiSecurity[sec].Code
		if n.SSID, err = r.str(32); err != nil {
			return nil, err
		}
		if sec != 0 {
			if n.Password, err = r.str(64); err != nil {
				return nil, err
			}
		}
		err = fields(r, d, func(id, typ int) (bool, error) {
			if id != fieldHidden {
				return false, nil
			}
			if err := wantType(id, typ, typeUint); err != nil {
				return true, err
			}
			v, err := r.varint()
			n.Hidden = v != 0
			return true, err
		})
	default:
		d.warnings = append(d.warnings, fmt.Sprintf("One sentence is a kind of setting that is newer than this decoder (kind %d) and was left out.", kind))
		return d, nil
	}
	if err != nil {
		return nil, err
	}
	return d, nil
}

func match(tokens []string) ([]int, int) {
	idx := make([]int, len(tokens))
	for i, t := range tokens {
		if idx[i] = matchWord(slots[i%unitWords], t); idx[i] < 0 {
			return idx[:i], i
		}
	}
	return idx, -1
}

func segment(tokens []string, out []*decoded, best *int) []*decoded {
	if len(tokens) == 0 {
		return out
	}
	idx, bad := match(tokens)
	if bad < 0 {
		bad = len(tokens)
	}
	for n := 1; n <= bad; n++ {
		if !validWordCount(n) {
			continue
		}
		r, ok := unsentence(idx[:n])
		if !ok {
			continue
		}
		d, err := decodePayload(r)
		if err != nil {
			continue
		}
		if res := segment(tokens[n:], append(out, d), best); res != nil {
			return res
		}
	}
	if *best > len(tokens) {
		*best = len(tokens)
	}
	return nil
}

func explain(tokens []string) error {
	_, bad := match(tokens)
	if bad >= 0 {
		s := slots[bad%unitWords]
		example := s.words[0]
		if bad%unitWords == 0 || bad%unitWords == 6 {
			example = s.words[3]
		}
		return &Error{Msg: fmt.Sprintf("“%s” does not fit here. Word %d is %s, like “%s”.", tokens[bad], bad+1, s.what, example)}
	}
	if validWordCount(len(tokens)) {
		return &Error{Msg: "The words do not match. Check the spelling and the order, or keep typing.", Incomplete: true}
	}
	return &Error{Msg: fmt.Sprintf("%d words so far.", len(tokens)), Incomplete: true}
}

func Decode(text string) (Settings, []string, error) {
	var s Settings
	var warnings []string
	var all []*decoded
	sentences := tokenize(text)
	if len(sentences) == 0 {
		return s, nil, &Error{Msg: "Type the sentence about hats.", Incomplete: true}
	}
	for _, tokens := range sentences {
		best := len(tokens)
		res := segment(tokens, nil, &best)
		if res == nil {
			return s, nil, explain(tokens[len(tokens)-best:])
		}
		all = append(all, res...)
	}
	s.ICode = Version
	haveSettings := false
	for _, d := range all {
		warnings = append(warnings, d.warnings...)
		switch d.kind {
		case kindSettings:
			if haveSettings {
				return Settings{}, nil, fail("There are two sentences with settings. Use only one of them.")
			}
			haveSettings = true
			wifi := s.Wifi
			s = d.settings
			s.ICode = Version
			s.Wifi = wifi
		case kindWifi:
			s.Wifi = append(s.Wifi, d.wifi)
		}
	}
	return s, warnings, nil
}
