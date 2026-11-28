//! Minimal helpers that reproduce the semantics of src/common/json.hpp on top of serde_json:
//! an order-preserving compact writer (byte-identical output to `json::dump(v, -1)` for the
//! values the core emits) and lenient typed accessors (`as_bool(def)`, `as_number(def)`, ...).
use serde_json::Value;

pub(crate) enum J {
    Null,
    Bool(bool),
    Num(f64),
    Str(String),
    Arr(Vec<J>),
    Obj(Vec<(String, J)>),
}

impl From<bool> for J {
    fn from(b: bool) -> Self {
        J::Bool(b)
    }
}
impl From<i32> for J {
    fn from(i: i32) -> Self {
        J::Num(i as f64)
    }
}
impl From<f64> for J {
    fn from(d: f64) -> Self {
        J::Num(d)
    }
}
impl From<&str> for J {
    fn from(s: &str) -> Self {
        J::Str(s.to_string())
    }
}
impl From<String> for J {
    fn from(s: String) -> Self {
        J::Str(s)
    }
}
impl From<Option<bool>> for J {
    fn from(b: Option<bool>) -> Self {
        b.map(J::Bool).unwrap_or(J::Null)
    }
}

fn escape(o: &mut String, s: &str) {
    o.push('"');
    for c in s.chars() {
        match c {
            '"' => o.push_str("\\\""),
            '\\' => o.push_str("\\\\"),
            '\n' => o.push_str("\\n"),
            '\r' => o.push_str("\\r"),
            '\t' => o.push_str("\\t"),
            c if (c as u32) < 0x20 => o.push_str(&format!("\\u{:04x}", c as u32)),
            c => o.push(c),
        }
    }
    o.push('"');
}

fn dump_into(o: &mut String, v: &J) {
    match v {
        J::Null => o.push_str("null"),
        J::Bool(b) => o.push_str(if *b { "true" } else { "false" }),
        J::Num(d) => {
            let d = *d;
            if d.is_finite() && d == (d as i64) as f64 && d < 9e15 && d > -9e15 {
                o.push_str(&(d as i64).to_string());
            } else {
                // C++ uses "%.17g"; non-integral numbers are never emitted by the core.
                o.push_str(&format!("{d:e}"));
            }
        }
        J::Str(s) => escape(o, s),
        J::Arr(a) => {
            o.push('[');
            for (k, x) in a.iter().enumerate() {
                if k > 0 {
                    o.push(',');
                }
                dump_into(o, x);
            }
            o.push(']');
        }
        J::Obj(ob) => {
            o.push('{');
            for (k, (key, x)) in ob.iter().enumerate() {
                if k > 0 {
                    o.push(',');
                }
                escape(o, key);
                o.push(':');
                dump_into(o, x);
            }
            o.push('}');
        }
    }
}

/// Compact dump (`json::dump(v, -1)`).
pub(crate) fn dump(v: &J) -> String {
    let mut o = String::new();
    dump_into(&mut o, v);
    o
}

/// Strict parse like json::parse: optional UTF-8 BOM, no trailing data.
pub(crate) fn parse(text: &str) -> Option<Value> {
    let t = text.strip_prefix('\u{FEFF}').unwrap_or(text);
    serde_json::from_str(t).ok()
}

static NULL: Value = Value::Null;

pub(crate) fn get<'a>(v: &'a Value, key: &str) -> &'a Value {
    v.get(key).filter(|_| v.is_object()).unwrap_or(&NULL)
}
pub(crate) fn as_bool(v: &Value, def: bool) -> bool {
    v.as_bool().unwrap_or(def)
}
pub(crate) fn as_number(v: &Value, def: f64) -> f64 {
    if v.is_number() {
        v.as_f64().unwrap_or(def)
    } else {
        def
    }
}
pub(crate) fn as_string(v: &Value) -> String {
    v.as_str().map(str::to_string).unwrap_or_default()
}
pub(crate) fn as_array(v: &Value) -> &[Value] {
    v.as_array().map(|a| a.as_slice()).unwrap_or(&[])
}
