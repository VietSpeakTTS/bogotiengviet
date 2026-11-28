<?php
// SQLite storage. Content is authored in lang/*.json and imported into data/enkey.sqlite;
// pages read only from SQLite. The import re-runs automatically whenever a JSON file changes.

function db(): PDO
{
    static $pdo = null;
    if ($pdo) return $pdo;
    $dir = ROOT . '/data';
    if (!is_dir($dir)) @mkdir($dir, 0775, true);
    $pdo = new PDO('sqlite:' . $dir . '/enkey.sqlite', null, null, [
        PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION,
        PDO::ATTR_DEFAULT_FETCH_MODE => PDO::FETCH_ASSOC,
    ]);
    $pdo->exec('PRAGMA journal_mode=WAL; PRAGMA busy_timeout=3000; PRAGMA foreign_keys=ON;');
    db_migrate($pdo);
    db_seed_if_changed($pdo);
    return $pdo;
}

function db_migrate(PDO $pdo): void
{
    $pdo->exec(<<<SQL
CREATE TABLE IF NOT EXISTS meta (k TEXT PRIMARY KEY, v TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS languages (
    code TEXT PRIMARY KEY, native TEXT NOT NULL, locale TEXT NOT NULL, sort INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS strings (
    lang TEXT NOT NULL, k TEXT NOT NULL, v TEXT NOT NULL, PRIMARY KEY (lang, k));
CREATE TABLE IF NOT EXISTS sections (
    lang TEXT NOT NULL, page TEXT NOT NULL, slug TEXT NOT NULL, sort INTEGER NOT NULL,
    icon TEXT NOT NULL DEFAULT '', title TEXT NOT NULL, summary TEXT NOT NULL DEFAULT '', body TEXT NOT NULL,
    PRIMARY KEY (lang, page, slug));
CREATE TABLE IF NOT EXISTS faqs (
    lang TEXT NOT NULL, sort INTEGER NOT NULL, q TEXT NOT NULL, a TEXT NOT NULL, PRIMARY KEY (lang, sort));
CREATE TABLE IF NOT EXISTS downloads (
    day TEXT NOT NULL, file TEXT NOT NULL, lang TEXT NOT NULL, n INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (day, file, lang));
SQL);
}

function db_meta(PDO $pdo, string $k): ?string
{
    $s = $pdo->prepare('SELECT v FROM meta WHERE k = ?');
    $s->execute([$k]);
    $v = $s->fetchColumn();
    return $v === false ? null : $v;
}

function db_set_meta(PDO $pdo, string $k, string $v): void
{
    $pdo->prepare('INSERT INTO meta (k, v) VALUES (?, ?) ON CONFLICT(k) DO UPDATE SET v = excluded.v')->execute([$k, $v]);
}

function db_seed_if_changed(PDO $pdo): void
{
    $files = [];
    foreach (array_keys(cfg('langs')) as $code) {
        $f = ROOT . "/lang/$code.json";
        if (is_file($f)) $files[$code] = $f;
    }
    $sig = '';
    foreach ($files as $f) $sig .= basename($f) . ':' . filemtime($f) . ':' . filesize($f) . ';';
    $sig = sha1($sig);
    if (db_meta($pdo, 'seed_sig') === $sig) return;

    $pdo->beginTransaction();
    try {
        foreach (['languages', 'strings', 'sections', 'faqs'] as $t) $pdo->exec("DELETE FROM $t");
        $insLang = $pdo->prepare('INSERT INTO languages (code, native, locale, sort) VALUES (?, ?, ?, ?)');
        $insStr = $pdo->prepare('INSERT INTO strings (lang, k, v) VALUES (?, ?, ?)');
        $insSec = $pdo->prepare('INSERT INTO sections (lang, page, slug, sort, icon, title, summary, body) VALUES (?, ?, ?, ?, ?, ?, ?, ?)');
        $insFaq = $pdo->prepare('INSERT INTO faqs (lang, sort, q, a) VALUES (?, ?, ?, ?)');
        $order = 0;
        foreach ($files as $code => $f) {
            $j = json_decode(file_get_contents($f), true);
            if (!is_array($j)) throw new RuntimeException("Invalid JSON: $f");
            $insLang->execute([$code, $j['meta']['native'] ?? $code, $j['meta']['locale'] ?? $code, $order++]);
            foreach ($j['strings'] ?? [] as $k => $v) $insStr->execute([$code, $k, (string)$v]);
            foreach (['features', 'guide', 'install'] as $page) {
                foreach ($j[$page] ?? [] as $i => $s) {
                    $insSec->execute([$code, $page, $s['slug'], $i, $s['icon'] ?? '', $s['title'], $s['summary'] ?? '', $s['body']]);
                }
            }
            foreach ($j['faq'] ?? [] as $i => $q) $insFaq->execute([$code, $i, $q['q'], $q['a']]);
        }
        db_set_meta($pdo, 'seed_sig', $sig);
        db_set_meta($pdo, 'seeded_at', gmdate('c'));
        $pdo->commit();
    } catch (Throwable $e) {
        $pdo->rollBack();
        throw $e;
    }
}

function db_languages(): array
{
    static $rows = null;
    return $rows ??= db()->query('SELECT code, native, locale FROM languages ORDER BY sort')->fetchAll();
}

function db_strings(string $lang): array
{
    $s = db()->prepare('SELECT k, v FROM strings WHERE lang = ?');
    $s->execute([$lang]);
    return $s->fetchAll(PDO::FETCH_KEY_PAIR);
}

function db_sections(string $lang, string $page): array
{
    $s = db()->prepare('SELECT slug, icon, title, summary, body FROM sections WHERE lang = ? AND page = ? ORDER BY sort');
    $s->execute([$lang, $page]);
    return $s->fetchAll();
}

function db_faqs(string $lang): array
{
    $s = db()->prepare('SELECT q, a FROM faqs WHERE lang = ? ORDER BY sort');
    $s->execute([$lang]);
    return $s->fetchAll();
}

// Download counter: only date, file and page language are stored (no IP, no user agent).
function db_count_download(string $file, string $lang): void
{
    db()->prepare('INSERT INTO downloads (day, file, lang, n) VALUES (?, ?, ?, 1)
                   ON CONFLICT(day, file, lang) DO UPDATE SET n = n + 1')
        ->execute([gmdate('Y-m-d'), $file, $lang]);
}

// SHA-256 of the installer, cached by mtime+size so it is hashed once per upload.
function db_file_sha256(string $path): ?string
{
    if (!is_file($path)) return null;
    $key = 'sha256:' . basename($path) . ':' . filemtime($path) . ':' . filesize($path);
    $v = db_meta(db(), $key);
    if ($v) return $v;
    $v = hash_file('sha256', $path);
    db_set_meta(db(), $key, $v);
    return $v;
}
