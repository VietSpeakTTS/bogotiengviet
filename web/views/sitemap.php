<?php
// One <url> per page and language, each listing all language alternates (hreflang).
$langs = lang_codes();
$last = gmdate('Y-m-d', (int)max(array_map(fn($c) => @filemtime(ROOT . "/lang/$c.json") ?: 0, $langs)));
echo '<?xml version="1.0" encoding="UTF-8"?>' . "\n";
?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" xmlns:xhtml="http://www.w3.org/1999/xhtml">
<?php foreach (cfg('pages') as $p): foreach ($langs as $c): ?>
  <url>
    <loc><?= e(abs_url(page_path($c, $p))) ?></loc>
    <lastmod><?= $last ?></lastmod>
    <priority><?= $p === 'home' ? '1.0' : ($p === 'download' || $p === 'features' ? '0.9' : '0.8') ?></priority>
<?php foreach ($langs as $a): ?>
    <xhtml:link rel="alternate" hreflang="<?= e(hreflang($a)) ?>" href="<?= e(abs_url(page_path($a, $p))) ?>"/>
<?php endforeach; ?>
    <xhtml:link rel="alternate" hreflang="x-default" href="<?= e(abs_url(page_path(cfg('default_lang'), $p))) ?>"/>
  </url>
<?php endforeach; endforeach; ?>
</urlset>
