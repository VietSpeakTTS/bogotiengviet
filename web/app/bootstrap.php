<?php
declare(strict_types=1);

define('ROOT', dirname(__DIR__));
mb_internal_encoding('UTF-8');

function cfg(string $key)
{
    static $c = null;
    $c ??= require ROOT . '/config.php';
    return $c[$key] ?? null;
}

require __DIR__ . '/db.php';
require __DIR__ . '/i18n.php';
require __DIR__ . '/icons.php';

/** HTML-escape. */
function e(?string $s): string
{
    return htmlspecialchars((string)$s, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}

/** Base path when the site lives in a sub-folder (e.g. /web). Empty at the domain root. */
function base_path(): string
{
    static $b = null;
    if ($b !== null) return $b;
    $dir = str_replace('\\', '/', dirname($_SERVER['SCRIPT_NAME'] ?? '/'));
    return $b = rtrim($dir === '/' || $dir === '.' ? '' : $dir, '/');
}

/** Site-relative URL. */
function url(string $path = '/'): string
{
    return base_path() . '/' . ltrim($path, '/');
}

/** Absolute canonical URL on the configured origin. */
function abs_url(string $path = '/'): string
{
    return cfg('site_url') . '/' . ltrim($path, '/');
}

/** Path of a page in a language: home -> /vi/, others -> /vi/guide */
function page_path(string $lang, string $page): string
{
    return $page === 'home' ? "/$lang/" : "/$lang/$page";
}

function asset(string $path): string
{
    $f = ROOT . '/assets/' . ltrim($path, '/');
    $v = is_file($f) ? substr(md5((string)filemtime($f)), 0, 8) : '0';
    return url('assets/' . ltrim($path, '/')) . '?v=' . $v;
}

function download_info(): array
{
    $file = cfg('download_file');
    $path = ROOT . '/downloads/' . $file;
    $exists = is_file($path);
    $bytes = $exists ? filesize($path) : 0;
    return [
        'file'   => $file,
        'exists' => $exists,
        'bytes'  => $bytes,
        'size'   => $exists ? number_format($bytes / 1048576, 1) . ' MB' : '',
        'sha256' => $exists ? db_file_sha256($path) : null,
        'url'    => $exists ? url('dl/' . rawurlencode($file)) : '',
    ];
}

/** Fill {install} {download} {file} {version} {size} in authored HTML. */
function fill(string $html, string $lang): string
{
    $d = download_info();
    return strtr($html, [
        '{install}'  => e(url(page_path($lang, 'install'))),
        '{download}' => e(url(page_path($lang, 'download'))),
        '{file}'     => e($d['file']),
        '{version}'  => e(cfg('version')),
        '{size}'     => e($d['size'] ?: '~3 MB'),
    ]);
}

function render(string $view, array $vars = []): void
{
    extract($vars, EXTR_SKIP);
    ob_start();
    require ROOT . "/views/$view.php";
    $content = ob_get_clean();
    require ROOT . '/views/layout.php';
}

function send_security_headers(): void
{
    header('X-Content-Type-Options: nosniff');
    header('Referrer-Policy: strict-origin-when-cross-origin');
    header('X-Frame-Options: SAMEORIGIN');
    header("Content-Security-Policy: default-src 'self'; img-src 'self' data:; style-src 'self' https://fonts.googleapis.com; font-src https://fonts.gstatic.com; script-src 'self'; base-uri 'self'; form-action 'self'; frame-ancestors 'self'");
}
