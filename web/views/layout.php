<?php
/** @var string $content  @var string $page */
$L = lang();
$isPage = in_array($page, cfg('pages'), true);
$titles = [
    'home' => t('seo_home_title'), 'features' => t('seo_features_title'), 'guide' => t('seo_guide_title'),
    'install' => t('seo_install_title'), 'faq' => t('seo_faq_title'), 'download' => t('seo_download_title'),
    'notfound' => t('notfound_title') . ' - ' . cfg('brand'),
];
$descs = [
    'home' => t('seo_home_desc'), 'features' => t('seo_features_desc'), 'guide' => t('seo_guide_desc'),
    'install' => t('seo_install_desc'), 'faq' => t('seo_faq_desc'), 'download' => t('seo_download_desc'),
    'notfound' => t('notfound_text'),
];
$title = $titles[$page] ?? cfg('brand');
$desc = $descs[$page] ?? '';
$canonical = $isPage ? abs_url(page_path($L, $page)) : null;
$locale = '';
foreach (db_languages() as $l) if ($l['code'] === $L) $locale = $l['locale'];
$nav = ['features' => t('nav_features'), 'guide' => t('nav_guide'), 'install' => t('nav_install'), 'faq' => t('nav_faq')];
$d = download_info();
$dlHref = $d['exists'] ? $d['url'] . '?l=' . $L : url(page_path($L, 'download'));
$currentNative = $L;
foreach (db_languages() as $l) if ($l['code'] === $L) $currentNative = $l['native'];

// JSON-LD: organization + software everywhere; page-specific blocks are added by views via $jsonld.
$ld = [[
    '@context' => 'https://schema.org',
    '@type' => 'SoftwareApplication',
    'name' => cfg('product_name'),
    'alternateName' => cfg('brand'),
    'applicationCategory' => 'UtilitiesApplication',
    'operatingSystem' => 'Windows 10, Windows 11 (x64)',
    'softwareVersion' => cfg('version'),
    'description' => t('seo_home_desc'),
    'url' => abs_url(page_path($L, 'home')),
    'downloadUrl' => abs_url(page_path($L, 'download')),
    'image' => abs_url('assets/img/app/overview.png'),
    'screenshot' => abs_url('assets/img/app/overview.png'),
    'inLanguage' => array_map('hreflang', lang_codes()),
    'publisher' => ['@type' => 'Organization', 'name' => cfg('provider'), 'url' => cfg('site_url')],
] + ($d['exists'] ? ['fileSize' => $d['size']] : [])];
if ($page !== 'home' && $isPage) {
    $ld[] = ['@context' => 'https://schema.org', '@type' => 'BreadcrumbList', 'itemListElement' => [
        ['@type' => 'ListItem', 'position' => 1, 'name' => t('breadcrumb_home'), 'item' => abs_url(page_path($L, 'home'))],
        ['@type' => 'ListItem', 'position' => 2, 'name' => $nav[$page] ?? t('nav_download'), 'item' => $canonical],
    ]];
}
if (!empty($jsonld)) $ld[] = $jsonld;
?><!doctype html>
<html lang="<?= e(hreflang($L)) ?>">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title><?= e($title) ?></title>
<meta name="description" content="<?= e($desc) ?>">
<?php if ($canonical): ?>
<link rel="canonical" href="<?= e($canonical) ?>">
<?php foreach (lang_codes() as $c): ?>
<link rel="alternate" hreflang="<?= e(hreflang($c)) ?>" href="<?= e(abs_url(page_path($c, $page))) ?>">
<?php endforeach; ?>
<link rel="alternate" hreflang="x-default" href="<?= e(abs_url(page_path(cfg('default_lang'), $page))) ?>">
<?php else: ?>
<meta name="robots" content="noindex">
<?php endif; ?>
<meta name="theme-color" content="<?= e(cfg('color')) ?>">
<meta property="og:type" content="website">
<meta property="og:site_name" content="<?= e(cfg('brand')) ?>">
<meta property="og:title" content="<?= e($title) ?>">
<meta property="og:description" content="<?= e($desc) ?>">
<?php if ($canonical): ?><meta property="og:url" content="<?= e($canonical) ?>"><?php endif; ?>
<meta property="og:image" content="<?= e(abs_url('assets/img/og.png')) ?>">
<meta property="og:image:width" content="1200"><meta property="og:image:height" content="630">
<meta property="og:locale" content="<?= e($locale) ?>">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="<?= e(url('favicon.ico')) ?>" sizes="any">
<link rel="icon" type="image/svg+xml" href="<?= e(url('assets/img/logo.svg')) ?>">
<link rel="apple-touch-icon" href="<?= e(url('assets/img/apple-touch-icon.png')) ?>">
<link rel="manifest" href="<?= e(url('site.webmanifest')) ?>">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Be+Vietnam+Pro:wght@400;500;600;700;800&display=swap">
<link rel="stylesheet" href="<?= e(asset('css/site.css')) ?>">
<script src="<?= e(asset('js/site.js')) ?>" defer></script>
<?php foreach ($ld as $block): ?>
<script type="application/ld+json"><?= json_encode($block, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES | JSON_HEX_TAG) ?></script>
<?php endforeach; ?>
</head>
<body class="page-<?= e($page) ?>">
<a class="skip" href="#main"><?= e(t('skip')) ?></a>
<header class="site-header">
  <div class="wrap header-in">
    <a class="brand" href="<?= e(url(page_path($L, 'home'))) ?>" aria-label="<?= e(cfg('brand')) ?>">
      <?= logo_mark() ?><span><?= e(cfg('brand')) ?></span>
    </a>
    <button class="nav-toggle" type="button" aria-expanded="false" aria-controls="site-nav" aria-label="<?= e(t('menu')) ?>"><?= icon('menu') ?></button>
    <nav id="site-nav" class="site-nav" aria-label="<?= e(t('menu')) ?>">
      <?php foreach ($nav as $p => $label): ?>
        <a href="<?= e(url(page_path($L, $p))) ?>"<?= $page === $p ? ' aria-current="page"' : '' ?>><?= e($label) ?></a>
      <?php endforeach; ?>
      <details class="lang-menu">
        <summary aria-label="<?= e(t('lang_label')) ?>"><?= icon('globe') ?><span class="lang-code"><?= e(strtoupper($L)) ?></span><?= icon('chevron', 'ico chev') ?></summary>
        <ul>
          <?php foreach (db_languages() as $l): ?>
            <li><a href="<?= e(url(page_path($l['code'], $isPage ? $page : 'home'))) ?>" hreflang="<?= e(hreflang($l['code'])) ?>" lang="<?= e(hreflang($l['code'])) ?>"<?= $l['code'] === $L ? ' aria-current="true"' : '' ?>><?= e($l['native']) ?></a></li>
          <?php endforeach; ?>
        </ul>
      </details>
      <a class="btn btn-sm btn-primary nav-dl" href="<?= e($dlHref) ?>"><?= icon('download') ?><?= e(t('nav_download')) ?></a>
    </nav>
  </div>
</header>

<main id="main">
<?= $content ?>
</main>

<footer class="site-footer">
  <div class="wrap footer-in">
    <div class="footer-brand">
      <?= logo_mark() ?>
      <div><strong><?= e(cfg('brand')) ?></strong><span><?= e(cfg('slogan')) ?></span></div>
    </div>
    <div class="footer-col">
      <h2><?= e(t('footer_product')) ?></h2>
      <a href="<?= e(url(page_path($L, 'features'))) ?>"><?= e(t('nav_features')) ?></a>
      <a href="<?= e(url(page_path($L, 'download'))) ?>"><?= e(t('nav_download')) ?></a>
      <a href="<?= e(cfg('source_url')) ?>" rel="noopener" target="_blank"><?= e(t('source_title')) ?> (GitHub)</a>
    </div>
    <div class="footer-col">
      <h2><?= e(t('footer_help')) ?></h2>
      <a href="<?= e(url(page_path($L, 'guide'))) ?>"><?= e(t('nav_guide')) ?></a>
      <a href="<?= e(url(page_path($L, 'install'))) ?>"><?= e(t('nav_install')) ?></a>
      <a href="<?= e(url(page_path($L, 'faq'))) ?>"><?= e(t('nav_faq')) ?></a>
    </div>
    <div class="footer-meta">
      <a href="<?= e(cfg('site_url')) ?>"><?= e(cfg('site_name')) ?></a>
      <span>Developed by <?= e(cfg('developer')) ?></span>
      <span>Powered by <?= e(cfg('provider')) ?></span>
      <span><?= e(cfg('copyright')) ?></span>
      <span class="footer-privacy"><?= icon('shield') ?><?= e(t('footer_privacy')) ?></span>
    </div>
  </div>
</footer>
</body>
</html>
