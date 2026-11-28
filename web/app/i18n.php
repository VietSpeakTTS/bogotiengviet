<?php
// Current language + string lookup (strings come from SQLite).

function lang_codes(): array
{
    return array_keys(cfg('langs'));
}

function is_lang(string $code): bool
{
    return in_array($code, lang_codes(), true);
}

function set_lang(string $code): void
{
    $GLOBALS['__lang'] = is_lang($code) ? $code : cfg('default_lang');
}

function lang(): string
{
    return $GLOBALS['__lang'] ?? cfg('default_lang');
}

function hreflang(string $code): string
{
    return cfg('langs')[$code]['hreflang'] ?? $code;
}

/** Translated UI string; falls back to English, then Vietnamese, then the key. */
function t(string $key, array $vars = []): string
{
    static $cache = [];
    foreach ([lang(), 'en', 'vi'] as $l) {
        $cache[$l] ??= db_strings($l);
        if (isset($cache[$l][$key])) {
            $s = $cache[$l][$key];
            foreach ($vars as $k => $v) $s = str_replace('{' . $k . '}', (string)$v, $s);
            return $s;
        }
    }
    return $key;
}

/** Best language from Accept-Language, for the "/" redirect. */
function negotiate_lang(): string
{
    $header = strtolower($_SERVER['HTTP_ACCEPT_LANGUAGE'] ?? '');
    $best = cfg('default_lang');
    $bestQ = 0.0;
    foreach (explode(',', $header) as $part) {
        $bits = explode(';', trim($part));
        $tag = trim($bits[0]);
        if ($tag === '') continue;
        $q = 1.0;
        if (isset($bits[1]) && preg_match('/q=([0-9.]+)/', $bits[1], $m)) $q = (float)$m[1];
        $primary = explode('-', $tag)[0];
        if (is_lang($primary) && $q > $bestQ) {
            $best = $primary;
            $bestQ = $q;
        }
    }
    return $best;
}
