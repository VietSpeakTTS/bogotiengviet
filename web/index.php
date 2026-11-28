<?php
// Front controller: /{lang}/{page}, /dl/{file}, /sitemap.xml, /robots.txt, /site.webmanifest
// PHP built-in server (php -S ... index.php): let it serve existing static files itself.
if (PHP_SAPI === 'cli-server') {
    $rel = rawurldecode(parse_url($_SERVER['REQUEST_URI'] ?? '/', PHP_URL_PATH) ?: '/');
    if ($rel !== '/' && is_file(__DIR__ . $rel) && !preg_match('#^/(app|views|lang|data)/|^/config\.php$#', $rel)) return false;
}
require __DIR__ . '/app/bootstrap.php';

$path = parse_url($_SERVER['REQUEST_URI'] ?? '/', PHP_URL_PATH) ?: '/';
$path = rawurldecode($path);
if (base_path() !== '' && str_starts_with($path, base_path())) $path = substr($path, strlen(base_path()));
if (str_starts_with($path, '/index.php')) $path = substr($path, 10);
$path = '/' . ltrim($path, '/');
$seg = array_values(array_filter(explode('/', $path), 'strlen'));

send_security_headers();

// "/" -> best language for the visitor
if (!$seg) {
    header('Vary: Accept-Language');
    header('Location: ' . url(negotiate_lang() . '/'), true, 302);
    exit;
}

switch ($seg[0]) {
    case 'robots.txt':
        header('Content-Type: text/plain; charset=utf-8');
        echo "User-agent: *\nAllow: /\nDisallow: /dl/\n\nSitemap: " . abs_url('sitemap.xml') . "\n";
        exit;

    case 'sitemap.xml':
        header('Content-Type: application/xml; charset=utf-8');
        require ROOT . '/views/sitemap.php';
        exit;

    case 'site.webmanifest':
        set_lang(cfg('default_lang'));
        header('Content-Type: application/manifest+json; charset=utf-8');
        echo json_encode([
            'name' => cfg('product_name'), 'short_name' => cfg('brand'),
            'start_url' => url('/'), 'display' => 'browser',
            'background_color' => '#ffffff', 'theme_color' => cfg('color'),
            'icons' => [
                ['src' => url('assets/img/icon-192.png'), 'sizes' => '192x192', 'type' => 'image/png'],
                ['src' => url('assets/img/icon-512.png'), 'sizes' => '512x512', 'type' => 'image/png'],
            ],
        ], JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES | JSON_PRETTY_PRINT);
        exit;

    case 'dl':
        // Count, then hand over to the static file (served by the web server).
        $file = $seg[1] ?? '';
        $d = download_info();
        if ($file !== $d['file'] || !$d['exists']) break;
        $from = $_GET['l'] ?? '';
        db_count_download($file, is_lang($from) ? $from : '-');
        header('Cache-Control: no-store');
        header('X-Robots-Tag: noindex');
        header('Location: ' . url('downloads/' . rawurlencode($file)), true, 302);
        exit;
}

if (is_lang($seg[0])) {
    set_lang($seg[0]);
    $page = $seg[1] ?? 'home';
    if (count($seg) <= 2 && in_array($page, cfg('pages'), true) && !($page === 'home' && isset($seg[1]))) {
        // /vi (no slash) -> /vi/ so every page has exactly one URL
        if ($page === 'home' && !str_ends_with($path, '/')) {
            header('Location: ' . url(page_path(lang(), 'home')), true, 301);
            exit;
        }
        header('Content-Language: ' . hreflang(lang()));
        render($page, ['page' => $page]);
        exit;
    }
} else {
    set_lang(negotiate_lang());
}

http_response_code(404);
render('notfound', ['page' => 'notfound']);
