//! Typed configuration store with a flat key space and a dependency-free JSON codec.
//!
//! Keys are either a module id (`platinum.fps.cap`, the module's on/off switch) or
//! `<module id>/<config key>` (`platinum.fps.cap/fps`, one of its settings). The store is the
//! single owner of user state: the C++ shim only ever reads and writes through it, so a profile,
//! a menu edit and a persisted file cannot disagree.

use std::collections::BTreeMap;

#[derive(Clone, Debug, PartialEq)]
pub enum Value {
    Bool(bool),
    Int(i64),
    Float(f64),
    Text(String),
}

impl Value {
    pub fn as_bool(&self) -> bool {
        match self {
            Value::Bool(v) => *v,
            Value::Int(v) => *v != 0,
            Value::Float(v) => *v != 0.0,
            Value::Text(v) => matches!(v.as_str(), "1" | "true" | "on" | "yes"),
        }
    }

    pub fn as_i64(&self) -> i64 {
        match self {
            Value::Bool(v) => i64::from(*v),
            Value::Int(v) => *v,
            Value::Float(v) => *v as i64,
            Value::Text(v) => v.trim().parse().unwrap_or(0),
        }
    }

    pub fn as_f64(&self) -> f64 {
        match self {
            Value::Bool(v) => f64::from(u8::from(*v)),
            Value::Int(v) => *v as f64,
            Value::Float(v) => *v,
            Value::Text(v) => v.trim().parse().unwrap_or(0.0),
        }
    }

    pub fn as_text(&self) -> String {
        match self {
            Value::Bool(v) => if *v { "true" } else { "false" }.to_string(),
            Value::Int(v) => v.to_string(),
            Value::Float(v) => format_float(*v),
            Value::Text(v) => v.clone(),
        }
    }

    /// Parses a menu value into the same shape as `like`, so a toggle stays a bool and a slider
    /// stays a number no matter what the caller sent.
    pub fn coerce(&self, raw: &str) -> Value {
        match self {
            Value::Bool(_) => Value::Bool(matches!(
                raw.trim().to_ascii_lowercase().as_str(),
                "1" | "true" | "on" | "yes"
            )),
            Value::Int(_) => Value::Int(raw.trim().parse().unwrap_or(0)),
            Value::Float(_) => Value::Float(raw.trim().parse().unwrap_or(0.0)),
            Value::Text(_) => Value::Text(raw.to_string()),
        }
    }
}

/// Formats a float without a trailing `.0`, so a round trip through JSON is stable.
pub fn format_float(v: f64) -> String {
    if v.is_finite() && (v - v.round()).abs() < f64::EPSILON && v.abs() < 1e15 {
        format!("{}", v as i64)
    } else {
        let mut s = format!("{v:.4}");
        while s.ends_with('0') {
            s.pop();
        }
        if s.ends_with('.') {
            s.pop();
        }
        s
    }
}

#[derive(Default)]
pub struct Store {
    values: BTreeMap<String, Value>,
    dirty: bool,
}

impl Store {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn get(&self, key: &str) -> Option<&Value> {
        self.values.get(key)
    }

    pub fn bool(&self, key: &str, fallback: bool) -> bool {
        self.values.get(key).map(Value::as_bool).unwrap_or(fallback)
    }

    pub fn i64(&self, key: &str, fallback: i64) -> i64 {
        self.values.get(key).map(Value::as_i64).unwrap_or(fallback)
    }

    pub fn f64(&self, key: &str, fallback: f64) -> f64 {
        self.values.get(key).map(Value::as_f64).unwrap_or(fallback)
    }

    pub fn text(&self, key: &str, fallback: &str) -> String {
        self.values
            .get(key)
            .map(Value::as_text)
            .unwrap_or_else(|| fallback.to_string())
    }

    pub fn insert(&mut self, key: impl Into<String>, value: Value) -> bool {
        let key = key.into();
        if self.values.get(&key) == Some(&value) {
            return false;
        }
        self.values.insert(key, value);
        self.dirty = true;
        true
    }

    /// Coerces `raw` to the type already stored at `key`, so a text menu value cannot turn a
    /// slider into a string.
    pub fn set_raw(&mut self, key: &str, raw: &str, fallback: Value) -> bool {
        let like = self.values.get(key).cloned().unwrap_or(fallback);
        self.insert(key, like.coerce(raw))
    }

    pub fn set_bool(&mut self, key: &str, v: bool) -> bool {
        self.insert(key, Value::Bool(v))
    }

    pub fn set_i64(&mut self, key: &str, v: i64) -> bool {
        self.insert(key, Value::Int(v))
    }

    pub fn set_f64(&mut self, key: &str, v: f64) -> bool {
        self.insert(key, Value::Float(v))
    }

    pub fn remove(&mut self, key: &str) -> bool {
        let removed = self.values.remove(key).is_some();
        self.dirty |= removed;
        removed
    }

    pub fn is_dirty(&self) -> bool {
        self.dirty
    }

    pub fn mark_clean(&mut self) {
        self.dirty = false;
    }

    pub fn clear(&mut self) {
        self.values.clear();
        self.dirty = true;
    }

    pub fn iter(&self) -> impl Iterator<Item = (&String, &Value)> {
        self.values.iter()
    }

    pub fn to_json(&self) -> String {
        let mut out = String::with_capacity(64 + self.values.len() * 40);
        out.push_str("{\n  \"version\": 1,\n  \"values\": {");
        let mut first = true;
        for (key, value) in &self.values {
            if !first {
                out.push(',');
            }
            first = false;
            out.push_str("\n    ");
            write_json_string(&mut out, key);
            out.push_str(": ");
            match value {
                Value::Bool(v) => out.push_str(if *v { "true" } else { "false" }),
                Value::Int(v) => out.push_str(&v.to_string()),
                Value::Float(v) => out.push_str(&format_float(*v)),
                Value::Text(v) => write_json_string(&mut out, v),
            }
        }
        out.push_str("\n  }\n}\n");
        out
    }

    /// Loads the `values` object of a document produced by [`Store::to_json`]. Unknown keys are
    /// kept: a newer build's file must survive a downgrade without losing settings.
    pub fn load_json(&mut self, text: &str) -> Result<(), String> {
        let doc = json::parse(text)?;
        let values = match doc.get("values") {
            Some(json::Json::Object(map)) => map,
            _ => return Err("missing \"values\" object".to_string()),
        };
        let mut loaded = BTreeMap::new();
        for (key, value) in values {
            let parsed = match value {
                json::Json::Bool(v) => Value::Bool(*v),
                json::Json::Number(v) => {
                    if (v - v.round()).abs() < f64::EPSILON && v.abs() < 9.0e15 {
                        Value::Int(*v as i64)
                    } else {
                        Value::Float(*v)
                    }
                }
                json::Json::Str(v) => Value::Text(v.clone()),
                _ => continue,
            };
            loaded.insert(key.clone(), parsed);
        }
        self.values = loaded;
        self.dirty = false;
        Ok(())
    }
}

fn write_json_string(out: &mut String, text: &str) {
    out.push('"');
    for ch in text.chars() {
        match ch {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if (c as u32) < 0x20 => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('"');
}

/// A minimal JSON reader: objects, arrays, strings, numbers, booleans and null.
pub mod json {
    use std::collections::BTreeMap;

    #[derive(Clone, Debug, PartialEq)]
    pub enum Json {
        Null,
        Bool(bool),
        Number(f64),
        Str(String),
        Array(Vec<Json>),
        Object(BTreeMap<String, Json>),
    }

    impl Json {
        pub fn get(&self, key: &str) -> Option<&Json> {
            match self {
                Json::Object(map) => map.get(key),
                _ => None,
            }
        }
    }

    pub fn parse(text: &str) -> Result<Json, String> {
        let mut p = Parser {
            bytes: text.as_bytes(),
            pos: 0,
        };
        let value = p.value()?;
        p.ws();
        if p.pos != p.bytes.len() {
            return Err(format!("trailing data at byte {}", p.pos));
        }
        Ok(value)
    }

    struct Parser<'a> {
        bytes: &'a [u8],
        pos: usize,
    }

    impl Parser<'_> {
        fn ws(&mut self) {
            while self.pos < self.bytes.len() {
                match self.bytes[self.pos] {
                    b' ' | b'\t' | b'\r' | b'\n' => self.pos += 1,
                    _ => break,
                }
            }
        }

        fn peek(&self) -> Option<u8> {
            self.bytes.get(self.pos).copied()
        }

        fn expect(&mut self, byte: u8) -> Result<(), String> {
            self.ws();
            if self.peek() == Some(byte) {
                self.pos += 1;
                Ok(())
            } else {
                Err(format!("expected '{}' at byte {}", byte as char, self.pos))
            }
        }

        fn value(&mut self) -> Result<Json, String> {
            self.ws();
            match self.peek() {
                Some(b'{') => self.object(),
                Some(b'[') => self.array(),
                Some(b'"') => Ok(Json::Str(self.string()?)),
                Some(b't') => self.literal("true", Json::Bool(true)),
                Some(b'f') => self.literal("false", Json::Bool(false)),
                Some(b'n') => self.literal("null", Json::Null),
                Some(c) if c == b'-' || c.is_ascii_digit() => self.number(),
                Some(c) => Err(format!("unexpected '{}' at byte {}", c as char, self.pos)),
                None => Err("unexpected end of input".to_string()),
            }
        }

        fn literal(&mut self, word: &str, value: Json) -> Result<Json, String> {
            if self.bytes[self.pos..].starts_with(word.as_bytes()) {
                self.pos += word.len();
                Ok(value)
            } else {
                Err(format!("expected '{}' at byte {}", word, self.pos))
            }
        }

        fn object(&mut self) -> Result<Json, String> {
            self.expect(b'{')?;
            let mut map = BTreeMap::new();
            self.ws();
            if self.peek() == Some(b'}') {
                self.pos += 1;
                return Ok(Json::Object(map));
            }
            loop {
                self.ws();
                let key = self.string()?;
                self.expect(b':')?;
                let value = self.value()?;
                map.insert(key, value);
                self.ws();
                match self.peek() {
                    Some(b',') => self.pos += 1,
                    Some(b'}') => {
                        self.pos += 1;
                        return Ok(Json::Object(map));
                    }
                    _ => return Err(format!("expected ',' or '}}' at byte {}", self.pos)),
                }
            }
        }

        fn array(&mut self) -> Result<Json, String> {
            self.expect(b'[')?;
            let mut items = Vec::new();
            self.ws();
            if self.peek() == Some(b']') {
                self.pos += 1;
                return Ok(Json::Array(items));
            }
            loop {
                items.push(self.value()?);
                self.ws();
                match self.peek() {
                    Some(b',') => self.pos += 1,
                    Some(b']') => {
                        self.pos += 1;
                        return Ok(Json::Array(items));
                    }
                    _ => return Err(format!("expected ',' or ']' at byte {}", self.pos)),
                }
            }
        }

        fn string(&mut self) -> Result<String, String> {
            self.expect(b'"')?;
            let mut out = String::new();
            loop {
                let byte = self
                    .peek()
                    .ok_or_else(|| "unterminated string".to_string())?;
                self.pos += 1;
                match byte {
                    b'"' => return Ok(out),
                    b'\\' => {
                        let esc = self
                            .peek()
                            .ok_or_else(|| "unterminated escape".to_string())?;
                        self.pos += 1;
                        match esc {
                            b'"' => out.push('"'),
                            b'\\' => out.push('\\'),
                            b'/' => out.push('/'),
                            b'b' => out.push('\u{8}'),
                            b'f' => out.push('\u{c}'),
                            b'n' => out.push('\n'),
                            b'r' => out.push('\r'),
                            b't' => out.push('\t'),
                            b'u' => {
                                let hex = self
                                    .bytes
                                    .get(self.pos..self.pos + 4)
                                    .ok_or_else(|| "truncated \\u escape".to_string())?;
                                let code = u32::from_str_radix(
                                    std::str::from_utf8(hex).map_err(|e| e.to_string())?,
                                    16,
                                )
                                .map_err(|e| e.to_string())?;
                                self.pos += 4;
                                out.push(char::from_u32(code).unwrap_or('\u{fffd}'));
                            }
                            other => return Err(format!("bad escape '\\{}'", other as char)),
                        }
                    }
                    b if b < 0x20 => return Err("control character in string".to_string()),
                    b if b < 0x80 => out.push(b as char),
                    b => {
                        // Multi-byte UTF-8: re-decode the whole sequence.
                        let start = self.pos - 1;
                        let len = utf8_len(b);
                        let end = start + len;
                        if end > self.bytes.len() {
                            return Err("truncated UTF-8 sequence".to_string());
                        }
                        let slice = std::str::from_utf8(&self.bytes[start..end])
                            .map_err(|e| e.to_string())?;
                        out.push_str(slice);
                        self.pos = end;
                    }
                }
            }
        }

        fn number(&mut self) -> Result<Json, String> {
            let start = self.pos;
            if self.peek() == Some(b'-') {
                self.pos += 1;
            }
            while let Some(c) = self.peek() {
                if c.is_ascii_digit() || c == b'.' || c == b'e' || c == b'E' || c == b'+' || c == b'-'
                {
                    self.pos += 1;
                } else {
                    break;
                }
            }
            let text = std::str::from_utf8(&self.bytes[start..self.pos])
                .map_err(|e| e.to_string())?;
            text.parse::<f64>()
                .map(Json::Number)
                .map_err(|e| format!("bad number '{text}': {e}"))
        }
    }

    fn utf8_len(first: u8) -> usize {
        match first {
            0xC0..=0xDF => 2,
            0xE0..=0xEF => 3,
            0xF0..=0xF7 => 4,
            _ => 1,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn round_trips_all_value_kinds() {
        let mut store = Store::new();
        store.set_bool("platinum.fps.cap", true);
        store.set_i64("platinum.fps.cap/fps", 144);
        store.set_f64("platinum.visual.saturation", 1.35);
        store.insert("platinum.pvp.attack_key", Value::Text("MOUSE_LEFT".to_string()));

        let json = store.to_json();
        let mut loaded = Store::new();
        loaded.load_json(&json).expect("valid document");

        assert_eq!(loaded.get("platinum.fps.cap"), Some(&Value::Bool(true)));
        assert_eq!(loaded.get("platinum.fps.cap/fps"), Some(&Value::Int(144)));
        assert_eq!(
            loaded.get("platinum.visual.saturation"),
            Some(&Value::Float(1.35))
        );
        assert_eq!(
            loaded.get("platinum.pvp.attack_key"),
            Some(&Value::Text("MOUSE_LEFT".to_string()))
        );
    }

    #[test]
    fn loading_clears_the_dirty_flag() {
        let mut store = Store::new();
        store.set_bool("a", true);
        assert!(store.is_dirty());
        store.load_json("{\"values\":{\"a\":false}}").unwrap();
        assert!(!store.is_dirty());
        assert!(!store.bool("a", true));
    }

    #[test]
    fn unknown_keys_survive_a_load() {
        let mut store = Store::new();
        store.load_json("{\"values\":{\"future.key\":7}}").unwrap();
        assert_eq!(store.i64("future.key", 0), 7);
    }

    #[test]
    fn set_raw_keeps_the_stored_type() {
        let mut store = Store::new();
        store.set_i64("k", 5);
        assert!(store.set_raw("k", "12", Value::Int(0)));
        assert_eq!(store.get("k"), Some(&Value::Int(12)));

        store.set_bool("b", false);
        assert!(store.set_raw("b", "true", Value::Bool(false)));
        assert_eq!(store.get("b"), Some(&Value::Bool(true)));
    }

    #[test]
    fn rejects_malformed_documents() {
        let mut store = Store::new();
        assert!(store.load_json("{\"values\":").is_err());
        assert!(store.load_json("{}").is_err());
        assert!(store.load_json("{\"values\":{}} trailing").is_err());
    }

    #[test]
    fn escapes_strings_on_write_and_restores_them() {
        let mut store = Store::new();
        store.insert("k", Value::Text("a\"b\\c\nd".to_string()));
        let json = store.to_json();
        let mut loaded = Store::new();
        loaded.load_json(&json).unwrap();
        assert_eq!(loaded.text("k", ""), "a\"b\\c\nd");
    }

    #[test]
    fn coerces_menu_text() {
        assert_eq!(Value::Bool(false).coerce("ON"), Value::Bool(true));
        assert_eq!(Value::Int(0).coerce(" 42 "), Value::Int(42));
        assert_eq!(Value::Float(0.0).coerce("2.5"), Value::Float(2.5));
        assert_eq!(Value::Int(0).coerce("nonsense"), Value::Int(0));
    }
}
